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
  --focal-length MM   the whole train's focal length, Barlow included
  --rig PATH          or read it from rig.ini ([Rig] FocalLengthMm x FocalReducer)
  --utc-offset H      local time is UTC+H (default: this computer's time zone)
  --time-format F     HH:MM (default) or HH-MM, see below
  --recursive         look in sub-folders of a capture folder too
  --force             replace an existing _astrobin.csv (default: keep it)

What it will not do:
  - Invent a value. A field the record does not have, or one outside the
    range AstroBin accepts, is left blank and named on stderr. Focal length
    is not in the records yet: without --focal-length or --rig it is blank.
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
        meridian(num(rec, "cm_sys3_deg")),
    ]


def csv_text(rows):
    """Header and rows, comma separated with no spaces, as AstroBin's paste box wants."""
    return "".join(",".join(r) + "\n" for r in [COLUMNS] + rows)


def focal_from_rig(path):
    # rig.ini is written by Windows' profile API: duplicate keys and odd
    # lines are possible, so read leniently and take what is there.
    cp = configparser.ConfigParser(strict=False, interpolation=None)
    try:
        with open(path, encoding="utf-8-sig", errors="replace") as f:
            cp.read_string(f.read())
    except (OSError, configparser.Error):
        return None
    if not cp.has_section("Rig") or not cp.has_option("Rig", "FocalLengthMm"):
        return None
    try:
        fl = float(cp.get("Rig", "FocalLengthMm"))
        red = float(cp.get("Rig", "FocalReducer", fallback="1"))
    except ValueError:
        return None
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
        row = row_for(rec, focal, a.utc_offset, a.time_format, warn)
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
