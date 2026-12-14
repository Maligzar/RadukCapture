#!/usr/bin/env python3
"""AstroBin acquisition CSVs from RadukCapture's observation records.

AstroBin's image page takes acquisition details pasted as CSV. For video
(planetary) captures its columns are date, time, frames, fps,
exposurePerFrame (ms), focalLength, iso, gain, seeing, transparency and
cmi/cmii/cmiii (AstroBin help: "Importing acquisitions from CSV"). Every
Light run's <name>_observation.txt already holds most of that, so this
writes it out:

  python tools/astrobin_csv.py <capture folder or *_observation.txt> [...]
      one <name>_astrobin.csv beside each run's record (header + one row)
  python tools/astrobin_csv.py --join image.csv <records or folders> [...]
      one CSV with a row per run, for an image stacked from several runs
  python tools/astrobin_csv.py --self-test

Options:
  --focal-length MM   the whole train's focal length, Barlow included; wins
                      over everything
  --rig PATH          for records with no focal length of their own, read it
                      from rig.ini: your own figure (FocalLengthOverrideMm),
                      else the one set for this train when it was adopted,
                      else FocalLengthMm x FocalReducer
  --utc-offset H      local time is UTC+H (default: this computer's time zone)
  --time-format F     HH:MM (default) or HH-MM, see below
  --recursive         look in sub-folders of a capture folder too
  --force             replace an existing _astrobin.csv (default: keep it)

What it will not do:
  - Invent a value. A field the record does not have, or one outside the
    range AstroBin accepts, is left blank and named on stderr. Since
    2026-12-14 each record carries the focal length its run used
    (focal_length_mm); an older record without one, given neither
    --focal-length nor --rig, gets a blank.
  - Fill seeing or transparency. RadukCapture's seeing score only ranks runs
    of one night against each other; it is not AstroBin's 1-5 scale. Those
    columns and iso are left out; set seeing on AstroBin by hand.
  - Overwrite a CSV someone may have edited, unless --force.
  - Write for a Dark/Flat/Bias run or a run that kept no frames.

UNCONFIRMED: AstroBin's help gives the time as "HH-MM, local time". That is
probably HH:MM written loosely, which is the default here; --time-format
HH-MM writes it literally. AstroBin ignores a value it cannot read, so a
wrong guess loses the time, not the row. Paste one row and check.

The date and time are the run's start, in local time as AstroBin asks.

Saturn: the app records Jupiter's meridians only. For a Saturn run with
none recorded, cmiii is worked out here: Saturn's System III central
meridian at mid-run (the IAU rotation, W = 38.90 + 810.7939024 d, and
pole, recalled from the IAU working group's reports), seen from the Earth
with light time, from Standish's approximate orbital elements. The same
code gives Jupiter's System III within 0.04 deg of JPL Horizons (the
self-test checks seven dates), and its Saturn position agrees with the
app's own ephemeris to about 0.15 deg, so take it as good to about 0.2
deg (about 20 seconds of Saturn's rotation). cmi and cmii stay blank:
Saturn's Systems I and II have no constants here to compute them from.
Standard library only.
"""
import argparse
import configparser
import datetime as dt
import glob
import math
import os
import sys
import tempfile

COLUMNS = ["date", "time", "frames", "fps", "exposurePerFrame", "focalLength",
           "gain", "cmi", "cmii", "cmiii"]
SUFFIX = "_observation.txt"
OUT_SUFFIX = "_astrobin.csv"
TIME_FORMATS = {"HH:MM": "%H:%M", "HH-MM": "%H-%M"}


def parse_record(text):
    """key -> value of an observation record, or None if it is not one."""
    rec = {}
    for raw in text.splitlines():
        line = raw.strip()
        if not line or line.startswith("#") or "=" not in line:
            continue
        k, v = line.split("=", 1)
        rec[k.strip()] = v.strip()
    if not rec.get("format", "").startswith("raduk-observation "):
        return None
    return rec


def num(rec, key):
    """A finite float from the record, or None."""
    try:
        v = float(rec.get(key, ""))
    except ValueError:
        return None
    return v if math.isfinite(v) else None


