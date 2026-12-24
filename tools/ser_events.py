#!/usr/bin/env python3
"""ser_events.py - Phase 203.3: find the moments worth keeping inside a SER.

The owner, 2026-12-13: "a Golden SER to keep is one that has a flash, moon
transits with GRS on Excellent viewing, a transition caught such as a
satellight, airplane, NEO etc." The flash and the crossing can only be seen
in the pixels, so this reads every frame once, coarsely, and looks for a
frame that changes where its neighbours do not:

  * Each frame is cut into GRID x GRID blocks, and each block is reduced to
    one mean over a sparse set of its pixels (every STEP-th row and column,
    so a Bayer SER is read in one colour). That is a few hundred numbers a
    frame, cheap enough in plain Python.
  * Each block's series is compared with its own running median (+-HALF
    frames). Its noise is that block's own median absolute deviation, so a
    block on the planet's limb, which seeing shakes all night, needs a far
    bigger change to count than a block of empty sky.
  * A frame with a block more than Z of its own noise away is an event
    frame; neighbouring event frames make one event.
      flash     most of the frame jumped together, for at most a few frames
      crossing  a few blocks changed, and the changed block moved across
                frames (something passed through the field)
      transient anything else that short (a cosmic ray, a hot burst)
    A change that lasts longer than MAX_EVENT_S is cloud or a slew, not an
    event, and is left out.

These are candidates for the owner to look at, not verdicts: a candidate
holds its SER back from deletion until he marks it golden or not.

    python tools\\ser_events.py <file.ser>        list the events in one SER
    python tools\\ser_events.py --self-test

Standard library only.
"""

import argparse
import array
import os
import struct
import sys
import tempfile

SER_HEADER = 178
GRID = 8            # blocks across and down
STEP = 2            # read every STEP-th row and column (even: one Bayer colour)
HALF = 7            # running median over 2*HALF+1 frames
Z = 8.0             # an event is a block more than Z of its own noise away
MIN_SIGMA_8BIT = 0.75   # noise floor, in 8-bit counts (scaled for 16-bit)
MAX_EVENT_S = 3.0   # longer than this is weather or a slew, not an event
FLASH_SHARE = 0.5   # a flash moves at least this share of the blocks
# Phase 203.7: what makes a SER a golden candidate. Z finds events; on a
# whole night of real SERs (2026-12-17, 58 SERs, about 50,000 frames each)
# seeing alone put a block past 8x its noise in almost every SER, up to
# about 17x across 5 blocks. The events worth his look were 27x and more.
# So an event makes a candidate only when it is a flash or reaches
# CANDIDATE_Z; weaker ones are still listed by this tool and counted.
CANDIDATE_Z = 20.0


