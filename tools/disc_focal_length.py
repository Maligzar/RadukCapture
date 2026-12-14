#!/usr/bin/env python3
"""disc_focal_length.py - the telescope's real focal length from a planet's disc.

Measures the equatorial diameter of a planet's disc, in sensor pixels, from a
SER recording, and, given the planet's apparent equatorial diameter at that
moment, the working focal length of the whole optical train:

    image scale (arcsec/px) = apparent diameter (arcsec) / disc diameter (px)
    focal length (mm)       = 206.264806 x pixel size (um) / image scale

Why: on the 8SE the camera sits on a T-adapter, not at Celestron's design
back focus, and an SCT's focal length moves with back focus. A Barlow added
later changes it again. Jupiter's size is known for any moment, so its disc
is a ruler that is always in the frame.

Usage:
  python tools/disc_focal_length.py FILE.ser [FILE.ser ...]
      [--frames N]          frames sampled from each file (default 300)
      [--pixel-um UM]       sensor pixel size (needed for --diameter-arcsec)
      [--diameter-arcsec D] the planet's apparent equatorial diameter then
      [--axis-ratio Q]      apparent polar/equatorial ratio (Jupiter 0.9352)
      [--json]              one JSON object per file instead of text
  python tools/disc_focal_length.py --self-test

Nothing is written anywhere; files are only read.

How the diameter is measured (all of it is in measure_stack):
  1. Up to --frames frames spread through the file are read. On a colour
     camera only the green sites are used (the two G of each 2x2 cell
     averaged), because atmospheric dispersion stretches a full-colour disc
     by up to a couple of arcseconds toward the horizon; green is one
     narrow band. Measurements are in green-cell units and doubled back to
     sensor pixels at the end.
  2. The sharper half of them (gradient energy) is kept, each is centred on
     its own disc (sub-pixel), and they are averaged. Averaging raw frames,
     not a sharpened stack, because sharpening moves the limb.
  3. The limb is found on 360 rays (steepest fall) and an ellipse of fixed
     axis ratio is fitted to it, robustly: that gives the centre and the
     direction of the equator. The ratio is fixed because Jupiter's
     oblateness is known; a free-ratio fit is reported as a check.
  4. Phase: away from opposition a sliver of Jupiter is unlit on one side of
     the equator. The fit is made twice, each time leaving out one
     equatorial end; the larger is the lit, true limb.
  5. The steepest fall is not the limb: limb darkening and seeing pull it
     inward by a few tenths of a pixel to a pixel or more. So the radial
     profile (in the ellipse's own coordinates, unlit end left out) is
     fitted with a model disc - brightness (1 - r^2/R^2)^(p/2), blurred by a
     Gaussian, on a background - and R is that fit's. This is the figure
     reported.
  6. Uncertainty: the frames are split into five interleaved groups and each
     measured on its own (statistical), and the profile fit is repeated over
     a narrower range (model). Both are reported, and their quadrature sum.

What it cannot see: the ephemeris (the caller's), refraction squashing the
disc vertically by about 0.1% at 30 degrees altitude, and residual
dispersion within the green band. All small next to the few percent this is
for.
"""

import argparse
import json
import math
import os
import struct
import sys
import tempfile

try:
    import numpy as np
except ImportError:  # pragma: no cover - reported, not worked around
    np = None

ARCSEC_PER_RAD_MM = 206.264806       # 206264.806 arcsec/rad, um -> mm
JUPITER_AXIS_RATIO = 66854.0 / 71492.0   # polar / equatorial, 1-bar radii

# ------------------------------------------------------------------ SER


def read_header(path):
    with open(path, "rb") as f:
        h = f.read(178)
    if len(h) < 178:
        raise ValueError("%s: shorter than a SER header" % path)
    (lu, color, le, w, ht, depth, count) = struct.unpack("<7i", h[14:42])
    observer = h[42:82].split(b"\0")[0].decode("latin-1", "replace").strip()
    instrument = h[82:122].split(b"\0")[0].decode("latin-1", "replace").strip()
    telescope = h[122:162].split(b"\0")[0].decode("latin-1", "replace").strip()
    (dt_local, dt_utc) = struct.unpack("<qq", h[162:178])
    planes = 3 if color in (100, 101) else 1
    bps = 2 if depth > 8 else 1
    frame_bytes = w * ht * planes * bps
    size = os.path.getsize(path)
    frames = count
    whole = (size - 178) // frame_bytes if frame_bytes else 0
    if frames <= 0 or frames > whole:
        frames = whole           # unclosed recording: count from the size
    stamps = []
    if count > 0 and size >= 178 + count * frame_bytes + 8 * count:
        with open(path, "rb") as f:
            f.seek(178 + count * frame_bytes)
            raw = f.read(8 * count)
        stamps = list(struct.unpack("<%dq" % count, raw))
    return {
        "path": path, "color": color, "le_flag": le, "width": w, "height": ht,
        "depth": depth, "planes": planes, "bps": bps, "frames": frames,
        "frame_bytes": frame_bytes, "utc_ticks": dt_utc, "stamps": stamps,
        "observer": observer, "instrument": instrument, "telescope": telescope,
    }


