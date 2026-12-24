"""Read-only inventory and export of telemetry.db for the rig model (phase 205).

Opens the database with mode=ro (never writes), prints what each term of the
rig model has to learn from, and exports the rows the fit needs as gzipped CSV
into an output folder. Hardware sessions only (session.rig = 'sky').

  python rig_model_inventory.py --db <path to telemetry.db> --out <folder>

With no --db it tries the usual places and says which it used.
"""
import argparse, csv, gzip, json, os, sqlite3, sys, datetime

CANDIDATES = [r"S:\RadukTelemetry\telemetry.db", r"D:\RadukCapture\telemetry\telemetry.db",
              r"D:\RadukCapture\data\telemetry\telemetry.db", r"E:\RadukCapture\telemetry\telemetry.db"]

# The columns each export keeps. No site latitude or longitude is in any of them.
EXPORTS = {
    "session": "SELECT id, start_utc_ms, end_utc_ms, version, rig FROM session",
    "track_sample": "SELECT session_id, t_utc_ms, stage, err_x_px, err_y_px, err_arcsec, arcsec_per_px, alt_deg, az_deg FROM track_sample",
    "lock_event": "SELECT session_id, t_utc_ms, kind, reason, target FROM lock_event",
    "focus_sweep": "SELECT id, session_id, t_utc_ms, target, filter, start_pos, best_pos, success, focuser_temp_c, alt_deg, seeing FROM focus_sweep",
    "focus_followup": "SELECT sweep_id, t_utc_ms, settled_pos FROM focus_followup",
    "focus_decision": "SELECT session_id, t_utc_ms, target, kind, pos_before, pos_after, baseline_pos, focuser_temp_c, camera_temp_c, predicted, applied, decision FROM focus_decision",
    "runs_baseline": "SELECT session_id, t_utc_ms, target, focus_pos, sharp_pct, focuser_temp_c, alt_deg, exposure_ms, gain FROM runs_baseline",
    "run": "SELECT file, session_id, target, start_utc_ms, end_utc_ms, frames, exposure_ms, gain, focuser_pos, focuser_temp_c, alt_deg, az_deg FROM run",
    "temperature": "SELECT session_id, t_utc_ms, sensor, celsius FROM temperature",
    "env_sample": "SELECT session_id, t_utc_ms, quantity, value, unit FROM env_sample",
    "seeing": "SELECT session_id, t_utc_ms, target, measured_median, measured_best, samples, forecast_7timer FROM seeing",
    "mount_move": "SELECT session_id, t_utc_ms, kind, cause, start_utc_ms, from_az, from_alt, to_az, to_alt, hc_alt, hc_az FROM mount_move",
    "pointing": "SELECT session_id, t_utc_ms, event, target, row FROM pointing",
    "eaf_move": "SELECT session_id, t_utc_ms, commanded, reached, backlash, duration_ms, from_pos, leg, result FROM eaf_move",
    "align_point": "SELECT * FROM align_point",
}

# The columns each term of the model leans on, and how full they are: a
# column that stays empty here is telemetry to fix, not data to fit.
COVERAGE = [
    ("focus_sweep", "focuser_temp_c"), ("focus_sweep", "alt_deg"), ("focus_sweep", "seeing"),
    ("track_sample", "alt_deg"), ("track_sample", "az_deg"), ("track_sample", "err_arcsec"),
    ("lock_event", "target"), ("lock_event", "reason"),
    ("align_point", "target"), ("align_point", "outcome"), ("align_point", "sep_arcmin"),
    ("run", "target"), ("run", "exposure_ms"), ("run", "focuser_temp_c"), ("run", "alt_deg"),
    ("seeing", "forecast_7timer"), ("seeing", "jet200_kmh"),
    ("frame", "t_utc_ms"),
]
# 205.0b: what was true beside the lock's samples, as env_sample quantities.
LOCK_CONTEXT = ("lock_seeing", "lock_exposure_ms", "lock_gain", "lock_app_driving")
SITE_KEYS = ("site_lat", "site_lon", "lat_deg", "lon_deg", "latitude", "longitude")


def night(ms):
    if ms is None:
        return "?"
    t = datetime.datetime.fromtimestamp(ms / 1000 - 19 * 3600, datetime.timezone.utc)  # Phoenix evening
    return t.strftime("%Y-%m-%d")