def _median(v):
    s = sorted(v)
    n = len(s)
    return s[n // 2] if n % 2 else 0.5 * (s[n // 2 - 1] + s[n // 2])


def frame_geometry(path):
    """(w, h, planes, bytes per sample, frames, depth) from a SER header, or None."""
    with open(path, "rb") as f:
        hdr = f.read(SER_HEADER)
    if len(hdr) < SER_HEADER or hdr[:14] != b"LUCAM-RECORDER":
        return None
    _lu, colour, _le, w, h, depth, count = struct.unpack_from("<7i", hdr, 14)
    if w <= 0 or h <= 0 or not 1 <= depth <= 16:
        return None
    planes = 3 if colour in (100, 101) else 1
    bps = 2 if depth > 8 else 1
    frame_bytes = w * h * planes * bps
    whole = (os.path.getsize(path) - SER_HEADER) // frame_bytes
    frames = count if 0 < count <= whole else whole
    return w, h, planes, bps, frames, depth


def _decode16(raw, swap):
    a = array.array("H")
    a.frombytes(raw)
    if swap != (sys.byteorder == "big"):
        a.byteswap()
    return a


def block_means(path, progress=None):
    """Per frame, the GRID x GRID block means (a list of lists), and the
    frame's overall mean. Reads the file once, front to back."""
    g = frame_geometry(path)
    if not g:
        raise ValueError("not a SER file")
    w, h, planes, bps, frames, _depth = g
    frame_bytes = w * h * planes * bps
    row_px = w * planes
    bw, bh = max(1, w // GRID), max(1, h // GRID)
    nbx, nby = min(GRID, w), min(GRID, h)
    swap = None                 # 16-bit: which byte order, decided on frame 0
    out = []
    with open(path, "rb") as f:
        f.seek(SER_HEADER)
        for i in range(frames):
            raw = f.read(frame_bytes)
            if len(raw) < frame_bytes:
                break
            if bps == 2:
                if swap is None:
                    # The SER LittleEndian flag is written both ways by
                    # different programs. Mostly-dark sky decodes to small
                    # values in the right order and to noise in the wrong one.
                    a0, a1 = _decode16(raw, False), _decode16(raw, True)
                    swap = _median(a1[::97]) < _median(a0[::97])
                px = _decode16(raw, swap)
            else:
                px = raw
            blocks = []
            for by in range(nby):
                for bx in range(nbx):
                    s = n = 0
                    c0 = bx * bw * planes
                    c1 = c0 + bw * planes
                    for y in range(by * bh, (by + 1) * bh, STEP):
                        seg = px[y * row_px + c0: y * row_px + c1: STEP * planes]
                        s += sum(seg)
                        n += len(seg)
                    blocks.append(s / n if n else 0.0)
            out.append(blocks)
            if progress and i and i % 2000 == 0:
                progress(i, frames)
    return out


def find_events(blocks, stamps_ms=None, fps=None, depth=8, half=HALF, z=Z):
    """Events in a series of per-frame block means. Returns a list of dicts:
    kind, first and last frame, the frame's time (UTC ms) when stamps are
    given, the peak score (in noise units) and how many blocks moved."""
    n = len(blocks)
    if n < 2 * half + 3:
        return []
    nb = len(blocks[0])
    floor = MIN_SIGMA_8BIT * (2 ** (depth - 8) if depth > 8 else 1)
    resid = [[0.0] * nb for _ in range(n)]
    for b in range(nb):
        series = [blocks[t][b] for t in range(n)]
        r = []
        for t in range(n):
            lo, hi = max(0, t - half), min(n, t + half + 1)
            r.append(series[t] - _median(series[lo:hi]))
        a = sorted(abs(x) for x in r)
        # Seeing shakes a limb block between a few levels, so its median
        # deviation can be near zero while one frame in ten moves a lot: the
        # 90th percentile keeps that ordinary shaking from counting.
        sigma = max(1.4826 * a[len(a) // 2], a[int(0.9 * (len(a) - 1))] / 1.645, floor)
        for t in range(n):
            resid[t][b] = r[t] / sigma
    hits = []
    for t in range(n):
        moved = [b for b in range(nb) if abs(resid[t][b]) > z]
        if moved:
            hits.append((t, moved, max(abs(resid[t][b]) for b in moved)))
    # Neighbouring event frames are one event.
    events, cur = [], None
    for t, moved, peak in hits:
        if cur and t - cur["last"] <= 1:
            cur["last"] = t
            cur["frames"].append((t, moved))
            cur["peak"] = max(cur["peak"], peak)
        else:
            cur = {"first": t, "last": t, "frames": [(t, moved)], "peak": peak}
            events.append(cur)
    max_frames = max(3, int(round(MAX_EVENT_S * fps))) if fps else 3 * 30
    out = []
    for e in events:
        length = e["last"] - e["first"] + 1
        if length > max_frames:
            continue
        widest = max(len(m) for _t, m in e["frames"])
        if widest >= FLASH_SHARE * nb and length <= 3:
            kind = "flash"
        else:
            centres = []
            for _t, m in e["frames"]:
                centres.append(sorted(m)[len(m) // 2])
            kind = "crossing" if len(set(centres)) > 1 or (length >= 2 and widest <= nb // 4) else "transient"
        ev = {"kind": kind, "first": e["first"], "last": e["last"], "peak": round(e["peak"], 1), "blocks": widest}
        if stamps_ms and e["first"] < len(stamps_ms):
            ev["t_utc_ms"] = stamps_ms[e["first"]]
        out.append(ev)
    return out


def scan_file(path, stamps_ms=None, fps=None, progress=None):
    g = frame_geometry(path)
    if not g:
        raise ValueError("not a SER file")
    return find_events(block_means(path, progress), stamps_ms, fps, depth=g[5])


def worth_keeping(ev):
    """True when an event is strong enough to hold a SER back as a golden
    candidate: a flash, or any event at CANDIDATE_Z or more."""
    return ev["kind"] == "flash" or ev["peak"] >= CANDIDATE_Z


def describe(ev):
    if ev["first"] == ev["last"]:
        where = "frame %d" % ev["first"]
    else:
        where = "frames %d to %d" % (ev["first"], ev["last"])
    return "%s at %s (%.0fx noise, %d block%s)" % (ev["kind"], where, ev["peak"], ev["blocks"],
                                                   "" if ev["blocks"] == 1 else "s")


# ── Self-test ───────────────────────────────────────────────────

def write_scene_ser(path, frames=80, w=64, h=48, depth=8, streak=None, flash=None, seed=7, jitter=True):
    """A planet on dark sky with noise and a little seeing jitter. streak:
    (first frame, frames) a bright dot crossing the field; flash: a frame
    where everything brightens."""
    import random
    rnd = random.Random(seed)
    hdr = bytearray(SER_HEADER)
    hdr[0:14] = b"LUCAM-RECORDER"
    struct.pack_into("<7i", hdr, 14, 0, 0, 0, w, h, depth, frames)
    scale = 2 ** (depth - 8) if depth > 8 else 1
    with open(path, "wb") as f:
        f.write(hdr)
        for i in range(frames):
            dx = rnd.choice((-1, 0, 1)) if jitter else 0
            cx, cy = w // 2 + dx, h // 2
            px = []
            for y in range(h):
                for x in range(w):
                    v = 12 + rnd.randint(-3, 3)
                    if (x - cx) ** 2 + (y - cy) ** 2 < 12 ** 2:
                        v = 150 + rnd.randint(-4, 4)
                    if streak and streak[0] <= i < streak[0] + streak[1]:
                        sx = 4 + (i - streak[0]) * 14
                        if abs(x - sx) <= 3 and abs(y - 6) <= 3:
                            v = 240
                    if flash is not None and i == flash:
                        v = min(255, v + 80)
                    px.append(v * scale)
            if depth > 8:
                f.write(struct.pack("<%dH" % len(px), *px))
            else:
                f.write(bytes(px))


def self_test():
    fails = []

    def check(ok, what):
        print("  [%s] %s" % ("PASS" if ok else "FAIL", what))
        if not ok:
            fails.append(what)

    with tempfile.TemporaryDirectory() as d:
        quiet = os.path.join(d, "quiet.ser")
        write_scene_ser(quiet)
        ev = scan_file(quiet, fps=30)
        check(ev == [], "a planet with noise and seeing jitter: no events (%s)" % [describe(e) for e in ev])

        both = os.path.join(d, "both.ser")
        write_scene_ser(both, streak=(30, 4), flash=60)
        ev = scan_file(both, stamps_ms=[1000 * i for i in range(80)], fps=30)
        kinds = [(e["kind"], e["first"]) for e in ev]
        check(("crossing", 30) in kinds, "a dot crossing the field is a crossing at frame 30 (%s)" % kinds)
        check(("flash", 60) in kinds, "the whole frame brightening is a flash at frame 60 (%s)" % kinds)
        check(len(ev) == 2, "nothing else is reported")
        check([e.get("t_utc_ms") for e in ev] == [30000, 60000], "events carry the frame's time")

        deep = os.path.join(d, "deep.ser")
        write_scene_ser(deep, depth=12, flash=50)
        ev = scan_file(deep, fps=30)
        check([(e["kind"], e["first"]) for e in ev] == [("flash", 50)], "a 16-bit SER: the flash, read in the right byte order")

        cloud = os.path.join(d, "cloud.ser")
        write_scene_ser(cloud, frames=60, jitter=False)
        blocks = block_means(cloud)
        for t in range(20, 60):              # dims and stays dim: weather, not an event
            blocks[t] = [b * 0.4 for b in blocks[t]]
        check(all(e["kind"] != "flash" for e in find_events(blocks, fps=5)), "cloud that stays is not a flash")
        check(find_events(blocks[:10], fps=30) == [], "too short a SER to judge: no events")
        check(scan_file(both, fps=30) and describe(scan_file(both, fps=30)[0]).startswith("crossing at frames 30"),
              "events read as words")
        check(all(worth_keeping(e) for e in scan_file(both, fps=30)), "a bright crossing and a flash are worth keeping")
        check(not worth_keeping({"kind": "crossing", "peak": 17.0, "blocks": 5}),
              "a 17x crossing, the most seeing gave on 2026-12-17, is not a candidate")
        check(not worth_keeping({"kind": "transient", "peak": 9.0, "blocks": 1}), "a 9x transient is not a candidate")
        check(worth_keeping({"kind": "crossing", "peak": 27.0, "blocks": 6}), "a 27x crossing is a candidate")
        check(worth_keeping({"kind": "flash", "peak": 9.0, "blocks": 40}), "a flash is a candidate at any strength")

    print("%s (%d failure%s)" % ("FAILED" if fails else "ALL PASSED", len(fails), "" if len(fails) == 1 else "s"))
    return 1 if fails else 0


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("ser", nargs="?")
    ap.add_argument("--self-test", action="store_true")
    a = ap.parse_args(argv)
    if a.self_test:
        return self_test()
    if not a.ser:
        ap.error("give a SER, or --self-test")
    ev = scan_file(a.ser, fps=None, progress=lambda i, n: print("  frame %d of %d" % (i, n)))
    print("%d event%s in %s" % (len(ev), "" if len(ev) == 1 else "s", a.ser))
    for e in ev:
        print("  " + describe(e))
    return 0


if __name__ == "__main__":
    sys.exit(main())