def ticks_to_iso(t):
    if t <= 0:
        return ""
    # .NET ticks: 100 ns since 0001-01-01. 621355968000000000 = 1970-01-01.
    secs = (t - 621355968000000000) / 1e7
    import datetime
    d = datetime.datetime(1970, 1, 1) + datetime.timedelta(seconds=secs)
    return d.strftime("%Y-%m-%dT%H:%M:%S.%f")[:-3] + "Z"


def read_frame(f, info, i, swap):
    f.seek(178 + i * info["frame_bytes"])
    raw = f.read(info["frame_bytes"])
    if info["bps"] == 2:
        a = np.frombuffer(raw, dtype="<u2")
        if swap:
            a = a.byteswap()
    else:
        a = np.frombuffer(raw, dtype=np.uint8)
    if info["planes"] == 3:
        a = a.reshape(info["height"], info["width"], 3)
    else:
        a = a.reshape(info["height"], info["width"])
    return a.astype(np.float64)


def needs_swap(f, info):
    """16-bit byte order from the data: the right order is the smooth one
    (SerReader.h's rule; the header flag is written both ways in the wild)."""
    if info["bps"] != 2:
        return False
    f.seek(178)
    raw = f.read(info["frame_bytes"])
    le = np.frombuffer(raw, dtype="<u2").astype(np.float64)
    be = np.frombuffer(raw, dtype=">u2").astype(np.float64)
    rough = lambda a: float(np.mean(np.abs(np.diff(a))))
    return rough(be) < rough(le)


