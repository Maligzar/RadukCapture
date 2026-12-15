#!/usr/bin/env python3
"""focus_baseline.py - a night of the owner's own focus, kept as the target autofocus has to match.

    python tools/focus_baseline.py build --runs run.csv --frames frame_summary_per_run.csv \
        --target Jupiter --from 2026-12-12T09:56:00Z --to 2026-12-12T11:31:00Z \
        --name 2026-12-12_jupiter_manual --focus manual > data/focus_baselines/<name>.json
    python tools/focus_baseline.py compare data/focus_baselines/<name>.json \
        --runs run.csv --frames frame_summary_per_run.csv [--target Jupiter]
    python tools/focus_baseline.py --check        every data/focus_baselines/*.json is well formed
    python tools/focus_baseline.py --self-test

run.csv and frame_summary_per_run.csv are the telemetry exports a report bundle
carries (telemetry.db's run table, and its frame table summarised per run).

The metric is the run's mean frame sharpness (core/Sharpness.h, a Bayer
Laplacian variance in percent). It scales with brightness squared and with
gain noise, so two runs only compare at the same target, exposure, gain and
frame size. compare refuses any other pairing and says why; it never scales
one run onto another. A ratio near 1.00 means the run was as sharp as the
owner's focus was on the baseline night; it says nothing about seeing, which
moves the number too.
"""
import csv
import glob
import json
import os
import statistics
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DIR = os.path.join(ROOT, "data", "focus_baselines")
FORMAT = "raduk-focus-baseline 1"
EXPOSURE_TOL = 0.01   # 1 %: the app writes exposure to 3 decimals


def _f(v):
    try:
        return float(v)
    except (TypeError, ValueError):
        return None