def redact_row_json(text):
    try:
        d = json.loads(text)
    except Exception:
        return text
    if isinstance(d, dict):
        for k in list(d):
            if any(s in k.lower() for s in SITE_KEYS):
                d[k] = "redacted"
    return json.dumps(d, sort_keys=True)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--db")
    ap.add_argument("--out", default="rigmodel-export")
    a = ap.parse_args()
    db = a.db or next((p for p in CANDIDATES if os.path.exists(p)), None)
    if not db or not os.path.exists(db):
        sys.exit("telemetry.db not found; pass --db (TelemetryDir in rig.ini)")
    print("database:", db, os.path.getsize(db) // 1024, "KB")
    con = sqlite3.connect("file:%s?mode=ro" % db.replace("\\", "/"), uri=True)
    tables = {r[0] for r in con.execute("SELECT name FROM sqlite_master WHERE type='table'")}
    ver = con.execute("SELECT value FROM meta WHERE key='schema_version'").fetchone()
    print("schema version:", ver[0] if ver else "?")
    sky = {r[0] for r in con.execute("SELECT id FROM session WHERE rig='sky' OR rig IS NULL OR rig=''")}
    print("hardware sessions:", len(sky))

    print("\n== rows per table (hardware sessions where the table has session_id)")
    for t in sorted(tables):
        cols = [r[1] for r in con.execute("PRAGMA table_info(%s)" % t)]
        n = con.execute("SELECT COUNT(*) FROM %s" % t).fetchone()[0]
        span = ""
        if "t_utc_ms" in cols:
            lo, hi = con.execute("SELECT MIN(t_utc_ms), MAX(t_utc_ms) FROM %s" % t).fetchone()
            nights = {night(r[0]) for r in con.execute("SELECT t_utc_ms FROM %s" % t) if r[0]}
            span = " nights=%d %s..%s" % (len(nights), night(lo), night(hi))
        print("  %-16s %8d%s" % (t, n, span))

    print("\n== focus: successful sweeps per night, temperature span inside the night")
    for r in con.execute("SELECT t_utc_ms, target, best_pos, success, focuser_temp_c FROM focus_sweep ORDER BY t_utc_ms"):
        print("  ", night(r[0]), r[1], r[2], "ok" if r[3] else "no", r[4])

    print("\n== tracking: locked samples by night, altitude band, side (E az<180, W az>=180)")
    q = ("SELECT session_id, t_utc_ms, alt_deg, az_deg, err_arcsec FROM track_sample WHERE stage='locked'")
    agg = {}
    for sid, t, alt, az, err in con.execute(q):
        if sid not in sky or alt is None or az is None or err is None:
            continue
        k = (night(t), int(alt // 10) * 10, "E" if az < 180 else "W")
        agg.setdefault(k, []).append(err)
    for k in sorted(agg):
        v = sorted(agg[k])
        print("   %s %2d %s n=%6d median=%.2f\" p90=%.2f\"" % (k[0], k[1], k[2], len(v), v[len(v) // 2], v[int(len(v) * 0.9)]))

    print("\n== lock losses by night")
    for r in con.execute("SELECT t_utc_ms, kind FROM lock_event WHERE kind IN ('lost','abandoned') ORDER BY t_utc_ms"):
        pass
    by = {}
    for t, k in con.execute("SELECT t_utc_ms, kind FROM lock_event WHERE kind IN ('lost','abandoned')"):
        by.setdefault((night(t), k), 0)
        by[(night(t), k)] += 1
    for k in sorted(by):
        print("  ", k[0], k[1], by[k])

    print("\n== coverage of the columns the model needs (filled / rows)")
    for t, c in COVERAGE:
        if t not in tables:
            print("  %-14s %-16s (no such table in this schema)" % (t, c))
            continue
        cols = [r[1] for r in con.execute("PRAGMA table_info(%s)" % t)]
        if c not in cols:
            print("  %-14s %-16s (no such column)" % (t, c))
            continue
        n, filled = con.execute("SELECT COUNT(*), COUNT(NULLIF(%s, '')) FROM %s" % (c, t)).fetchone()
        print("  %-14s %-16s %9d / %-9d %s" % (t, c, filled, n, ("%d%%" % (100 * filled // n)) if n else "-"))
    if "env_sample" in tables:
        print("  lock context (env_sample, 205.0b), rows and nights:")
        for q in LOCK_CONTEXT:
            ts = [r[0] for r in con.execute("SELECT t_utc_ms FROM env_sample WHERE quantity = ?", (q,))]
            print("    %-18s %8d  nights=%d" % (q, len(ts), len({night(t) for t in ts if t})))
    # Whole degrees only is a sensor limit, not a gap; say it so nobody fits a slope to it unawares.
    if "temperature" in tables:
        r = con.execute("SELECT COUNT(*), SUM(celsius = ROUND(celsius)) FROM temperature WHERE sensor = 'focuser'").fetchone()
        if r[0]:
            print("  focuser temperature: %d of %d readings are whole degrees" % (r[1] or 0, r[0]))

    os.makedirs(a.out, exist_ok=True)
    print("\n== export to", os.path.abspath(a.out))
    for t, sql in EXPORTS.items():
        if t not in tables:
            print("  %-16s (no such table)" % t)
            continue
        cur = con.execute(sql)
        cols = [d[0] for d in cur.description]
        path = os.path.join(a.out, t + ".csv.gz")
        n = 0
        with gzip.open(path, "wt", newline="", encoding="utf-8") as f:
            w = csv.writer(f)
            w.writerow(cols)
            for row in cur:
                row = list(row)
                if "session_id" in cols and row[cols.index("session_id")] not in sky and t != "session":
                    continue
                if "row" in cols:
                    i = cols.index("row")
                    row[i] = redact_row_json(row[i]) if row[i] else row[i]
                w.writerow(row)
                n += 1
        print("  %-16s %8d rows" % (t, n))
    print("done; nothing was written to the database")


if __name__ == "__main__":
    main()