def green(a, color):
    """The green image and how many sensor pixels one of its pixels spans."""
    if color in (100, 101):               # RGB / BGR planes
        return a[:, :, 1], 1
    if color in (8, 11):                  # RGGB, BGGR: G at (0,1) and (1,0)
        h, w = (a.shape[0] // 2) * 2, (a.shape[1] // 2) * 2
        return 0.5 * (a[0:h:2, 1:w:2] + a[1:h:2, 0:w:2]), 2
    if color in (9, 10):                  # GRBG, GBRG: G at (0,0) and (1,1)
        h, w = (a.shape[0] // 2) * 2, (a.shape[1] // 2) * 2
        return 0.5 * (a[0:h:2, 0:w:2] + a[1:h:2, 1:w:2]), 2
    return a, 1                           # mono


# ------------------------------------------------------------ geometry


def bilinear(img, x, y):
    h, w = img.shape
    x = np.clip(x, 0, w - 1.001)
    y = np.clip(y, 0, h - 1.001)
    x0 = np.floor(x).astype(int)
    y0 = np.floor(y).astype(int)
    fx = x - x0
    fy = y - y0
    return ((1 - fx) * (1 - fy) * img[y0, x0] + fx * (1 - fy) * img[y0, x0 + 1]
            + (1 - fx) * fy * img[y0 + 1, x0] + fx * fy * img[y0 + 1, x0 + 1])


def shift(img, dx, dy):
    """img moved by (dx, dy) pixels, bilinear, edges held."""
    h, w = img.shape
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float64)
    return bilinear(img, xx - dx, yy - dy)


def background(img):
    b = np.concatenate([img[:3, :].ravel(), img[-3:, :].ravel(),
                        img[:, :3].ravel(), img[:, -3:].ravel()])
    return float(np.median(b))


def disc_centroid(img):
    bg = background(img)
    top = float(np.percentile(img, 99.5))
    m = img > bg + 0.3 * (top - bg)
    if m.sum() < 20:
        return None
    yy, xx = np.nonzero(m)
    wts = img[m] - bg
    return (float(np.sum(xx * wts) / wts.sum()), float(np.sum(yy * wts) / wts.sum()),
            math.sqrt(m.sum() / math.pi))


def rough_shape(img):
    """Centre, rough equatorial radius and major-axis angle from moments."""
    bg = background(img)
    top = float(np.percentile(img, 99.5))
    m = img > bg + 0.25 * (top - bg)
    yy, xx = np.nonzero(m)
    cx, cy = xx.mean(), yy.mean()
    dx, dy = xx - cx, yy - cy
    sxx, syy, sxy = (dx * dx).mean(), (dy * dy).mean(), (dx * dy).mean()
    phi = 0.5 * math.atan2(2 * sxy, sxx - syy)
    r = math.sqrt(m.sum() / math.pi)
    return cx, cy, r, phi, bg


def limb_points(img, cx, cy, r, step_deg=1.0):
    """The steepest fall along each ray from the centre, sub-pixel."""
    pts = []
    rs = np.arange(0.55 * r, 1.45 * r, 0.1)
    k = np.array([1, 4, 6, 4, 1], float)
    k /= k.sum()
    for deg in np.arange(0.0, 360.0, step_deg):
        t = math.radians(deg)
        x = cx + rs * math.cos(t)
        y = cy + rs * math.sin(t)
        prof = np.convolve(bilinear(img, x, y), k, mode="same")
        g = np.gradient(prof)
        g[:3] = 0
        g[-3:] = 0
        i = int(np.argmin(g))
        if i < 1 or i > len(g) - 2:
            continue
        den = g[i - 1] - 2 * g[i] + g[i + 1]
        off = 0.5 * (g[i - 1] - g[i + 1]) / den if den != 0 else 0.0
        rr = rs[i] + max(-1.0, min(1.0, off)) * 0.1
        pts.append((cx + rr * math.cos(t), cy + rr * math.sin(t)))
    return np.array(pts)


def ellipse_rho(x, y, cx, cy, phi, q):
    """Elliptical distance in equatorial pixels: equal to a on the limb of an
    ellipse of semi-major a along phi and semi-minor q x a."""
    c, s = math.cos(phi), math.sin(phi)
    u = (x - cx) * c + (y - cy) * s
    v = -(x - cx) * s + (y - cy) * c
    return np.sqrt(u * u + (v / q) ** 2), u, v


def lm(fun, p0, iters=60):
    """Levenberg-Marquardt on residuals, numeric Jacobian."""
    p = np.array(p0, float)
    lam = 1e-3
    r = fun(p)
    cost = float(r @ r)
    for _ in range(iters):
        J = np.empty((r.size, p.size))
        for j in range(p.size):
            d = 1e-6 * max(1.0, abs(p[j]))
            pp = p.copy()
            pp[j] += d
            J[:, j] = (fun(pp) - r) / d
        A = J.T @ J
        g = J.T @ r
        improved = False
        for _ in range(10):
            try:
                dp = np.linalg.solve(A + lam * np.diag(np.diag(A) + 1e-12), -g)
            except np.linalg.LinAlgError:
                lam *= 10
                continue
            pn = p + dp
            rn = fun(pn)
            cn = float(rn @ rn)
            if cn < cost:
                p, r, cost = pn, rn, cn
                lam = max(lam / 3, 1e-9)
                improved = True
                break
            lam *= 10
        if not improved or np.max(np.abs(dp)) < 1e-9:
            break
    return p, r


def fit_ellipse(pts, cx, cy, a, phi, q, free_q=False):
    """Robust fit of an ellipse (fixed axis ratio unless free_q) to points.
    Returns (cx, cy, a, phi, q, kept-mask)."""
    keep = np.ones(len(pts), bool)
    p = [cx, cy, a, phi] + ([q] if free_q else [])
    for _ in range(4):
        P = pts[keep]

        def res(v):
            qq = v[4] if free_q else q
            rho, _, _ = ellipse_rho(P[:, 0], P[:, 1], v[0], v[1], v[3], qq)
            return rho - v[2]
        p, _ = lm(res, p)
        qq = p[4] if free_q else q
        rho, _, _ = ellipse_rho(pts[:, 0], pts[:, 1], p[0], p[1], p[3], qq)
        rr = rho - p[2]
        mad = float(np.median(np.abs(rr[keep] - np.median(rr[keep])))) * 1.4826 + 1e-6
        nk = np.abs(rr - np.median(rr[keep])) < 3.5 * mad
        if nk.sum() < 0.5 * len(pts) or (nk == keep).all():
            keep = nk if nk.sum() >= 0.5 * len(pts) else keep
            break
        keep = nk
    qq = p[4] if free_q else q
    return p[0], p[1], p[2], p[3], qq, keep


def end_mask(pts, cx, cy, phi, q, sign, half_width_deg=50.0):
    """Points within half_width of one end (sign +1 or -1) of the major axis."""
    _, u, v = ellipse_rho(pts[:, 0], pts[:, 1], cx, cy, phi, q)
    ang = np.degrees(np.arctan2(v / q, u * sign))
    return np.abs(ang) < half_width_deg


# ------------------------------------------------------- profile model


def model_profile(rho, R, sigma, p, A, bg):
    """A limb-darkened disc's radial profile, blurred, on a background."""
    lo = float(min(rho.min(), R - 6 * abs(sigma) - 2))
    hi = float(max(rho.max(), R + 6 * abs(sigma) + 2))
    step = 0.05
    g = np.arange(lo, hi + step, step)
    x = np.clip(1.0 - (g / R) ** 2, 0.0, None)
    s = np.where(g < R, x ** (0.5 * abs(p)), 0.0)
    sg = max(abs(sigma), 0.05)
    k = np.arange(-6 * sg, 6 * sg + step, step)
    ker = np.exp(-0.5 * (k / sg) ** 2)
    ker /= ker.sum()
    pad = len(k) // 2
    sp = np.concatenate([np.full(pad, s[0]), s, np.full(pad, s[-1])])
    b = np.convolve(sp, ker, mode="valid")[: len(g)]
    return bg + A * np.interp(rho, g, b)


def radial_profile(img, cx, cy, phi, q, a, drop_sign, inner=0.5, outer=1.35, binw=0.25):
    h, w = img.shape
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float64)
    rho, u, v = ellipse_rho(xx, yy, cx, cy, phi, q)   # equatorial pixels
    ok = (rho > inner * a) & (rho < outer * a)
    if drop_sign:
        ang = np.degrees(np.arctan2(v / q, u * drop_sign))
        ok &= np.abs(ang) > 50.0
    r = rho[ok]
    val = img[ok]
    edges = np.arange(inner * a, outer * a + binw, binw)
    idx = np.digitize(r, edges) - 1
    cen, med = [], []
    for i in range(len(edges) - 1):
        sel = idx == i
        if sel.sum() >= 3:
            cen.append(0.5 * (edges[i] + edges[i + 1]))
            med.append(float(np.median(val[sel])))
    return np.array(cen), np.array(med)