def _utc(ms):
    import datetime
    return datetime.datetime.fromtimestamp(int(ms) / 1000, datetime.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")


def _ms(iso):
    import datetime
    return int(datetime.datetime.strptime(iso, "%Y-%m-%dT%H:%M:%SZ")
               .replace(tzinfo=datetime.timezone.utc).timestamp() * 1000)


def load_runs(runs_csv, frames_csv):
    """One dict per recording: settings from run.csv, sharpness from the frame summary."""
    with open(frames_csv, newline="", encoding="utf-8") as f:
        sharp = {r["run_file"]: r for r in csv.DictReader(f)}
    out = []
    with open(runs_csv, newline="", encoding="utf-8") as f:
        for r in csv.DictReader(f):
            s = sharp.get(r["file"])
            if not s or _f(s.get("sharp_mean")) is None:
                continue
            out.append({
                "file": r["file"], "target": r["target"], "start_utc": _utc(r["start_utc_ms"]),
                "frames": int(_f(r["frames"]) or 0), "exposure_ms": _f(r["exposure_ms"]),
                "gain": int(_f(r["gain"]) or 0), "width": int(_f(r["width"]) or 0),
                "height": int(_f(r["height"]) or 0), "focuser_pos": int(_f(r["focuser_pos"]) or 0),
                "focuser_temp_c": _f(r["focuser_temp_c"]), "alt_deg": round(_f(r["alt_deg"]) or 0, 1),
                "sharp_mean": round(_f(s["sharp_mean"]), 2), "sharp_max": round(_f(s["sharp_max"]), 2)})
    out.sort(key=lambda x: x["start_utc"])
    return out


def settings_of(run):
    return {k: run[k] for k in ("target", "exposure_ms", "gain", "width", "height")}


def mismatch(settings, run):
    """Why run cannot be compared with a baseline taken at settings, or "" when it can."""
    why = []
    if run["target"] != settings["target"]:
        why.append("target %s, baseline %s" % (run["target"], settings["target"]))
    e0, e1 = settings["exposure_ms"], run["exposure_ms"]
    if e1 is None or abs(e1 - e0) > EXPOSURE_TOL * e0:
        why.append("exposure %s ms, baseline %s ms" % (e1, e0))
    if run["gain"] != settings["gain"]:
        why.append("gain %d, baseline %d" % (run["gain"], settings["gain"]))
    if (run["width"], run["height"]) != (settings["width"], settings["height"]):
        why.append("frame %dx%d, baseline %dx%d" % (run["width"], run["height"],
                                                   settings["width"], settings["height"]))
    return "; ".join(why)


def build(runs, target, t_from, t_to, name, focus, min_frames=40000):
    """The baseline from the full-length runs of one target in a window, all at one setting."""
    picked = [r for r in runs if r["target"] == target and t_from <= r["start_utc"] < t_to
              and r["frames"] >= min_frames]
    if not picked:
        raise ValueError("no full-length %s runs between %s and %s" % (target, t_from, t_to))
    settings = settings_of(picked[0])
    bad = [(r["file"], mismatch(settings, r)) for r in picked if mismatch(settings, r)]
    if bad:
        raise ValueError("the window mixes settings, so its runs do not compare: %s" % bad)
    focusers = sorted({r["focuser_pos"] for r in picked})
    means = [r["sharp_mean"] for r in picked]
    ref = statistics.median(means)
    best = max(picked, key=lambda r: r["sharp_mean"])
    return {
        "format": FORMAT, "name": name, "focus": focus, "settings": settings,
        "focuser_pos": focusers if len(focusers) > 1 else focusers[0],
        "window_utc": [t_from, t_to], "min_frames": min_frames,
        "metric": "sharp_mean: the run's mean frame sharpness (core/Sharpness.h)",
        "reference": {"sharp_mean_median": round(ref, 2), "sharp_mean_min": min(means),
                      "sharp_mean_max": max(means), "runs": len(picked),
                      "best_run": best["file"], "best_run_sharp_mean": best["sharp_mean"]},
        "runs": picked,
    }


def compare(baseline, runs, target=None):
    """(rows, refused): each comparable run's ratio to the baseline, and the runs refused with why."""
    s, ref = baseline["settings"], baseline["reference"]["sharp_mean_median"]
    rows, refused = [], []
    for r in runs:
        if target and r["target"] != target:
            continue
        why = mismatch(s, r)
        if why:
            refused.append((r, why))
        else:
            rows.append((r, round(r["sharp_mean"] / ref, 3)))
    return rows, refused


def validate(obj):
    """Problems with a baseline file, or [] when it is well formed."""
    p = []
    if obj.get("format") != FORMAT:
        p.append("format is %r, not %r" % (obj.get("format"), FORMAT))
    for k in ("name", "focus", "settings", "reference", "runs"):
        if k not in obj:
            p.append("no %s" % k)
    if p:
        return p
    if obj["focus"] not in ("manual", "autofocus"):
        p.append("focus is %r: say manual or autofocus" % obj["focus"])
    for k in ("target", "exposure_ms", "gain", "width", "height"):
        if k not in obj["settings"]:
            p.append("settings has no %s" % k)
    if not obj["runs"]:
        p.append("no runs")
    for r in obj["runs"]:
        why = mismatch(obj["settings"], r) if not p else ""
        if why:
            p.append("%s does not match the settings: %s" % (r.get("file"), why))
    if not p:
        med = round(statistics.median(r["sharp_mean"] for r in obj["runs"]), 2)
        if abs(med - obj["reference"]["sharp_mean_median"]) > 0.01:
            p.append("reference median %s, but the runs give %s" % (obj["reference"]["sharp_mean_median"], med))
    return p


def check():
    files = sorted(glob.glob(os.path.join(DIR, "*.json")))
    bad = 0
    for path in files:
        with open(path, encoding="utf-8") as f:
            probs = validate(json.load(f))
        for x in probs:
            print("%s: %s" % (os.path.relpath(path, ROOT), x))
        bad += bool(probs)
    print("focus_baseline: %d file(s), %d with problems" % (len(files), bad))
    return 1 if bad else 0


def _arg(argv, name, default=None):
    return argv[argv.index(name) + 1] if name in argv else default


def self_test():
    fails = []
    ok = lambda c, w: (print(("  ok    " if c else "  FAIL  ") + w), c or fails.append(w))
    d = tempfile.mkdtemp()
    rc, fc = os.path.join(d, "run.csv"), os.path.join(d, "frames.csv")
    rows = [  # file, start (s), frames, exposure, gain, width, focuser, mean, target
        ("a.ser", 0, 41000, 3.305, 264, 640, 152689, 77.0, "Jupiter"),
        ("b.ser", 200, 41000, 3.305, 264, 640, 152689, 78.0, "Jupiter"),
        ("c.ser", 400, 41000, 3.305, 264, 640, 152689, 79.0, "Jupiter"),
        ("short.ser", 600, 6000, 3.305, 264, 640, 152689, 96.0, "Jupiter"),
        ("lowgain.ser", 800, 41000, 3.305, 237, 640, 152679, 42.0, "Jupiter"),
        ("big.ser", 1000, 41000, 3.305, 264, 1280, 152689, 73.0, "Jupiter"),
        ("sat.ser", 1200, 41000, 9.926, 279, 640, 153984, 22.0, "Saturn"),
        ("late.ser", 5000, 41000, 3.3, 264, 640, 152689, 70.0, "Jupiter")]
    with open(rc, "w", newline="") as f:
        w = csv.writer(f)
        w.writerow(["file", "target", "start_utc_ms", "frames", "exposure_ms", "gain", "width", "height",
                    "focuser_pos", "focuser_temp_c", "alt_deg"])
        for r in rows:
            w.writerow([r[0], r[8], 1797069418000 + r[1] * 1000, r[2], r[3], r[4], r[5], r[5] * 3 // 4,
                        r[6], 9.0, 60.0])
        w.writerow(["nosharp.ser", "Jupiter", 1797069418000, 41000, 3.305, 264, 640, 480, 152689, 9, 60])
    with open(fc, "w", newline="") as f:
        w = csv.writer(f)
        w.writerow(["run_file", "frames", "sharp_mean", "sharp_max"])
        for r in rows:
            w.writerow([r[0], r[2], r[7], r[7] + 8])
    runs = load_runs(rc, fc)
    ok(len(runs) == len(rows), "a run with no frame summary is left out")
    b = build(runs, "Jupiter", "2026-12-12T09:56:00Z", "2026-12-12T10:04:00Z", "t", "manual")
    ok(b["reference"]["runs"] == 3 and b["reference"]["sharp_mean_median"] == 78.0,
       "the baseline takes the three full-length runs; the short one is left out")
    ok(b["reference"]["best_run"] == "c.ser", "the best run is the sharpest by mean")
    ok(validate(b) == [], "a built baseline validates")
    try:
        build(runs, "Jupiter", "2026-12-12T09:56:00Z", "2026-12-12T10:20:00Z", "t", "manual")
        ok(False, "a window that mixes gains is refused")
    except ValueError:
        ok(True, "a window that mixes gains is refused")
    rows_c, refused = compare(b, runs)
    why = {r["file"]: w for r, w in refused}
    ok("gain 237" in why.get("lowgain.ser", ""), "a run at another gain is refused, with the gain named")
    ok("frame 1280x960" in why.get("big.ser", ""), "a run at another frame size is refused")
    ok("target Saturn" in why.get("sat.ser", ""), "another target is refused")
    ratio = dict((r["file"], x) for r, x in rows_c)
    ok(ratio.get("late.ser") == round(70 / 78, 3), "3.3 ms is within 1 % of 3.305 ms and compares")
    ok(ratio.get("b.ser") == 1.0, "the median run compares at 1.00")
    bad = dict(b, focus="maybe")
    ok(any("focus" in x for x in validate(bad)), "an unknown focus kind fails the check")
    bad = json.loads(json.dumps(b))
    bad["runs"][0]["gain"] = 237
    ok(any("does not match" in x for x in validate(bad)), "a run at other settings inside a baseline fails")
    bad = json.loads(json.dumps(b))
    bad["reference"]["sharp_mean_median"] = 82.5
    ok(any("reference median" in x for x in validate(bad)), "a reference that the runs do not give fails")
    print("SELF-TEST " + ("PASSED" if not fails else "FAILED"))
    return 1 if fails else 0


def main(argv):
    if "--self-test" in argv:
        return self_test()
    if "--check" in argv:
        return check()
    if argv and argv[0] == "build":
        runs = load_runs(_arg(argv, "--runs"), _arg(argv, "--frames"))
        b = build(runs, _arg(argv, "--target"), _arg(argv, "--from"), _arg(argv, "--to"),
                  _arg(argv, "--name"), _arg(argv, "--focus", "manual"),
                  int(_arg(argv, "--min-frames", "40000")))
        json.dump(b, sys.stdout, indent=1)
        print()
        return 0
    if argv and argv[0] == "compare" and len(argv) > 1:
        with open(argv[1], encoding="utf-8") as f:
            b = json.load(f)
        rows, refused = compare(b, load_runs(_arg(argv, "--runs"), _arg(argv, "--frames")),
                                _arg(argv, "--target", b["settings"]["target"]))
        print("baseline %s (%s focus): sharp_mean %.2f at %s ms, gain %d" % (
            b["name"], b["focus"], b["reference"]["sharp_mean_median"],
            b["settings"]["exposure_ms"], b["settings"]["gain"]))
        short = b.get("min_frames", 0)
        for r, x in rows:
            note = "  (short run: %d frames)" % r["frames"] if r["frames"] < short else ""
            print("  %s  %5.2f  %.3f  %s%s" % (r["start_utc"], r["sharp_mean"], x, r["file"], note))
        for r, why in refused:
            print("  %s  not compared: %s  %s" % (r["start_utc"], why, r["file"]))
        return 0 if rows else 1
    print(__doc__)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