def fmt(v, decimals):
    """Fixed point with a '.', trailing zeros dropped: never 1e-05, never '1,5'."""
    s = "%.*f" % (decimals, v)
    if "." in s:
        s = s.rstrip("0").rstrip(".")
    return "0" if s in ("-0", "") else s


def ranged(v, lo, hi, decimals, name, warn):
    """v rounded as AstroBin keeps it, if inside [lo, hi]; otherwise blank and a warning."""
    if v is None:
        return ""
    r = round(v, decimals)
    if r < lo or r > hi:
        warn.append("%s %s is outside AstroBin's %s to %s: left blank" % (name, fmt(v, decimals), lo, hi))
        return ""
    return fmt(r, decimals)


def meridian(v):
    """0 to 359.99, as AstroBin takes it: 359.996 rounds to 360.00, which is 0."""
    if v is None:
        return ""
    r = round(v % 360.0, 2)
    if r >= 360.0:
        r = 0.0
    return fmt(r, 2)


# ---------------------------------------------------------------- Saturn's System III

# Standish, "Keplerian Elements for Approximate Positions of the Major
# Planets" (JPL), table 1, 1800-2050: a, e, I, L, long. perihelion, node,
# each with its rate per Julian century, J2000 ecliptic and equinox.
_ELEMENTS = {
    "EMB":     (1.00000261, 0.00000562, 0.01671123, -0.00004392, -0.00001531, -0.01294668,
                100.46457166, 35999.37244981, 102.93768193, 0.32327364, 0.0, 0.0),
    "Jupiter": (5.20288700, -0.00011607, 0.04838624, -0.00013253, 1.30439695, -0.00183714,
                34.39644051, 3034.74612775, 14.72847983, 0.21252668, 100.47390909, 0.20469106),
    "Saturn":  (9.53667594, -0.00125060, 0.05386179, -0.00050991, 2.48599187, 0.00193609,
                49.95424423, 1222.49362201, 92.59887831, -0.41897216, 113.66242448, -0.28867794),
}
# IAU pole (RA, Dec) and prime meridian W, T in centuries and d in days
# from J2000 TDB. System III for both planets.
_ROTATION = {
    "Jupiter": lambda T, d: (268.056595 - 0.006499 * T, 64.495303 + 0.002413 * T, 284.95 + 870.5360000 * d),
    "Saturn":  lambda T, d: (40.589 - 0.036 * T, 83.537 - 0.004 * T, 38.90 + 810.7939024 * d),
}
_DELTA_T_SEC = 69.2          # TT - UT, as the app uses (src/sky/LunarGeometry.h)
_AU_PER_DAY = 173.1446       # light


def _helio(name, jd_tt):
    """Heliocentric position, AU, in the J2000 equatorial frame."""
    T = (jd_tt - 2451545.0) / 36525.0
    a, ar, e, er, i, ir, L, Lr, w, wr, node, noder = _ELEMENTS[name]
    a += ar * T; e += er * T; i += ir * T; L += Lr * T; w += wr * T; node += noder * T
    M = math.radians((L - w + 180.0) % 360.0 - 180.0)
    E = M + e * math.sin(M)
    for _ in range(30):
        E -= (E - e * math.sin(E) - M) / (1.0 - e * math.cos(E))
    xp, yp = a * (math.cos(E) - e), a * math.sqrt(1.0 - e * e) * math.sin(E)
    om, nd, inc = math.radians(w - node), math.radians(node), math.radians(i)
    co, so, cn, sn, ci, si = math.cos(om), math.sin(om), math.cos(nd), math.sin(nd), math.cos(inc), math.sin(inc)
    x = (co * cn - so * sn * ci) * xp + (-so * cn - co * sn * ci) * yp
    y = (co * sn + so * cn * ci) * xp + (-so * sn + co * cn * ci) * yp
    z = (so * si) * xp + (co * si) * yp
    eps = math.radians(23.43928)
    return (x, y * math.cos(eps) - z * math.sin(eps), y * math.sin(eps) + z * math.cos(eps))