def fit_profile(cen, med, a, bg0):
    top = float(np.max(med))

    def res(v):
        return (model_profile(cen, v[0], v[1], v[2], v[3], v[4]) - med) / max(top, 1e-9)
    best = None
    for p0 in (0.4, 1.0):
        for s0 in (1.0, 2.5):
            p, r = lm(res, [a, s0, p0, top - bg0, bg0])
            c = float(r @ r)
            if best is None or c < best[1]:
                best = (p, c)
    p = best[0]
    return {"R": float(p[0]), "sigma": abs(float(p[1])), "p": abs(float(p[2])),
            "A": float(p[3]), "bg": float(p[4]),
            "rms": math.sqrt(best[1] / max(1, len(cen)))}


# --------------------------------------------------------- measurement


def measure_stack(img, q=JUPITER_AXIS_RATIO):
    """Measure one averaged green image. Radii in image pixels."""
    cx, cy, r, phi, bg = rough_shape(img)
    pts = limb_points(img, cx, cy, r)
    if len(pts) < 60:
        raise ValueError("no limb found")
    cx, cy, a, phi, _, keep = fit_ellipse(pts, cx, cy, r, phi, q)
    if a < 0:
        a = -a
    # Which equatorial end is unlit: fit without each end, keep the larger.
    fits = []
    for sgn in (+1, -1):
        sel = ~end_mask(pts, cx, cy, phi, q, sgn)
        f = fit_ellipse(pts[sel], cx, cy, a, phi, q)
        fits.append((abs(f[2]), sgn, f))
    fits.sort(key=lambda t: -t[0])
    a_lit, drop, f = fits[0]
    a_other = fits[1][0]
    cx, cy, _, phi, _, _ = f
    # Phase signal: the full fit against the lit one.
    free = fit_ellipse(pts, cx, cy, a_lit, phi, q, free_q=True)
    cen, med = radial_profile(img, cx, cy, phi, q, a_lit, drop)
    prof = fit_profile(cen, med, a_lit, bg)
    cen2, med2 = radial_profile(img, cx, cy, phi, q, a_lit, drop, inner=0.75)
    prof2 = fit_profile(cen2, med2, a_lit, bg)
    return {
        "R": prof["R"], "R_narrow": prof2["R"], "edge_a": a_lit, "edge_a_other_end": a_other,
        "edge_a_all": abs(a), "sigma": prof["sigma"], "limb_p": prof["p"],
        "profile_rms": prof["rms"], "free_axis_ratio": float(free[4]),
        "cx": cx, "cy": cy, "phi_deg": math.degrees(phi) % 180.0,
        "dropped_end": drop, "limb_points": int(len(pts)),
    }


def stack_frames(path, nframes=2000, keep=400):
    """The `keep` sharpest of up to nframes frames spread through the file,
    each cut out around its disc and centred on it to a fraction of a
    pixel, sharpest first. Returns (crops, sharpness, sensor pixels per crop
    pixel, header, the crops' timestamps).

    Sharpest first because the limb is what is measured, and averaging
    frames blurred by seeing softens it: on the owner's Dec 12 SERs the
    sharper half of 300 frames gave a limb blurred by about 4.5 px (green),
    where the model's answer and the edge's disagreed by 11%. Only the
    `keep` best crops are held, so memory stays small."""
    import heapq
    info = read_header(path)
    n = info["frames"]
    if n <= 0:
        raise ValueError("%s: no frames" % path)
    idx = sorted(set(int(round(i)) for i in np.linspace(0, n - 1, min(n, nframes))))
    heap = []                                 # (sharpness, frame index, crop)
    half = None
    scale = 1
    with open(path, "rb") as f:
        swap = needs_swap(f, info)
        for i in idx:
            g, scale = green(read_frame(f, info, i, swap), info["color"])
            c = disc_centroid(g)
            if c is None:
                continue
            cx, cy, rad = c
            if half is None:
                half = int(rad * 1.6) + 10
            h, w = g.shape
            ix, iy = int(round(cx)), int(round(cy))
            x0, y0 = ix - half - 2, iy - half - 2
            if x0 < 0 or y0 < 0 or x0 + 2 * half + 4 > w or y0 + 2 * half + 4 > h:
                continue                      # disc too near the frame edge
            win = g[y0: y0 + 2 * half + 4, x0: x0 + 2 * half + 4]
            gy, gx = np.gradient(win)
            sh = float(np.mean(gx * gx + gy * gy))
            if len(heap) >= keep and sh <= heap[0][0]:
                continue
            # Centre: the disc's centroid lands on the window's middle.
            mid = half + 2.0
            crop = shift(win, mid - (cx - x0), mid - (cy - y0))[2:-2, 2:-2].astype(np.float32)
            item = (sh, i, crop)
            if len(heap) < keep:
                heapq.heappush(heap, item)
            else:
                heapq.heapreplace(heap, item)
    if len(heap) < 5:
        raise ValueError("%s: planet not found whole in enough frames" % path)
    heap.sort(key=lambda t: -t[0])
    crops = [t[2] for t in heap]
    sharp = [t[0] for t in heap]
    stamps = [info["stamps"][t[1]] for t in heap] if info["stamps"] else []
    return crops, sharp, scale, info, stamps


def measure_crops(crops, q=JUPITER_AXIS_RATIO, groups=5):
    """R (image px), its statistical and model 1-sigma, and the whole fit,
    for the average of these crops."""
    m = measure_stack(np.mean(crops, axis=0), q)
    parts = []
    for gi in range(groups):
        sub = crops[gi::groups]
        if len(sub) >= 3:
            try:
                parts.append(measure_stack(np.mean(sub, axis=0), q)["R"])
            except Exception:
                pass
    stat = float(np.std(parts, ddof=1) / math.sqrt(len(parts))) if len(parts) >= 3 else 0.1
    model = abs(m["R"] - m["R_narrow"])
    return m, stat, model


def measure_file(path, nframes=2000, q=JUPITER_AXIS_RATIO, groups=5, best=40, tiers=(40, 120, 400)):
    """The disc of the `best` sharpest frames, and, as a check that the
    answer does not depend on how soft the limb is, the same for wider
    tiers of frames (sharpest 40, 120, 400). A sound measurement gives
    the same diameter in every tier while the blur grows; a diameter that
    grows with the blur means the limb model is off and the number is not
    to be trusted."""
    keep = max(max(tiers), best)
    crops, sharp, scale, info, stamps = stack_frames(path, nframes, keep)
    use = crops[:best]
    m, stat, model = measure_crops(use, q, groups)
    tier_out = []
    for t in tiers:
        if t > len(crops) or t == best:
            continue
        try:
            tm, ts, tmod = measure_crops(crops[:t], q, groups)
            tier_out.append({"frames": t, "diameter_px": 2.0 * tm["R"] * scale,
                             "steepest_fall_diameter_px": 2.0 * tm["edge_a"] * scale,
                             "blur_sigma_px": tm["sigma"] * scale})
        except Exception:
            pass
    # The next tier's answer differs from this one's only through the
    # blur: that difference is charged to the model as well.
    if tier_out:
        model = math.hypot(model, abs(tier_out[0]["diameter_px"] / (2.0 * scale) - m["R"]))
    tot = math.hypot(stat, model)
    tier_out.insert(0, {"frames": len(use), "diameter_px": 2.0 * m["R"] * scale,
                        "steepest_fall_diameter_px": 2.0 * m["edge_a"] * scale,
                        "blur_sigma_px": m["sigma"] * scale})
    mid = ""
    st = stamps[:best]
    if st:
        mid = ticks_to_iso(int(np.median(st)))
    elif info["utc_ticks"] > 0:
        mid = ticks_to_iso(info["utc_ticks"])
    out = {
        "file": os.path.basename(path), "utc_mid": mid,
        "timestamps": "per frame" if st else ("header start" if mid else "none"),
        "width": info["width"], "height": info["height"], "color_id": info["color"],
        "depth": info["depth"], "frames_in_file": info["frames"], "frames_read": min(info["frames"], nframes),
        "frames_used": len(use),
        "sensor_px_per_image_px": scale,
        "diameter_px": 2.0 * m["R"] * scale,
        "diameter_sigma_px": 2.0 * tot * scale,
        "diameter_sigma_stat_px": 2.0 * stat * scale,
        "diameter_sigma_model_px": 2.0 * model * scale,
        "steepest_fall_diameter_px": 2.0 * m["edge_a"] * scale,
        "unlit_end_diameter_px": 2.0 * m["edge_a_other_end"] * scale,
        "blur_sigma_px": m["sigma"] * scale, "limb_darkening_p": m["limb_p"],
        "free_axis_ratio": m["free_axis_ratio"], "axis_ratio_assumed": q,
        "equator_angle_deg": m["phi_deg"], "profile_rms": m["profile_rms"],
        "tiers": tier_out,
        "instrument": info["instrument"], "telescope": info["telescope"],
    }
    return out