def system_iii(name, jd_ut):
    """The System III central meridian (west longitude, degrees) of Jupiter
    or Saturn as seen from the Earth at jd_ut, light time included."""
    jd = jd_ut + _DELTA_T_SEC / 86400.0
    earth = _helio("EMB", jd)
    tau, g, dist = 0.0, None, 0.0
    for _ in range(4):
        p = _helio(name, jd - tau)
        g = [p[k] - earth[k] for k in range(3)]
        dist = math.sqrt(sum(c * c for c in g))
        tau = dist / _AU_PER_DAY
    d = jd - tau - 2451545.0
    ra0, dec0, W = _ROTATION[name](d / 36525.0, d)
    ra0, dec0 = math.radians(ra0), math.radians(dec0)
    pole = (math.cos(dec0) * math.cos(ra0), math.cos(dec0) * math.sin(ra0), math.sin(dec0))
    node = (-math.sin(ra0), math.cos(ra0), 0.0)   # where the planet's equator crosses the Earth's
    q = (pole[1] * node[2] - pole[2] * node[1], pole[2] * node[0] - pole[0] * node[2],
         pole[0] * node[1] - pole[1] * node[0])
    s = [-c / dist for c in g]                    # from the planet to the Earth
    ang = math.degrees(math.atan2(sum(s[k] * q[k] for k in range(3)), sum(s[k] * node[k] for k in range(3))))
    return (W - ang) % 360.0


def _is_saturn(rec):
    return any("saturn" in rec.get(k, "").lower() for k in ("target", "profile", "file"))


def _mid_run_jd(rec):
    start = parse_utc(rec.get("start_utc", ""))
    if start is None:
        return None
    dur = num(rec, "duration_s") or 0.0
    return start.timestamp() / 86400.0 + 2440587.5 + max(dur, 0.0) / 2.0 / 86400.0


def parse_utc(s):
    try:
        return dt.datetime.strptime(s, "%Y-%m-%dT%H:%M:%SZ").replace(tzinfo=dt.timezone.utc)
    except ValueError:
        return None


def to_local(utc, utc_offset):
    if utc_offset is None:
        return utc.astimezone()          # this computer's zone
    return utc.astimezone(dt.timezone(dt.timedelta(hours=utc_offset)))


def row_for(rec, focal_mm, utc_offset, time_format, warn):
    """The CSV row (a list in COLUMNS order) for one run, or None if it gets none."""
    if rec.get("frame_type", "Light") != "Light":
        return None
    frames = num(rec, "frames")
    if frames is None or frames <= 0:
        return None
    start = parse_utc(rec.get("start_utc", ""))
    date = time = ""
    if start is None:
        warn.append("no start_utc: date and time left blank")
    else:
        local = to_local(start, utc_offset)
        date = local.strftime("%Y-%m-%d")
        time = local.strftime(TIME_FORMATS[time_format])
    fps = num(rec, "effective_fps")
    if fps is None or fps <= 0:
        dur = num(rec, "duration_s")
        fps = frames / dur if dur and dur > 0 else None
    if focal_mm is None:
        warn.append("focalLength left blank: give --focal-length or --rig")
    cm3 = num(rec, "cm_sys3_deg")
    if cm3 is None and _is_saturn(rec):
        jd = _mid_run_jd(rec)
        if jd is not None:
            cm3 = system_iii("Saturn", jd)   # computed here: the record has none
    return [
        date,
        time,
        str(int(frames)),
        ranged(fps, 0.00001, 1e9, 5, "fps", warn),
        ranged(num(rec, "exposure_ms"), 0.01, 99999.99, 2, "exposurePerFrame", warn),
        ranged(focal_mm, 1, 1e7, 0, "focalLength", warn),
        ranged(num(rec, "gain"), -1e9, 1e9, 2, "gain", warn),
        meridian(num(rec, "cm_sys1_deg")),
        meridian(num(rec, "cm_sys2_deg")),
        meridian(cm3),
    ]


def csv_text(rows):
    """Header and rows, comma separated with no spaces, as AstroBin's paste box wants."""
    return "".join(",".join(r) + "\n" for r in [COLUMNS] + rows)


def _train_key(get):
    """RigConfig::TrainKey(), from rig.ini's values."""
    pix = float(get("CameraPixelUm", "2.0"))
    red = float(get("FocalReducer", "1"))
    adc = float(get("ADCFitted", "0")) != 0.0
    optics = get("TrainOptics", "Celestron T-adapter") or "nothing"
    return "%s | %s | %s %.2f um | x%.2f | %s" % (
        get("TelescopeName", "Celestron 8SE"), optics, get("CameraName", "ZWO ASI678MC"),
        pix, red, "ADC" if adc else "no ADC")