def focal_length(diam_px, sigma_px, diam_arcsec, pixel_um):
    scale = diam_arcsec / diam_px
    efl = ARCSEC_PER_RAD_MM * pixel_um / scale
    return scale, efl, efl * sigma_px / diam_px


# ------------------------------------------------------------ self-test


def write_ser(path, frames, color=8, depth=8, stamps=None):
    h, w = frames[0].shape
    bps = 2 if depth > 8 else 1
    with open(path, "wb") as f:
        f.write(b"LUCAM-RECORDER")
        f.write(struct.pack("<7i", 0, color, 0, w, h, depth, len(frames)))
        f.write(b"\0" * 120)
        f.write(struct.pack("<qq", 0, 639000000000000000))
        for fr in frames:
            a = np.clip(np.round(fr), 0, 255 if bps == 1 else 65535)
            f.write(a.astype("<u2" if bps == 2 else np.uint8).tobytes())
        if stamps:
            f.write(struct.pack("<%dq" % len(stamps), *stamps))


def synth_disc(w, h, cx, cy, R, q, phi_deg, p=0.8, sigma=1.5, peak=200.0, bg=8.0,
               phase_deg=0.0, noise=0.0, rng=None, oversample=4):
    """A limb-darkened oblate disc, optionally with a phase defect on the +u
    end, blurred by a Gaussian, at sub-pixel accuracy (oversampled)."""
    o = oversample
    yy, xx = np.mgrid[0:h * o, 0:w * o].astype(np.float64)
    xx = (xx + 0.5) / o - 0.5
    yy = (yy + 0.5) / o - 0.5
    phi = math.radians(phi_deg)
    rho, u, v = ellipse_rho(xx, yy, cx, cy, phi, q)
    rho = rho * 1.0 / R
    inside = rho < 1.0
    mu = np.sqrt(np.clip(1.0 - rho * rho, 0, 1))
    img = np.where(inside, peak * mu ** p, 0.0)
    if phase_deg > 0:
        # Terminator: the lit side's limb at +u is replaced by an ellipse of
        # semi-axis R cos(phase) along u.
        uu = u / R
        vv = v / (q * R)
        term = uu > np.sqrt(np.clip(1 - vv * vv, 0, 1)) * math.cos(math.radians(phase_deg))
        img = np.where(term, 0.0, img)
    img = img.reshape(h, o, w, o).mean(axis=(1, 3))
    # Gaussian blur, separable.
    k = np.arange(-int(5 * sigma) - 1, int(5 * sigma) + 2)
    ker = np.exp(-0.5 * (k / sigma) ** 2)
    ker /= ker.sum()
    img = np.apply_along_axis(lambda r: np.convolve(r, ker, mode="same"), 1, img)
    img = np.apply_along_axis(lambda c: np.convolve(c, ker, mode="same"), 0, img)
    img = img + bg
    if noise > 0:
        img = img + (rng or np.random.default_rng(1)).normal(0, noise, img.shape)
    return img


def mosaic(green_img, color=8):
    """A Bayer frame whose green sites carry green_img (R and B dimmer)."""
    h, w = green_img.shape
    out = np.zeros((2 * h, 2 * w))
    up = np.kron(green_img, np.ones((2, 2)))
    out[:] = up * 0.6                       # R and B: dimmer, still a disc
    if color == 8:
        out[0::2, 1::2] = green_img
        out[1::2, 0::2] = green_img
    return out