def focal_from_rig(path):
    """The focal length the app uses (ImagingTrain::EffectiveFocalMm): your
    own figure, else the measured one set for this train when it was
    adopted, else nominal (FocalLengthMm x FocalReducer)."""
    # rig.ini is written by Windows' profile API: duplicate keys and odd
    # lines are possible, so read leniently and take what is there.
    cp = configparser.ConfigParser(strict=False, interpolation=None)
    cp.optionxform = str
    try:
        with open(path, encoding="utf-8-sig", errors="replace") as f:
            cp.read_string(f.read())
    except (OSError, configparser.Error):
        return None
    if not cp.has_section("Rig") or not cp.has_option("Rig", "FocalLengthMm"):
        return None

    def get(k, d=""):
        return cp.get("Rig", k, fallback=d).strip()
    try:
        fl = float(get("FocalLengthMm"))
        red = float(get("FocalReducer", "1"))
    except ValueError:
        return None
    try:
        own = float(get("FocalLengthOverrideMm", "0") or 0)
        if own > 0:
            return own
        if get("FocalLengthSetAdopted", "0") == "1" and get("FocalLengthSetTrain") == _train_key(get):
            m = float(get("FocalLengthSetMeasuredMm", "0") or 0)
            if m > 0:
                return m
    except ValueError:
        pass
    return fl * red if fl > 0 and red > 0 else None


def find_records(paths, recursive):
    out = []
    for p in paths:
        if os.path.isdir(p):
            pat = os.path.join(p, "**", "*" + SUFFIX) if recursive else os.path.join(p, "*" + SUFFIX)
            out.extend(sorted(glob.glob(pat, recursive=recursive)))
        else:
            out.append(p)
    seen, uniq = set(), []
    for p in out:
        k = os.path.normcase(os.path.abspath(p))
        if k not in seen:
            seen.add(k)
            uniq.append(p)
    return uniq


def write_atomic(path, text):
    """All or nothing: a crash leaves the old file or none, never half a CSV."""
    d = os.path.dirname(os.path.abspath(path))
    fd, tmp = tempfile.mkstemp(prefix=".astrobin_", suffix=".tmp", dir=d)
    try:
        with os.fdopen(fd, "w", encoding="ascii", newline="\n") as f:
            f.write(text)
        os.replace(tmp, path)
    except BaseException:
        if os.path.exists(tmp):
            os.remove(tmp)
        raise


def run(argv, out=sys.stdout, err=sys.stderr):
    ap = argparse.ArgumentParser(description="AstroBin acquisition CSVs from observation records")
    ap.add_argument("paths", nargs="*")
    ap.add_argument("--join")
    ap.add_argument("--focal-length", type=float)
    ap.add_argument("--rig")
    ap.add_argument("--utc-offset", type=float)
    ap.add_argument("--time-format", choices=sorted(TIME_FORMATS), default="HH:MM")
    ap.add_argument("--recursive", action="store_true")
    ap.add_argument("--force", action="store_true")
    a = ap.parse_args(argv)
    if not a.paths:
        ap.print_usage(err)
        return 2

    focal = a.focal_length
    if focal is None and a.rig:
        focal = focal_from_rig(a.rig)
        if focal is None:
            err.write("astrobin_csv: no [Rig] FocalLengthMm in %s\n" % a.rig)

    status = 0
    joined = []          # (start, row) for --join
    wrote = kept = skipped = 0
    for path in find_records(a.paths, a.recursive):
        try:
            with open(path, encoding="utf-8", errors="replace") as f:
                rec = parse_record(f.read())
        except OSError as e:
            err.write("astrobin_csv: %s: %s\n" % (path, e))
            status = 1
            continue
        if rec is None:
            err.write("astrobin_csv: %s: not a RadukCapture observation record\n" % path)
            status = 1
            continue
        warn = []
        # The command line wins; then the focal length the run used.
        f_run = focal if a.focal_length is not None else (num(rec, "focal_length_mm") or focal)
        row = row_for(rec, f_run, a.utc_offset, a.time_format, warn)
        name = os.path.basename(path)
        for w in warn:
            err.write("astrobin_csv: %s: %s\n" % (name, w))
        if row is None:
            skipped += 1
            continue
        if a.join:
            joined.append((rec.get("start_utc", ""), name, row))
            continue
        target = path[: -len(SUFFIX)] + OUT_SUFFIX if path.endswith(SUFFIX) else path + OUT_SUFFIX
        if os.path.exists(target) and not a.force:
            kept += 1
            continue
        write_atomic(target, csv_text([row]))
        wrote += 1

    if a.join:
        if not joined:
            err.write("astrobin_csv: no Light run with frames among the inputs; %s not written\n" % a.join)
            return status or 1
        if os.path.exists(a.join) and not a.force:
            err.write("astrobin_csv: %s exists; --force to replace it\n" % a.join)
            return 1
        joined.sort(key=lambda t: (t[0], t[1]))
        write_atomic(a.join, csv_text([r for _, _, r in joined]))
        out.write("astrobin_csv: %d run(s) in %s\n" % (len(joined), a.join))
    else:
        out.write("astrobin_csv: %d written, %d kept as they were, %d not Light runs with frames\n"
                  % (wrote, kept, skipped))
    return status