def self_test():
    if np is None:
        print("FAIL numpy is not installed")
        return 1
    fails = 0

    def check(ok, what, detail=""):
        nonlocal fails
        print("  [%s] %-60s %s" % ("PASS" if ok else "FAIL", what, detail))
        if not ok:
            fails += 1

    rng = np.random.default_rng(7)
    q = JUPITER_AXIS_RATIO
    print("disc_focal_length self-test")

    # 1. The arithmetic: Jupiter 45.0" over 221.7 px at 2.0 um.
    s, efl, se = focal_length(221.7, 0.4, 45.0, 2.0)
    check(abs(s - 0.20298) < 1e-4 and abs(efl - 2032.3) < 0.5,
          "45.0\" over 221.7 px at 2.0 um is 0.2030\"/px, 2032 mm", "%.4f, %.1f mm" % (s, efl))
    check(abs(se - efl * 0.4 / 221.7) < 1e-9, "and the error scales with it", "%.1f mm" % se)

    # 2. A still, known disc (green image, mono SER): radius 55.43 px.
    R = 55.43
    img = synth_disc(200, 180, 101.3, 88.7, R, q, 23.0, p=0.8, sigma=1.6, rng=rng, noise=1.0)
    m = measure_stack(img, q)
    check(abs(m["R"] - R) < 0.12, "a blurred limb-darkened disc: R within 0.12 px",
          "%.3f vs %.3f (steepest fall %.3f)" % (m["R"], R, m["edge_a"]))
    check(m["edge_a"] < R - 0.2, "the steepest fall alone would read it small",
          "%.3f" % m["edge_a"])
    check(abs(m["phi_deg"] - 23.0) < 3.0, "the equator's direction is found", "%.1f deg" % m["phi_deg"])
    check(abs(m["free_axis_ratio"] - q) < 0.01, "and its oblateness, fitted freely",
          "%.4f vs %.4f" % (m["free_axis_ratio"], q))

    # 3. Phase: 10 degrees takes a sliver off one equatorial end.
    img = synth_disc(200, 180, 100.0, 90.0, R, q, -40.0, p=0.8, sigma=1.6, phase_deg=10.0,
                     rng=rng, noise=1.0)
    m = measure_stack(img, q)
    check(abs(m["R"] - R) < 0.15, "with a 10 degree phase the lit limb still reads R",
          "%.3f vs %.3f (unlit end %.3f)" % (m["R"], R, m["edge_a_other_end"]))
    check(m["edge_a_other_end"] < m["edge_a"], "and the unlit end is the one left out",
          "%.3f < %.3f" % (m["edge_a_other_end"], m["edge_a"]))

    # 4. Sharper and blurrier seeing, stronger and weaker limb darkening.
    worst = 0.0
    for sig in (0.9, 2.5):
        for p in (0.4, 1.2):
            img = synth_disc(200, 180, 99.6, 90.2, R, q, 70.0, p=p, sigma=sig, rng=rng, noise=1.0)
            worst = max(worst, abs(measure_stack(img, q)["R"] - R))
    check(worst < 0.2, "seeing 0.9 to 2.5 px, darkening 0.4 to 1.2: within 0.2 px", "worst %.3f" % worst)

    # 5. A Bayer SER with seeing jitter, through the whole path, 8 and 16 bit.
    d = tempfile.mkdtemp(prefix="dfl_")
    try:
        for depth in (8, 16):
            frames, stamps = [], []
            for i in range(40):
                gx = 160.0 + rng.normal(0, 1.5)
                gy = 120.0 + rng.normal(0, 1.5)
                g = synth_disc(320, 240, gx, gy, R, q, 15.0, p=0.8, sigma=1.4 + 0.4 * (i % 3),
                               rng=rng, noise=1.0, peak=200.0 if depth == 8 else 50000.0,
                               oversample=2)
                frames.append(mosaic(g))
                stamps.append(639000000000000000 + i * 100000)
            path = os.path.join(d, "jup%d.ser" % depth)
            write_ser(path, frames, color=8, depth=depth, stamps=stamps)
            r = measure_file(path, nframes=40)
            want = 2 * R * 2
            check(abs(r["diameter_px"] - want) < 0.6,
                  "%d-bit Bayer SER: %.1f sensor px across" % (depth, want),
                  "%.2f +/- %.2f" % (r["diameter_px"], r["diameter_sigma_px"]))
            check(r["timestamps"] == "per frame" and r["utc_mid"].startswith("2025"),
                  "%d-bit: the trailer's timestamps give the mid-time" % depth, r["utc_mid"])
            check(r["diameter_sigma_px"] > 0 and r["diameter_sigma_px"] < 1.5,
                  "%d-bit: an uncertainty is given" % depth, "%.2f px" % r["diameter_sigma_px"])
    finally:
        for fn in os.listdir(d):
            os.remove(os.path.join(d, fn))
        os.rmdir(d)

    # Seeing that changes frame to frame, with wings: the sharpest frames
    # must read the disc, and the average of them all must read it larger
    # (which is what the owner's Dec 12 SERs did with 150 frames).
    d = tempfile.mkdtemp(prefix="dfl")
    try:
        rng = np.random.default_rng(11)
        R, frames, stamps = 40.0, [], []
        for k in range(160):
            core = float(np.clip(rng.lognormal(math.log(2.6), 0.35), 1.2, 7.0))
            cx, cy = 100 + rng.normal(0, 3), 80 + rng.normal(0, 3)
            a = synth_disc(200, 160, cx, cy, R, q, 30, p=1.2, sigma=core, phase_deg=9.77,
                           peak=900, bg=40, oversample=2)
            b = synth_disc(200, 160, cx, cy, R, q, 30, p=1.2, sigma=core * 2.5, phase_deg=9.77,
                           peak=900, bg=40, oversample=2)
            frames.append(mosaic(0.75 * a + 0.25 * b + rng.normal(0, 15, a.shape), 8) * 60)
            stamps.append(639000000000000000 + k * 45000)
        path = os.path.join(d, "seeing.ser")
        write_ser(path, frames, color=8, depth=16, stamps=stamps)
        r = measure_file(path, nframes=160, best=30, tiers=(30, 160))
        want = 4.0 * R
        check(abs(r["diameter_px"] - want) < 0.008 * want,
              "changing seeing: the sharpest 30 frames read the disc within 0.8%",
              "%.2f vs %.2f" % (r["diameter_px"], want))
        allf = r["tiers"][-1]
        check(allf["diameter_px"] > r["diameter_px"],
              "and the average of all of them reads it larger", "%.2f" % allf["diameter_px"])
        check(r["diameter_sigma_px"] >= abs(allf["diameter_px"] - r["diameter_px"]) * 0.99,
              "and that difference is in the uncertainty", "+/- %.2f" % r["diameter_sigma_px"])
    finally:
        for fn in os.listdir(d):
            os.remove(os.path.join(d, fn))
        os.rmdir(d)

    print("\n%s" % ("all passed" if not fails else "%d FAILED" % fails))
    return 1 if fails else 0