# ---------------------------------------------------------------- self-test

SAMPLE = """# RadukCapture observation record - one capture, one file
format = raduk-observation 1
file = 2026-12-06-0512_3-Raduk-Jupiter.ser
target = Jupiter
frame_type = Light
start_utc = 2026-12-06T05:12:30Z
end_utc = 2026-12-06T05:14:30Z
duration_s = 120.00
frames = 5640
exposure_ms = 8.500
gain = 280
cm_sys1_deg = 12.34
cm_sys2_deg = 359.996
cm_sys3_deg = 99.25
effective_fps = 47.00
"""


def self_test():
    fails = []

    def ok(cond, what):
        print("  [%s] %s" % ("PASS" if cond else "FAIL", what))
        if not cond:
            fails.append(what)

    rec = parse_record(SAMPLE)
    ok(rec is not None and rec["frames"] == "5640", "an observation record parses")
    ok(parse_record("format = something else\nframes = 1\n") is None, "anything else is refused")

    warn = []
    r = row_for(rec, 4064.0, -7.0, "HH:MM", warn)
    ok(r is not None and len(r) == len(COLUMNS), "a Light run with frames gets a row")
    ok(r[0] == "2026-12-05" and r[1] == "22:12",
       "date and time are the start in local time, the day before in UTC-7: %s %s" % (r[0], r[1]))
    ok(r[2] == "5640" and r[3] == "47" and r[4] == "8.5" and r[5] == "4064" and r[6] == "280",
       "frames, fps, exposure in ms, focal length and gain: %s" % r[2:7])
    ok(r[7] == "12.34" and r[8] == "0" and r[9] == "99.25",
       "meridians to 0.01, 359.996 wrapping to 0: %s" % r[7:])
    ok(warn == [], "nothing to warn about")
    ok(row_for(rec, 4064.0, -7.0, "HH-MM", [])[1] == "22-12", "the time format switches")

    nofps = dict(rec); del nofps["effective_fps"]
    ok(row_for(nofps, None, 0.0, "HH:MM", [])[3] == "47", "without effective_fps, frames over duration")
    w = []
    ok(row_for(nofps, None, 0.0, "HH:MM", w)[5] == "" and any("focalLength" in x for x in w),
       "no focal length: blank, and said")

    saturn = dict(rec)
    for k in ("cm_sys1_deg", "cm_sys2_deg", "cm_sys3_deg"):
        del saturn[k]
    ok(row_for(saturn, 4064.0, 0.0, "HH:MM", [])[7:] == ["", "", ""], "no meridians: blank columns")

    # Saturn's System III, computed when the record has none. First the
    # method itself, on Jupiter, against JPL Horizons' saved System III
    # (tests/jupiter_fixtures.h, 0h UT on each date).
    horizons = [(2026, 11, 13, 346.451590), (2026, 11, 28, 84.625564), (2026, 12, 13, 183.438807),
                (2026, 12, 28, 282.852536), (2027, 1, 12, 22.751110), (2027, 1, 27, 122.920947),
                (2027, 2, 11, 223.067265)]
    worst = 0.0
    for y, m, d_, want in horizons:
        jd = dt.datetime(y, m, d_, tzinfo=dt.timezone.utc).timestamp() / 86400.0 + 2440587.5
        worst = max(worst, abs((system_iii("Jupiter", jd) - want + 180.0) % 360.0 - 180.0))
    ok(worst < 0.05, "the System III method gives Jupiter within 0.05 deg of Horizons: %.3f" % worst)
    jd0 = dt.datetime(2026, 12, 12, 1, 40, tzinfo=dt.timezone.utc).timestamp() / 86400.0 + 2440587.5
    rate = ((system_iii("Saturn", jd0 + 1.0) - system_iii("Saturn", jd0)) % 360.0)
    # A day's change is the rotation less the change in the angle we see
    # Saturn from, a few hundredths of a degree a day.
    ok(abs(rate - (810.7939024 % 360.0)) < 0.2, "Saturn's System III turns 810.79 deg a day: %.3f mod 360" % rate)
    sat = dict(saturn, target="Saturn", file="2026-12-12-0140_2-Saturn.ser",
               start_utc="2026-12-12T01:36:29Z", duration_s="455.00")
    r = row_for(sat, 4064.0, -7.0, "HH:MM", [])
    want = meridian(system_iii("Saturn", _mid_run_jd(sat)))
    ok(r[7] == "" and r[8] == "" and r[9] == want and want != "",
       "a Saturn run with no meridians gets cmiii at mid-run, cmi and cmii blank: %s" % r[7:])
    ok(abs(_mid_run_jd(sat) - (jd0 - (3 * 60 + 31) / 86400.0 + 227.5 / 86400.0)) < 1e-6,
       "mid-run is the start plus half the length")
    ok(row_for(dict(sat, cm_sys3_deg="12.5"), 4064.0, 0.0, "HH:MM", [])[9] == "12.5",
       "a recorded meridian is kept, never replaced")
    ok(row_for(dict(sat, start_utc=""), 4064.0, 0.0, "HH:MM", [])[9] == "",
       "no start time: no meridian")

    bad = dict(rec); bad["exposure_ms"] = "0.001"
    w = []
    ok(row_for(bad, 4064.0, 0.0, "HH:MM", w)[4] == "" and any("exposurePerFrame" in x for x in w),
       "an exposure below AstroBin's 0.01 ms is left blank, and said")
    ok(row_for(dict(rec, frame_type="Dark"), 4064.0, 0.0, "HH:MM", []) is None, "a Dark run gets none")
    ok(row_for(dict(rec, frames="0"), 4064.0, 0.0, "HH:MM", []) is None, "a run with no frames gets none")
    ok(fmt(0.00001, 5) == "0.00001" and fmt(1.5, 2) == "1.5" and fmt(-0.0, 2) == "0",
       "numbers are fixed point with a '.', never exponent form")
    text = csv_text([r])
    ok(text.splitlines()[0] == ",".join(COLUMNS) and ", " not in text, "header first, no spaces at commas")

    with tempfile.TemporaryDirectory() as d:
        rig = os.path.join(d, "rig.ini")
        with open(rig, "w") as f:
            f.write("[Rig]\nFocalLengthMm=2032\nFocalReducer=2\n")
        ok(focal_from_rig(rig) == 4064.0, "focal length from rig.ini, Barlow included")
        odd = os.path.join(d, "odd.ini")
        with open(odd, "w", encoding="utf-8-sig") as f:
            f.write("[Rig]\nFocalLengthMm=2032\nFocalLengthMm=2032\n; a note\n")
        ok(focal_from_rig(odd) == 2032.0, "a rig.ini with a BOM and a repeated key still reads")
        ok(focal_from_rig(os.path.join(d, "none.ini")) is None, "a missing rig.ini gives no focal length")
        key = "Celestron 8SE | Celestron T-adapter | ZWO ASI678MC 2.00 um | x1.00 | no ADC"
        set_ = os.path.join(d, "set.ini")
        with open(set_, "w") as f:
            f.write("[Rig]\nFocalLengthMm=2032.000000\nFocalReducer=1.000000\nCameraPixelUm=2.000000\n"
                    "FocalLengthSetTrain=%s\nFocalLengthSetAdopted=1\nFocalLengthSetMeasuredMm=2201.0\n" % key)
        ok(focal_from_rig(set_) == 2201.0, "a measured focal length adopted for this train is used")
        with open(set_, "a") as f:
            f.write("FocalReducer=2.000000\n")
        ok(focal_from_rig(set_) == 4064.0, "but not once the train has changed (a Barlow): nominal")
        own = os.path.join(d, "own.ini")
        with open(own, "w") as f:
            f.write("[Rig]\nFocalLengthMm=2032\nFocalLengthOverrideMm=2100.0\n")
        ok(focal_from_rig(own) == 2100.0, "your own figure wins")
        ok(row_for(dict(rec, focal_length_mm="2032.0"), num(dict(rec, focal_length_mm="2032.0"), "focal_length_mm"),
                   0.0, "HH:MM", [])[5] == "2032", "a record's own focal length reads")

        a = os.path.join(d, "runA" + SUFFIX)
        b = os.path.join(d, "runB" + SUFFIX)
        with open(a, "w") as f:
            f.write(SAMPLE)
        with open(b, "w") as f:
            f.write(SAMPLE.replace("05:12:30Z", "04:50:00Z"))
        with open(os.path.join(d, "junk" + SUFFIX), "w") as f:
            f.write("not a record\n")
        sink = open(os.devnull, "w")
        st = run([d, "--rig", rig, "--utc-offset", "-7"], out=sink, err=sink)
        outA = os.path.join(d, "runA" + OUT_SUFFIX)
        ok(st == 1 and os.path.exists(outA) and os.path.exists(os.path.join(d, "runB" + OUT_SUFFIX)),
           "a folder: one CSV per run, and a bad record makes the exit code 1")
        with open(outA) as f:
            ok(f.read() == csv_text([row_for(rec, 4064.0, -7.0, "HH:MM", [])]), "and the file is that row")
        e = os.path.join(d, "own")
        os.mkdir(e)
        with open(os.path.join(e, "runC" + SUFFIX), "w") as f:
            f.write(SAMPLE + "focal_length_mm = 2086.0\n")
        run([e, "--rig", rig], out=sink, err=sink)
        with open(os.path.join(e, "runC" + OUT_SUFFIX)) as f:
            ok(f.read().splitlines()[1].split(",")[5] == "2086", "the run's own focal length beats rig.ini")
        run([e, "--focal-length", "1999", "--force"], out=sink, err=sink)
        with open(os.path.join(e, "runC" + OUT_SUFFIX)) as f:
            ok(f.read().splitlines()[1].split(",")[5] == "1999", "and --focal-length beats the run's")
        with open(outA, "w") as f:
            f.write("edited\n")
        run([a, "--rig", rig], out=sink, err=sink)
        with open(outA) as f:
            ok(f.read() == "edited\n", "an existing CSV is kept without --force")
        run([a, "--rig", rig, "--force"], out=sink, err=sink)
        with open(outA) as f:
            ok(f.read().startswith("date,time"), "and replaced with it")
        j = os.path.join(d, "image.csv")
        ok(run(["--join", j, a, b, a, "--rig", rig, "--utc-offset", "-7"], out=sink, err=sink) == 0,
           "--join runs clean")
        with open(j) as f:
            lines = f.read().splitlines()
        ok(len(lines) == 3 and lines[0] == ",".join(COLUMNS) and lines[1].startswith("2026-12-05,21:50,"),
           "--join: one header, each run once, earliest first")
        leftovers = [n for n in os.listdir(d) if n.startswith(".astrobin_")]
        ok(leftovers == [], "no temporary files left behind")
        sink.close()

    print("astrobin_csv self-test: %s" % ("PASS" if not fails else "FAIL (%d)" % len(fails)))
    return 0 if not fails else 1


if __name__ == "__main__":
    if "--self-test" in sys.argv[1:]:
        sys.exit(self_test())
    sys.exit(run(sys.argv[1:]))