def main(argv):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("files", nargs="*")
    ap.add_argument("--frames", type=int, default=2000, help="frames read, spread through the file")
    ap.add_argument("--best", type=int, default=40, help="sharpest frames measured")
    ap.add_argument("--pixel-um", type=float)
    ap.add_argument("--diameter-arcsec", type=float)
    ap.add_argument("--axis-ratio", type=float, default=JUPITER_AXIS_RATIO)
    ap.add_argument("--json", action="store_true")
    ap.add_argument("--self-test", action="store_true")
    a = ap.parse_args(argv)
    if a.self_test:
        return self_test()
    if np is None:
        sys.stderr.write("disc_focal_length: needs numpy (python -m pip install numpy)\n")
        return 2
    if not a.files:
        ap.print_usage()
        return 2
    rc = 0
    for path in a.files:
        try:
            r = measure_file(path, a.frames, a.axis_ratio, best=a.best)
        except Exception as e:  # one bad file does not stop the rest
            sys.stderr.write("%s: %s\n" % (path, e))
            rc = 1
            continue
        if a.diameter_arcsec and a.pixel_um:
            s, efl, se = focal_length(r["diameter_px"], r["diameter_sigma_px"],
                                      a.diameter_arcsec, a.pixel_um)
            r.update({"arcsec_per_px": s, "focal_length_mm": efl, "focal_length_sigma_mm": se})
        if a.json:
            print(json.dumps(r))
        else:
            print("%s  %s (%s)" % (r["file"], r["utc_mid"] or "no time", r["timestamps"]))
            print("  %dx%d, colour id %d, %d-bit, %d of %d frames"
                  % (r["width"], r["height"], r["color_id"], r["depth"], r["frames_used"],
                     r["frames_in_file"]))
            print("  equatorial diameter %.2f +/- %.2f px (stat %.2f, model %.2f); "
                  "steepest fall %.2f; free axis ratio %.4f; blur sigma %.2f px"
                  % (r["diameter_px"], r["diameter_sigma_px"], r["diameter_sigma_stat_px"],
                     r["diameter_sigma_model_px"], r["steepest_fall_diameter_px"],
                     r["free_axis_ratio"], r["blur_sigma_px"]))
            for t in r["tiers"]:
                print("  sharpest %4d frames: diameter %.2f px, steepest fall %.2f, blur sigma %.2f"
                      % (t["frames"], t["diameter_px"], t["steepest_fall_diameter_px"],
                         t["blur_sigma_px"]))
            if "focal_length_mm" in r:
                print("  %.4f\"/px, focal length %.0f +/- %.0f mm"
                      % (r["arcsec_per_px"], r["focal_length_mm"], r["focal_length_sigma_mm"]))
    return rc


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
