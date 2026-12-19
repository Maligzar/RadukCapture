#!/usr/bin/env python3
"""telemetry_import.py - Phase 196.0: backfill telemetry.db from what is on disk.

    python tools/telemetry_import.py --root D:\\RadukCapture --db S:\\RadukTelemetry\\telemetry.db
        [--captures D:\\RadukCapture\\captures] [--repo C:\\src\\RadukCapture] [--dry-run]

The app writes telemetry.db as it runs from 3.3.155 on (src/core/Telemetry.h).
This fills it from everything older that is still on disk, so the tuning data
outlives the recordings:

  logs\\session_*.log         sessions (HARDWARE only), seeing samples and hourly
                             tallies, the drop ledger of each recording
  <captures>\\**\\*_observation.txt   one run each, the site taken out; raw_deleted
                             is 1 when the .ser/.avi/.fits beside it is gone
  <captures>\\**\\*_quality.txt       per-frame sharpness, for a run imported above
  logs\\focus_history.jsonl   autofocus sweeps and the followups (where you settled)
  data\\pointing_log.csv      every GoTo, arrival, sync and lock (phase 176.0)
  data\\pointing_model.csv    plate-solved pointing errors
  field-results\\**\\results.json, report bundles' report.json
  <repo>\\docs\\sky_sessions.json, sky_confirmations.jsonl, sky_confirmations.d\\*.jsonl
  <captures>\\**\\*.ser       phase 203: the SER record (header, trailer timing, size,
                             sha256) of every SER whose run is imported above, so it
                             outlives the file (tools/ser_record.py; --no-ser-hash
                             skips the hash, which a 20 GB SER takes about a minute for)

THE EMULATOR IS NEVER IMPORTED (the owner, 2026-12-05). Skipped:
  - a session log that says "Started -- EMULATOR", or says neither (the phase 124
    rule: doubt counts as the emulator);
  - an observation record whose camera is the emulator's ("[EMU]"), or that has
    no camera and does not fall inside a HARDWARE session;
  - pointing_model_emu.csv, and results.json / report.json with "emulator": true;
  - a focus-history or pointing row whose time is not inside a HARDWARE session
    (those files never said which they were). --keep-unplaced keeps them.

Idempotent: every row carries source = "import:<file>". A file whose size and
hash are unchanged since the last import is skipped; a changed one (a log or
jsonl that grew) has its old rows deleted and is imported again. Rows the app
wrote itself (source "app") are never touched, and win over an import of the
same run.

    python tools/telemetry_import.py --self-test
    python tools/telemetry_import.py --check      # schema equals src/core/Telemetry.h
Standard library only; nothing goes online (rule 7).
"""

import argparse
import calendar
import glob
import hashlib
import json
import os
import re
import sqlite3
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)
HEADER = os.path.join(REPO, "src", "core", "Telemetry.h")

# Must equal kSchemaSql in src/core/Telemetry.h (--check, in CI).
SCHEMA_SQL = """
CREATE TABLE IF NOT EXISTS meta (key TEXT PRIMARY KEY, value TEXT);
CREATE TABLE IF NOT EXISTS session (id INTEGER PRIMARY KEY, start_utc_ms INTEGER, end_utc_ms INTEGER, version TEXT, rig TEXT, source TEXT);
CREATE TABLE IF NOT EXISTS run (file TEXT PRIMARY KEY, session_id INTEGER, rig TEXT, target TEXT, profile TEXT, filter TEXT, frame_type TEXT, start_utc_ms INTEGER, end_utc_ms INTEGER, duration_s REAL, frames INTEGER, frames_dropped INTEGER, exposure_ms REAL, gain REAL, width INTEGER, height INTEGER, bit_depth INTEGER, focuser_pos INTEGER, focuser_temp_c REAL, alt_deg REAL, az_deg REAL, raw_deleted INTEGER DEFAULT 0, obs TEXT, source TEXT);
CREATE TABLE IF NOT EXISTS frame (run_file TEXT, idx INTEGER, t_utc_ms INTEGER, sharpness REAL, cx REAL, cy REAL, lock_err_x REAL, lock_err_y REAL, brightness REAL, kept INTEGER, PRIMARY KEY (run_file, idx)) WITHOUT ROWID;
CREATE TABLE IF NOT EXISTS drop_ledger (run_file TEXT PRIMARY KEY, session_id INTEGER, camera TEXT, frames_written INTEGER, dropped_sdk INTEGER, dropped_buffer INTEGER, skipped_by_choice INTEGER, gaps INTEGER, implied_missing INTEGER, unexplained INTEGER, median_interval_ms REAL, effective_fps REAL, nominal_fps REAL, exposure_limited INTEGER, source TEXT);
CREATE TABLE IF NOT EXISTS seeing (id INTEGER PRIMARY KEY, session_id INTEGER, rig TEXT, t_utc_ms INTEGER, target TEXT, period_s INTEGER, measured_median REAL, measured_best REAL, samples INTEGER, forecast_7timer REAL, jet200_kmh REAL, jet250_kmh REAL, source TEXT);
CREATE TABLE IF NOT EXISTS runs_baseline (id INTEGER PRIMARY KEY, session_id INTEGER, rig TEXT, t_utc_ms INTEGER, target TEXT, focus_pos INTEGER, sharp_pct REAL, focuser_temp_c REAL, alt_deg REAL, target_x REAL, target_y REAL, exposure_ms REAL, gain INTEGER, source TEXT);
CREATE TABLE IF NOT EXISTS focus_sweep (id TEXT PRIMARY KEY, session_id INTEGER, rig TEXT, t_utc_ms INTEGER, target TEXT, filter TEXT, start_pos INTEGER, best_pos INTEGER, success INTEGER, focuser_temp_c REAL, alt_deg REAL, seeing REAL, json TEXT, source TEXT);
CREATE TABLE IF NOT EXISTS focus_followup (sweep_id TEXT, t_utc_ms INTEGER, settled_pos INTEGER, json TEXT, source TEXT, PRIMARY KEY (sweep_id, t_utc_ms));
CREATE TABLE IF NOT EXISTS eaf_move (id INTEGER PRIMARY KEY, session_id INTEGER, t_utc_ms INTEGER, commanded INTEGER, reached INTEGER, backlash INTEGER, duration_ms INTEGER, source TEXT, from_pos INTEGER, leg INTEGER, result TEXT);
CREATE TABLE IF NOT EXISTS mount_cmd (id INTEGER PRIMARY KEY, session_id INTEGER, t_utc_ms INTEGER, command TEXT, args TEXT, response TEXT, latency_ms REAL, timed_out INTEGER, source TEXT);
CREATE TABLE IF NOT EXISTS pointing (id INTEGER PRIMARY KEY, session_id INTEGER, rig TEXT, t_utc_ms INTEGER, event TEXT, target TEXT, row TEXT, source TEXT, UNIQUE (t_utc_ms, event, target));
CREATE TABLE IF NOT EXISTS lock_event (id INTEGER PRIMARY KEY, session_id INTEGER, t_utc_ms INTEGER, kind TEXT, reason TEXT, source TEXT, target TEXT);
CREATE TABLE IF NOT EXISTS track_sample (id INTEGER PRIMARY KEY, session_id INTEGER, t_utc_ms INTEGER, stage TEXT, cx REAL, cy REAL, err_x_px REAL, err_y_px REAL, err_arcsec REAL, arcsec_per_px REAL, alt_deg REAL, az_deg REAL, source TEXT);
CREATE TABLE IF NOT EXISTS temperature (id INTEGER PRIMARY KEY, session_id INTEGER, t_utc_ms INTEGER, sensor TEXT, celsius REAL, source TEXT);
CREATE TABLE IF NOT EXISTS report (stamp TEXT PRIMARY KEY, t_utc_ms INTEGER, version TEXT, words TEXT, json TEXT, source TEXT);
CREATE TABLE IF NOT EXISTS selftest (id INTEGER PRIMARY KEY, session_id INTEGER, t_utc_ms INTEGER, test TEXT, status TEXT, json TEXT, source TEXT);
CREATE TABLE IF NOT EXISTS confirmation (id INTEGER PRIMARY KEY, night TEXT, phase TEXT, mark TEXT, json TEXT, source TEXT, UNIQUE (night, phase, mark, json));
CREATE TABLE IF NOT EXISTS sky_night (night TEXT PRIMARY KEY, version TEXT, json TEXT, source TEXT);
CREATE TABLE IF NOT EXISTS sample (id INTEGER PRIMARY KEY, run_file TEXT, kind TEXT, path TEXT, sha256 TEXT, UNIQUE (run_file, kind, path));
CREATE TABLE IF NOT EXISTS usb_device (id INTEGER PRIMARY KEY, session_id INTEGER, t_utc_ms INTEGER, instance TEXT, role TEXT, name TEXT, vid TEXT, pid TEXT, speed TEXT, super_capable INTEGER, controller INTEGER, controller_name TEXT, hub_path TEXT, port INTEGER, driver TEXT, child_driver TEXT, drives TEXT, com_port TEXT, problem INTEGER, conn_status TEXT, source TEXT);
CREATE TABLE IF NOT EXISTS usb_event (id INTEGER PRIMARY KEY, session_id INTEGER, t_utc_ms INTEGER, kind TEXT, instance TEXT, role TEXT, name TEXT, detail TEXT, source TEXT);
CREATE TABLE IF NOT EXISTS focus_point (id INTEGER PRIMARY KEY, session_id INTEGER, t_utc_ms INTEGER, refine_id TEXT, target TEXT, pos INTEGER, offset_steps INTEGER, direction INTEGER, exposure_ms REAL, gain REAL, peak REAL, score REAL, spread REAL, snr REAL, weight REAL, frames INTEGER, spikes INTEGER, kept INTEGER, why TEXT, source TEXT);
CREATE TABLE IF NOT EXISTS focus_decision (id INTEGER PRIMARY KEY, session_id INTEGER, t_utc_ms INTEGER, refine_id TEXT, target TEXT, kind TEXT, pos_before INTEGER, pos_after INTEGER, baseline_pos INTEGER, zone_steps INTEGER, zone_source TEXT, fit_pos REAL, fit_sigma REAL, focuser_temp_c REAL, camera_temp_c REAL, predicted REAL, applied REAL, variance REAL, score_ratio REAL, peak_ratio REAL, exposure_ms REAL, gain REAL, decision TEXT, why TEXT, source TEXT);
CREATE TABLE IF NOT EXISTS mount_move (id INTEGER PRIMARY KEY, session_id INTEGER, t_utc_ms INTEGER, kind TEXT, cause TEXT, frame TEXT, start_utc_ms INTEGER, from_az REAL, from_alt REAL, to_az REAL, to_alt REAL, home_az REAL, home_alt REAL, home_source TEXT, hc_alt REAL, hc_az REAL, detail TEXT, source TEXT);
CREATE TABLE IF NOT EXISTS env_sample (id INTEGER PRIMARY KEY, session_id INTEGER, t_utc_ms INTEGER, quantity TEXT, value REAL, unit TEXT, source TEXT);
CREATE TABLE IF NOT EXISTS ser_record (run_file TEXT PRIMARY KEY, path TEXT, machine TEXT, size_bytes INTEGER, mtime_utc_ms INTEGER, sha256 TEXT, colour TEXT, width INTEGER, height INTEGER, bit_depth INTEGER, frames_header INTEGER, frames INTEGER, recovered INTEGER, observer TEXT, instrument TEXT, telescope TEXT, header_utc_ms INTEGER, trailer INTEGER, first_utc_ms INTEGER, last_utc_ms INTEGER, median_interval_ms REAL, fps REAL, gaps INTEGER, max_gap_ms REAL, time_source TEXT, scores INTEGER, sharp_p10 REAL, sharp_p50 REAL, sharp_p90 REAL, best_second_utc_ms INTEGER, best_second_sharp REAL, cm_sys1_deg REAL, cm_sys2_deg REAL, cm_sys3_deg REAL, complete INTEGER, read_utc_ms INTEGER, source TEXT);
CREATE TABLE IF NOT EXISTS stack (id INTEGER PRIMARY KEY, run_file TEXT, tool TEXT, frames_used INTEGER, path TEXT, machine TEXT, sha256 TEXT, t_utc_ms INTEGER, source TEXT, UNIQUE (run_file, machine, path));
CREATE TABLE IF NOT EXISTS run_tag (run_file TEXT, tag TEXT, set_by TEXT, t_utc_ms INTEGER, note TEXT, source TEXT, PRIMARY KEY (run_file, tag));
CREATE TABLE IF NOT EXISTS align_point (id INTEGER PRIMARY KEY, session_id INTEGER, t_utc_ms INTEGER, target TEXT, kind TEXT, mode TEXT, outcome TEXT, ra_j2000_h REAL, dec_j2000 REAL, true_alt REAL, true_az REAL, hc_alt REAL, hc_az REAL, frame TEXT, frame_alt REAL, frame_az REAL, off_alt_arcmin REAL, off_az_arcmin REAL, sep_arcmin REAL, check_miss_arcmin REAL, model_points INTEGER, model_terms INTEGER, model_rms_arcmin REAL, detail TEXT, source TEXT);
CREATE TABLE IF NOT EXISTS import_source (path TEXT PRIMARY KEY, size INTEGER, sha256 TEXT, imported_utc_ms INTEGER, rows INTEGER);
CREATE INDEX IF NOT EXISTS ix_run_target ON run (target, start_utc_ms);
CREATE INDEX IF NOT EXISTS ix_seeing_t ON seeing (t_utc_ms);
CREATE INDEX IF NOT EXISTS ix_focus_t ON focus_sweep (target, t_utc_ms);
CREATE INDEX IF NOT EXISTS ix_pointing_t ON pointing (t_utc_ms);
CREATE INDEX IF NOT EXISTS ix_track_t ON track_sample (t_utc_ms);
CREATE INDEX IF NOT EXISTS ix_usb_event_t ON usb_event (t_utc_ms);
CREATE INDEX IF NOT EXISTS ix_focus_point_ref ON focus_point (refine_id);
CREATE INDEX IF NOT EXISTS ix_mount_move_t ON mount_move (t_utc_ms);
CREATE INDEX IF NOT EXISTS ix_env_sample_t ON env_sample (quantity, t_utc_ms);
CREATE INDEX IF NOT EXISTS ix_stack_run ON stack (run_file);
CREATE INDEX IF NOT EXISTS ix_align_point_t ON align_point (t_utc_ms);
"""
SCHEMA_VERSION = 8

# Must equal kMigrations in src/core/Telemetry.h (--check). Only appended to.
MIGRATIONS = {
    2: "ALTER TABLE eaf_move ADD COLUMN from_pos INTEGER; ALTER TABLE eaf_move ADD COLUMN leg INTEGER; ALTER TABLE eaf_move ADD COLUMN result TEXT; ALTER TABLE lock_event ADD COLUMN target TEXT;",
    3: "CREATE TABLE IF NOT EXISTS usb_device (id INTEGER PRIMARY KEY, session_id INTEGER, t_utc_ms INTEGER, instance TEXT, role TEXT, name TEXT, vid TEXT, pid TEXT, speed TEXT, super_capable INTEGER, controller INTEGER, controller_name TEXT, hub_path TEXT, port INTEGER, driver TEXT, child_driver TEXT, drives TEXT, com_port TEXT, problem INTEGER, conn_status TEXT, source TEXT); CREATE TABLE IF NOT EXISTS usb_event (id INTEGER PRIMARY KEY, session_id INTEGER, t_utc_ms INTEGER, kind TEXT, instance TEXT, role TEXT, name TEXT, detail TEXT, source TEXT); CREATE INDEX IF NOT EXISTS ix_usb_event_t ON usb_event (t_utc_ms);",
    4: "CREATE TABLE IF NOT EXISTS focus_point (id INTEGER PRIMARY KEY, session_id INTEGER, t_utc_ms INTEGER, refine_id TEXT, target TEXT, pos INTEGER, offset_steps INTEGER, direction INTEGER, exposure_ms REAL, gain REAL, peak REAL, score REAL, spread REAL, snr REAL, weight REAL, frames INTEGER, spikes INTEGER, kept INTEGER, why TEXT, source TEXT); CREATE TABLE IF NOT EXISTS focus_decision (id INTEGER PRIMARY KEY, session_id INTEGER, t_utc_ms INTEGER, refine_id TEXT, target TEXT, kind TEXT, pos_before INTEGER, pos_after INTEGER, baseline_pos INTEGER, zone_steps INTEGER, zone_source TEXT, fit_pos REAL, fit_sigma REAL, focuser_temp_c REAL, camera_temp_c REAL, predicted REAL, applied REAL, variance REAL, score_ratio REAL, peak_ratio REAL, exposure_ms REAL, gain REAL, decision TEXT, why TEXT, source TEXT); CREATE INDEX IF NOT EXISTS ix_focus_point_ref ON focus_point (refine_id);",
    5: "CREATE TABLE IF NOT EXISTS mount_move (id INTEGER PRIMARY KEY, session_id INTEGER, t_utc_ms INTEGER, kind TEXT, cause TEXT, frame TEXT, start_utc_ms INTEGER, from_az REAL, from_alt REAL, to_az REAL, to_alt REAL, home_az REAL, home_alt REAL, home_source TEXT, hc_alt REAL, hc_az REAL, detail TEXT, source TEXT); CREATE INDEX IF NOT EXISTS ix_mount_move_t ON mount_move (t_utc_ms);",
    6: "CREATE TABLE IF NOT EXISTS env_sample (id INTEGER PRIMARY KEY, session_id INTEGER, t_utc_ms INTEGER, quantity TEXT, value REAL, unit TEXT, source TEXT); CREATE INDEX IF NOT EXISTS ix_env_sample_t ON env_sample (quantity, t_utc_ms);",
    7: "CREATE TABLE IF NOT EXISTS ser_record (run_file TEXT PRIMARY KEY, path TEXT, machine TEXT, size_bytes INTEGER, mtime_utc_ms INTEGER, sha256 TEXT, colour TEXT, width INTEGER, height INTEGER, bit_depth INTEGER, frames_header INTEGER, frames INTEGER, recovered INTEGER, observer TEXT, instrument TEXT, telescope TEXT, header_utc_ms INTEGER, trailer INTEGER, first_utc_ms INTEGER, last_utc_ms INTEGER, median_interval_ms REAL, fps REAL, gaps INTEGER, max_gap_ms REAL, time_source TEXT, scores INTEGER, sharp_p10 REAL, sharp_p50 REAL, sharp_p90 REAL, best_second_utc_ms INTEGER, best_second_sharp REAL, cm_sys1_deg REAL, cm_sys2_deg REAL, cm_sys3_deg REAL, complete INTEGER, read_utc_ms INTEGER, source TEXT); CREATE TABLE IF NOT EXISTS stack (id INTEGER PRIMARY KEY, run_file TEXT, tool TEXT, frames_used INTEGER, path TEXT, machine TEXT, sha256 TEXT, t_utc_ms INTEGER, source TEXT, UNIQUE (run_file, machine, path)); CREATE TABLE IF NOT EXISTS run_tag (run_file TEXT, tag TEXT, set_by TEXT, t_utc_ms INTEGER, note TEXT, source TEXT, PRIMARY KEY (run_file, tag)); CREATE INDEX IF NOT EXISTS ix_stack_run ON stack (run_file);",
    8: "CREATE TABLE IF NOT EXISTS align_point (id INTEGER PRIMARY KEY, session_id INTEGER, t_utc_ms INTEGER, target TEXT, kind TEXT, mode TEXT, outcome TEXT, ra_j2000_h REAL, dec_j2000 REAL, true_alt REAL, true_az REAL, hc_alt REAL, hc_az REAL, frame TEXT, frame_alt REAL, frame_az REAL, off_alt_arcmin REAL, off_az_arcmin REAL, sep_arcmin REAL, check_miss_arcmin REAL, model_points INTEGER, model_terms INTEGER, model_rms_arcmin REAL, detail TEXT, source TEXT); CREATE INDEX IF NOT EXISTS ix_align_point_t ON align_point (t_utc_ms);",
}

TABLES_WITH_SOURCE = ("session", "run", "drop_ledger", "seeing", "runs_baseline", "focus_sweep",
                      "focus_followup", "pointing", "report", "selftest", "confirmation", "sky_night")


def header_schema(path=HEADER):
    text = open(path, encoding="utf-8").read()
    m = re.search(r"// TELEMETRY-SCHEMA-BEGIN.*?R\"SQL\((.*?)\)SQL\";.*?// TELEMETRY-SCHEMA-END", text, re.S)
    return m.group(1) if m else None


def header_migrations(path=HEADER):
    text = open(path, encoding="utf-8").read()
    m = re.search(r"// TELEMETRY-MIGRATIONS-BEGIN(.*?)// TELEMETRY-MIGRATIONS-END", text, re.S)
    if not m:
        return None
    return {int(a): b for a, b in re.findall(r'\{(\d+), "(.*?)"\}', m.group(1))}


def migrate(db):
    """Bring a database to SCHEMA_VERSION, the same rule as MigrationSql in Telemetry.h."""
    row = db.execute("SELECT value FROM meta WHERE key = 'schema_version'").fetchone()
    have = int(row[0]) if row and row[0] else 0
    if have >= SCHEMA_VERSION:
        return
    script = "BEGIN;\n"
    if have > 0:
        for to in sorted(MIGRATIONS):
            if have < to <= SCHEMA_VERSION:
                script += MIGRATIONS[to] + "\n"
    script += "INSERT OR REPLACE INTO meta (key, value) VALUES ('schema_version', '%d');\nCOMMIT;" % SCHEMA_VERSION
    db.executescript(script)


def schema_in_step():
    hs = header_schema()
    return hs is not None and norm(hs) == norm(SCHEMA_SQL) and header_migrations() == MIGRATIONS


def norm(sql):
    return [l.strip() for l in sql.strip().splitlines() if l.strip()]


# ── Time ────────────────────────────────────────────────────────

def local_to_utc_ms(y, mo, d, h, mi, s):
    """A local wall time on this PC (where the logs were written) to UTC ms."""
    return int(time.mktime((y, mo, d, h, mi, s, 0, 0, -1)) * 1000)


def iso_utc_ms(s):
    try:
        return int(calendar.timegm(time.strptime(s.strip(), "%Y-%m-%dT%H:%M:%SZ")) * 1000)
    except (ValueError, AttributeError):
        return None


# ── Sessions from the session logs ──────────────────────────────

LOG_NAME = re.compile(r"session_(\d{4})(\d{2})(\d{2})_(\d{2})(\d{2})(\d{2})\.log$")
STAMP = re.compile(r"^\[(\d{2}):(\d{2}):(\d{2})\] \[([A-Z ]+?)\s*\] (.*)$")
TALLY = re.compile(r"measured median ([\d.]+), best ([\d.]+) over (\d+) samples(?:, target (.+))?$")
STOPPED = re.compile(r"^Recording stopped: (\d+) frames\s+(\d+) drops\s+([\d.]+) MB\s+([\d.]+)s")
FRAMES = re.compile(r"^Frames: (.*?): (\d+) frames(?: at ([\d.]+) fps \(nominal ([\d.]+), median ([\d.]+) ms, "
                    r"(exposure|transfer)-limited\))?.*?dropped: camera/USB (\d+), our buffer (\d+); "
                    r"skipped by choice (\d+)(?:; timestamp gaps (\d+)(?: \(\d+ caught up\))? implying (\d+) missing, "
                    r"(\d+) unexplained)?")


class Session:
    def __init__(self, path, start_ms):
        self.path, self.start_ms, self.end_ms = path, start_ms, start_ms
        self.mode = "unknown"
        self.version = ""
        self.seeing = []        # (t_ms, kind, values...)
        self.drops = []         # (run_file, dict)
        self.recs = []          # dicts: path, base, t_ms, frames, drops, mb, sec


def parse_session_log(path):
    m = LOG_NAME.search(os.path.basename(path))
    if not m:
        return None
    y, mo, d, h, mi, s = (int(x) for x in m.groups())
    day0 = local_to_utc_ms(y, mo, d, 0, 0, 0)
    sess = Session(path, local_to_utc_ms(y, mo, d, h, mi, s))
    prev = sess.start_ms
    wrap = 0
    current_rec = None
    with open(path, encoding="utf-8", errors="replace") as f:
        for raw in f:
            line = raw.rstrip("\r\n")
            lm = STAMP.match(line)
            if not lm:
                continue
            lh, lmin, ls = int(lm.group(1)), int(lm.group(2)), int(lm.group(3))
            t = day0 + wrap + (lh * 3600 + lmin * 60 + ls) * 1000
            if t + 12 * 3600 * 1000 < prev:      # past midnight
                wrap += 86400 * 1000
                t += 86400 * 1000
            prev = t
            sess.end_ms = max(sess.end_ms, t)
            cat, msg = lm.group(4).strip(), lm.group(5)
            if msg.startswith("Started -- "):
                sess.mode = "hardware" if "HARDWARE" in msg else "emulator" if "EMULATOR" in msg else sess.mode
            elif msg.startswith("Seeing: "):
                try:
                    v = float(msg[8:].split()[0])
                    if 0 <= v <= 10:
                        sess.seeing.append((t, 0, v, v, 1, None))
                except (ValueError, IndexError):
                    pass
            elif cat == "SEEING":
                tm = TALLY.search(msg)
                if tm:
                    sess.seeing.append((t, 3600, float(tm.group(1)), float(tm.group(2)), int(tm.group(3)),
                                        tm.group(4)))
            elif msg.startswith("Recording started: "):
                p = msg[19:].split("  ")[0].strip()
                current_rec = os.path.basename(p.replace("\\", "/"))
                sess.recs.append({"path": p, "base": current_rec, "t_ms": t, "frames": None, "drops": None,
                                  "mb": None, "sec": None})
            elif msg.startswith("Recording stopped: ") and sess.recs and sess.recs[-1]["frames"] is None:
                sm = STOPPED.match(msg)
                if sm:
                    r = sess.recs[-1]
                    r["frames"], r["drops"] = int(sm.group(1)), int(sm.group(2))
                    r["mb"], r["sec"] = float(sm.group(3)), float(sm.group(4))
                elif "0 frames, nothing kept" in msg:
                    sess.recs.pop()
            elif msg.startswith("Frames: ") and current_rec:
                fm = FRAMES.match(msg)
                if fm:
                    g = fm.groups()
                    timed = g[2] is not None
                    sess.drops.append((current_rec, {
                        "camera": g[0], "frames_written": int(g[1]),
                        "effective_fps": float(g[2]) if timed else None,
                        "nominal_fps": float(g[3]) if timed else None,
                        "median_interval_ms": float(g[4]) if timed else None,
                        "exposure_limited": (1 if g[5] == "exposure" else 0) if timed else None,
                        "dropped_sdk": int(g[6]), "dropped_buffer": int(g[7]), "skipped_by_choice": int(g[8]),
                        "gaps": int(g[9]) if g[9] else None, "implied_missing": int(g[10]) if g[10] else None,
                        "unexplained": int(g[11]) if g[11] else None}))
    return sess


class Sessions:
    """HARDWARE and EMULATOR windows, to place rows from files that never said."""

    def __init__(self):
        self.windows = []   # (start_ms, end_ms, mode, session_id)

    def add(self, start, end, mode, sid):
        self.windows.append((start, end, mode, sid))

    def place(self, t_ms, slack_ms=60000):
        """('hardware'|'emulator'|None, session id)."""
        best = None
        for s, e, mode, sid in self.windows:
            if s - slack_ms <= t_ms <= e + slack_ms:
                if mode == "emulator":
                    return "emulator", sid          # any doubt goes the emulator's way
                best = ("hardware", sid)
        return best if best else (None, None)


# ── The importer ────────────────────────────────────────────────

def source_name(path, base, relpath=os.path.relpath):
    """Row source for an imported file: relative to the data root when the
    file is under it, else the absolute path. On Windows relpath raises
    ValueError for a file on another drive (S:\\Captures with root D:)."""
    rel = path
    if base:
        try:
            r = relpath(path, base)
            if r.replace("\\", "/").split("/")[0] != "..":
                rel = r
        except ValueError:
            rel = path
    return "import:" + rel.replace("\\", "/")


CALIBRATION_TYPES = ("dark", "flat", "bias")


def folder_key(folder):
    """Windows paths are case-insensitive: s:\\captures, S:\\captures and
    s:\\Captures are one folder."""
    return folder.replace("/", "\\").rstrip("\\").lower()


def is_dark_recording(path):
    """A recording the darks run made: it writes Dark_<settings> files into
    a Darks folder beside the lights (DarkRunController, DarkPrefix)."""
    p = path.replace("/", "\\")
    parent = p.rsplit("\\", 2)[-2].lower() if p.count("\\") >= 1 else ""
    return parent == "darks" or p.rsplit("\\", 1)[-1].lower().startswith("dark_")


class Importer:
    def __init__(self, db_path, dry_run=False, keep_unplaced=False, out=print):
        self.db = sqlite3.connect(":memory:" if dry_run else db_path)
        self.db.executescript("PRAGMA journal_mode=WAL;" if not dry_run else "")
        self.db.executescript(SCHEMA_SQL)
        migrate(self.db)
        self.keep_unplaced = keep_unplaced
        self.out = out
        self.sessions = Sessions()
        self.counts = {}
        self.skipped = {}
        self.accepted_runs = set()
        self.hw_recordings = []   # (session id, log path, recording) from HARDWARE session logs
        self.log_runs = {"with_record": 0, "log_only": 0, "folders": {}, "darks": 0}
        self.base = ""
        # Sessions the app itself recorded (3.3.155 on) are hardware by construction.
        for sid, s, e in self.db.execute("SELECT id, start_utc_ms, end_utc_ms FROM session WHERE source = 'app'"):
            self.sessions.add(s or sid, e or (s or sid) + 12 * 3600 * 1000, "hardware", sid)

    def skip(self, why, path):
        self.skipped.setdefault(why, []).append(path)

    def count(self, table, n=1):
        self.counts[table] = self.counts.get(table, 0) + n

    def source_of(self, path):
        return source_name(path, self.base)

    def begin_file(self, path):
        """True if the file needs importing; clears its earlier rows if it changed."""
        st = os.stat(path)
        h = hashlib.sha256()
        with open(path, "rb") as f:
            for chunk in iter(lambda: f.read(1 << 20), b""):
                h.update(chunk)
        digest = h.hexdigest()
        src = self.source_of(path)
        row = self.db.execute("SELECT size, sha256 FROM import_source WHERE path = ?", (src,)).fetchone()
        if row and row[0] == st.st_size and row[1] == digest:
            self.skip("unchanged since the last import", path)
            return False
        for t in TABLES_WITH_SOURCE:
            self.db.execute("DELETE FROM %s WHERE source = ?" % t, (src,))
        self.db.execute("DELETE FROM frame WHERE run_file IN (SELECT file FROM run WHERE source = ?)", (src,))
        self._pending = (src, st.st_size, digest)
        return True

    def end_file(self, rows):
        src, size, digest = self._pending
        self.db.execute("INSERT OR REPLACE INTO import_source VALUES (?, ?, ?, ?, ?)",
                        (src, size, digest, int(time.time() * 1000), rows))

    # 1 ─ session logs: decide hardware vs emulator first, everything else uses it
    def import_logs(self, logs_dir):
        for path in sorted(glob.glob(os.path.join(logs_dir, "session_*.log"))):
            sess = parse_session_log(path)
            if not sess:
                continue
            mode = "emulator" if sess.mode == "unknown" else sess.mode
            sid = sess.start_ms
            # A session the app already wrote (it opened within 10 s): keep the app's.
            app = self.db.execute("SELECT id FROM session WHERE source = 'app' AND ABS(start_utc_ms - ?) < 10000",
                                  (sess.start_ms,)).fetchone()
            self.sessions.add(sess.start_ms, sess.end_ms, mode, app[0] if app else sid)
            if mode != "hardware":
                self.skip("emulator session (or not marked HARDWARE)", path)
                continue
            for r in sess.recs:
                self.hw_recordings.append((app[0] if app else sid, path, r))
            if app or not self.begin_file(path):
                continue
            src = self.source_of(path)
            rows = 0
            self.db.execute("INSERT OR IGNORE INTO session (id, start_utc_ms, end_utc_ms, version, rig, source) "
                            "VALUES (?, ?, ?, ?, 'sky', ?)", (sid, sess.start_ms, sess.end_ms, sess.version, src))
            rows += 1
            self.count("session")
            for t, period, med, best, n, target in sess.seeing:
                self.db.execute("INSERT INTO seeing (session_id, rig, t_utc_ms, target, period_s, measured_median, "
                                "measured_best, samples, source) VALUES (?, 'sky', ?, ?, ?, ?, ?, ?, ?)",
                                (sid, t, target, period, med, best, n, src))
                rows += 1
                self.count("seeing")
            for run_file, d in sess.drops:
                self.db.execute("INSERT OR IGNORE INTO drop_ledger (run_file, session_id, camera, frames_written, "
                                "dropped_sdk, dropped_buffer, skipped_by_choice, gaps, implied_missing, unexplained, "
                                "median_interval_ms, effective_fps, nominal_fps, exposure_limited, source) "
                                "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)",
                                (run_file, sid, d["camera"], d["frames_written"], d["dropped_sdk"],
                                 d["dropped_buffer"], d["skipped_by_choice"], d["gaps"], d["implied_missing"],
                                 d["unexplained"], d["median_interval_ms"], d["effective_fps"], d["nominal_fps"],
                                 d["exposure_limited"], src))
                rows += 1
                self.count("drop_ledger")
            self.end_file(rows)

    # 2 ─ observation records, then their quality files
    @staticmethod
    def parse_obs(path):
        kv = {}
        with open(path, encoding="utf-8", errors="replace") as f:
            for line in f:
                s = line.strip()
                if not s or s.startswith("#") or "=" not in s:
                    continue
                k, v = s.split("=", 1)
                kv[k.strip()] = v.strip()
        return kv

    def import_captures(self, captures_dirs):
        obs_files = []
        for d in captures_dirs:
            obs_files += glob.glob(os.path.join(d, "**", "*_observation.txt"), recursive=True)
        for path in sorted(set(obs_files)):
            self.import_one_obs(path)

    def import_one_obs(self, path, trusted_sid=None):
        """One _observation.txt. trusted_sid: a HARDWARE session log named this
        recording, so it is the rig's even without a camera name."""
        kv = self.parse_obs(path)
        camera = kv.get("camera", "")
        start = iso_utc_ms(kv.get("start_utc", ""))
        if "[EMU]" in camera.upper() or "EMULATOR" in camera.upper():
            self.skip("emulator capture (camera [EMU])", path)
            return
        if trusted_sid is not None:
            sid = trusted_sid
        else:
            mode, sid = self.sessions.place(start) if start else (None, None)
            if not camera:
                if mode == "emulator":
                    self.skip("capture with no camera name, inside an emulator session", path)
                    return
                if mode is None and not self.keep_unplaced:
                    self.skip("capture with no camera name, in no session log (kept with --keep-unplaced)", path)
                    return
            elif mode == "emulator":
                # A real camera name inside an emulator session cannot happen;
                # trust the camera, but say so.
                self.skip("note: real camera inside an emulator session window (kept)", path)
        base = path[: -len("_observation.txt")]
        run_file = kv.get("file") or os.path.basename(base) + ".ser"
        if not self.begin_file(path):
            self.accepted_runs.add(base)
            return
        src = self.source_of(path)
        raw_present = any(os.path.exists(base + ext) for ext in (".ser", ".avi", ".fits", ".fit", ".tif"))
        obs_text = "\n".join("%s = %s" % (k, v) for k, v in kv.items() if not k.startswith("site_"))

        def num(k, cast=float):
            try:
                return cast(kv[k])
            except (KeyError, ValueError):
                return None
        end = iso_utc_ms(kv.get("end_utc", ""))
        self.db.execute(
            "INSERT OR IGNORE INTO run (file, session_id, rig, target, profile, filter, frame_type, start_utc_ms, "
            "end_utc_ms, duration_s, frames, frames_dropped, exposure_ms, gain, width, height, bit_depth, "
            "focuser_pos, focuser_temp_c, alt_deg, az_deg, raw_deleted, obs, source) "
            "VALUES (?, ?, 'sky', ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)",
            (run_file, sid, kv.get("target"), kv.get("profile"), kv.get("filter"), kv.get("frame_type"),
             start, end, num("duration_s"), num("frames", int), num("frames_dropped", int), num("exposure_ms"),
             num("gain"), num("width", int), num("height", int), num("bit_depth", int), num("focuser_pos", int),
             num("focuser_temp_c"), num("alt_deg"), num("az_deg"), 0 if raw_present else 1, obs_text, src))
        self.count("run")
        self.accepted_runs.add(base)
        rows = 1 + self.import_quality(base + "_quality.txt", run_file)
        self.end_file(rows)

    # 2b ─ every recording a HARDWARE session log names. Its sidecars are
    # looked for where the log says it was written (any drive or folder,
    # and under its WinJUPOS name), so a night whose captures went to
    # another folder is still found. One with no sidecar left becomes a run
    # from the log alone: its time, frames, drops and length.
    def import_log_recordings(self):
        known = {r[0] for r in self.db.execute("SELECT file FROM run")}
        for sid, log_path, rec in self.hw_recordings:
            base = rec["base"]
            stem = os.path.splitext(base)[0]
            folder = os.path.dirname(rec["path"].replace("\\", os.sep).replace("/", os.sep))
            dark = is_dark_recording(rec["path"])
            if dark:
                self.log_runs["darks"] += 1
                # A run an earlier import stored with no type: tag it now.
                self.db.execute("UPDATE run SET frame_type = 'Dark' WHERE file = ? AND frame_type IS NULL", (base,))
            if base in known or any(k.endswith("-" + base) for k in known):
                continue
            fk = folder_key(folder)
            shown, n = self.log_runs["folders"].get(fk, (folder, 0))
            self.log_runs["folders"][fk] = (shown, n + 1)
            obs = os.path.join(folder, stem + "_observation.txt")
            renamed = sorted(glob.glob(os.path.join(glob.escape(folder), "*-" + glob.escape(stem) + "_observation.txt")))
            obs_path = obs if os.path.exists(obs) else (renamed[0] if renamed else None)
            if obs_path:
                self.import_one_obs(obs_path, trusted_sid=sid)
                self.log_runs["with_record"] += 1
                known.add(base)
                continue
            # From the log alone.
            src = "import:log:" + os.path.basename(log_path)
            raw_present = os.path.exists(rec["path"].replace("\\", os.sep))
            dur = rec["sec"]
            self.db.execute(
                "INSERT OR IGNORE INTO run (file, session_id, rig, frame_type, start_utc_ms, end_utc_ms, duration_s, "
                "frames, frames_dropped, raw_deleted, obs, source) VALUES (?, ?, 'sky', ?, ?, ?, ?, ?, ?, ?, ?, ?)",
                (base, sid, "Dark" if dark else None, rec["t_ms"], rec["t_ms"] + int(dur * 1000) if dur is not None else None, dur,
                 rec["frames"], rec["drops"], 0 if raw_present else 1,
                 "from the session log only: %s" % rec["path"], src))
            self.count("run (from log only)")
            n = self.import_quality(os.path.join(folder, stem + "_quality.txt"), base)
            self.log_runs["log_only"] += 1
            known.add(base)

    def import_quality(self, qpath, run_file):
        if not os.path.exists(qpath):
            return 0
        n = 0
        batch = []
        with open(qpath, encoding="utf-8", errors="replace") as f:
            for line in f:
                s = line.strip()
                if not s or s.startswith("#"):
                    continue
                try:
                    v = float(s.split()[0])
                except (ValueError, IndexError):
                    continue
                batch.append((run_file, n, v))
                n += 1
        self.db.executemany("INSERT OR IGNORE INTO frame (run_file, idx, sharpness) VALUES (?, ?, ?)", batch)
        self.count("frame", n)
        return n

    # 3 ─ focus history
    def import_focus(self, path):
        if not os.path.exists(path) or not self.begin_file(path):
            return
        src = self.source_of(path)
        rows = 0
        with open(path, encoding="utf-8", errors="replace") as f:
            for line in f:
                line = line.strip()
                if not line:
                    continue
                try:
                    o = json.loads(line)
                except ValueError:
                    continue
                t = int(o.get("unix", o.get("sweep_unix", 0)) or 0) * 1000
                mode, sid = self.sessions.place(t)
                if mode != "hardware" and not (mode is None and self.keep_unplaced):
                    self.skip("focus line inside an emulator session" if mode == "emulator"
                              else "focus line in no session log (kept with --keep-unplaced)",
                              "%s @ %s" % (os.path.basename(path), o.get("id") or o.get("sweep")))
                    continue
                if o.get("kind") == "sweep":
                    at = o.get("at", {}) or {}
                    self.db.execute(
                        "INSERT OR IGNORE INTO focus_sweep (id, session_id, rig, t_utc_ms, target, filter, start_pos, "
                        "best_pos, success, focuser_temp_c, alt_deg, seeing, json, source) "
                        "VALUES (?, ?, 'sky', ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)",
                        (o.get("id"), sid, t, at.get("target"), at.get("filter"), o.get("start"), o.get("result"),
                         1 if o.get("success") else 0, at.get("focuser_temp_c"), at.get("alt_deg"), at.get("seeing"),
                         line, src))
                    self.count("focus_sweep")
                    rows += 1
                elif o.get("kind") == "followup":
                    self.db.execute("INSERT OR IGNORE INTO focus_followup (sweep_id, t_utc_ms, settled_pos, json, source) "
                                    "VALUES (?, ?, ?, ?, ?)", (o.get("sweep"), t, o.get("settled"), line, src))
                    self.count("focus_followup")
                    rows += 1
        self.end_file(rows)

    # 4 ─ pointing
    def import_pointing_log(self, path):
        if not os.path.exists(path) or not self.begin_file(path):
            return
        src = self.source_of(path)
        rows = 0
        with open(path, encoding="utf-8", errors="replace") as f:
            header = f.readline().strip().split(",")
            for line in f:
                cols = line.rstrip("\r\n").split(",")
                if len(cols) != len(header):
                    continue
                r = dict(zip(header, cols))
                t = iso_utc_ms(r.get("utc", ""))
                if t is None:
                    continue
                mode, sid = self.sessions.place(t)
                if mode != "hardware" and not (mode is None and self.keep_unplaced):
                    self.skip("pointing row inside an emulator session" if mode == "emulator"
                              else "pointing row in no session log (kept with --keep-unplaced)",
                              "%s @ %s" % (os.path.basename(path), r.get("utc")))
                    continue
                for k in ("lat_deg", "lon_deg"):
                    r.pop(k, None)                     # the site stays out
                self.db.execute("INSERT OR IGNORE INTO pointing (session_id, rig, t_utc_ms, event, target, row, source) "
                                "VALUES (?, 'sky', ?, ?, ?, ?, ?)",
                                (sid, t, r.get("kind"), r.get("target"), json.dumps(r, sort_keys=True), src))
                self.count("pointing")
                rows += 1
        self.end_file(rows)

    def import_pointing_model(self, path):
        if not os.path.exists(path) or not self.begin_file(path):
            return
        src = self.source_of(path)
        rows = 0
        with open(path, encoding="utf-8", errors="replace") as f:
            header = f.readline().strip().split(",")
            for line in f:
                cols = line.rstrip("\r\n").split(",")
                if len(cols) < 2:
                    continue
                r = dict(zip(header, cols))
                try:   # ISO 8601 local time
                    tt = time.strptime(r.get("timestamp", "")[:19], "%Y-%m-%dT%H:%M:%S")
                    t = local_to_utc_ms(*tt[:6])
                except ValueError:
                    continue
                mode, sid = self.sessions.place(t)
                if mode == "emulator":
                    self.skip("pointing-model row inside an emulator session", "%s @ %s" % (os.path.basename(path), r.get("timestamp")))
                    continue
                self.db.execute("INSERT OR IGNORE INTO pointing (session_id, rig, t_utc_ms, event, target, row, source) "
                                "VALUES (?, 'sky', ?, 'solve', ?, ?, ?)",
                                (sid, t, r.get("target", ""), json.dumps(r, sort_keys=True), src))
                self.count("pointing")
                rows += 1
        self.end_file(rows)

    # 5 ─ self-test results and REPORT bundles
    def import_json_evidence(self, root):
        for path in sorted(glob.glob(os.path.join(root, "field-results", "**", "results.json"), recursive=True)):
            try:
                o = json.load(open(path, encoding="utf-8"))
            except (ValueError, OSError):
                continue
            if o.get("emulator", True):
                self.skip("emulator self-test / sky run (or not marked)", path)
                continue
            if not self.begin_file(path):
                continue
            src = self.source_of(path)
            steps = o.get("steps") or o.get("tests") or []
            rows = 0
            for s in steps if isinstance(steps, list) else []:
                self.db.execute("INSERT INTO selftest (t_utc_ms, test, status, json, source) VALUES (?, ?, ?, ?, ?)",
                                (None, s.get("name") or s.get("id"), s.get("status"), json.dumps(s), src))
                rows += 1
            if rows == 0:
                self.db.execute("INSERT INTO selftest (test, status, json, source) VALUES ('run', ?, ?, ?)",
                                (o.get("status"), json.dumps(o), src))
                rows = 1
            self.count("selftest", rows)
            self.end_file(rows)
        for path in sorted(glob.glob(os.path.join(root, "**", "report.json"), recursive=True)):
            try:
                o = json.load(open(path, encoding="utf-8"))
            except (ValueError, OSError):
                continue
            if o.get("emulator", True):
                self.skip("emulator REPORT (or not marked)", path)
                continue
            if not self.begin_file(path):
                continue
            stamp = os.path.basename(os.path.dirname(path))
            self.db.execute("INSERT OR REPLACE INTO report (stamp, version, words, json, source) VALUES (?, ?, ?, ?, ?)",
                            (stamp, o.get("version"), o.get("words") or o.get("description"), json.dumps(o),
                             self.source_of(path)))
            self.count("report")
            self.end_file(1)

    # 6 ─ the repo's sky nights and confirmations
    def import_repo(self, repo):
        p = os.path.join(repo, "docs", "sky_sessions.json")
        if os.path.exists(p) and self.begin_file(p):
            rows = 0
            for n in json.load(open(p, encoding="utf-8")):
                self.db.execute("INSERT OR REPLACE INTO sky_night (night, version, json, source) VALUES (?, ?, ?, ?)",
                                (n.get("date"), n.get("version"), json.dumps(n), self.source_of(p)))
                rows += 1
            self.count("sky_night", rows)
            self.end_file(rows)
        files = [os.path.join(repo, "docs", "sky_confirmations.jsonl")]
        files += sorted(glob.glob(os.path.join(repo, "docs", "sky_confirmations.d", "*.jsonl")))
        for p in files:
            if not os.path.exists(p) or not self.begin_file(p):
                continue
            rows = 0
            for line in open(p, encoding="utf-8"):
                line = line.strip()
                if not line or line.startswith("#"):
                    continue
                try:
                    o = json.loads(line)
                except ValueError:
                    continue
                self.db.execute("INSERT OR IGNORE INTO confirmation (night, phase, mark, json, source) VALUES (?, ?, ?, ?, ?)",
                                (o.get("date"), str(o.get("phase")), o.get("result"), line, self.source_of(p)))
                rows += 1
            self.count("confirmation", rows)
            self.end_file(rows)

    def hardware_nights(self):
        """Evenings (local date of the session start, before noon counts as the night before) with HARDWARE
        light runs. Darks, flats and bias frames are calibration, not sky data."""
        nights = {}
        for (start,) in self.db.execute(
                "SELECT start_utc_ms FROM run WHERE start_utc_ms IS NOT NULL "
                "AND lower(COALESCE(frame_type, 'light')) NOT IN (%s)"
                % ", ".join("'%s'" % t for t in CALIBRATION_TYPES)):
            lt = time.localtime((start - 12 * 3600 * 1000) / 1000.0)
            key = time.strftime("%Y-%m-%d", lt)
            nights[key] = nights.get(key, 0) + 1
        return nights

    def run_all(self, root, captures, repo, ser_hash=True):
        self.base = root
        self.import_logs(os.path.join(root, "logs"))
        self.import_captures(captures)
        self.import_log_recordings()
        self.import_focus(os.path.join(root, "logs", "focus_history.jsonl"))
        self.import_pointing_log(os.path.join(root, "data", "pointing_log.csv"))
        self.import_pointing_model(os.path.join(root, "data", "pointing_model.csv"))
        if os.path.exists(os.path.join(root, "data", "pointing_model_emu.csv")):
            self.skip("emulator pointing model", os.path.join(root, "data", "pointing_model_emu.csv"))
        self.import_json_evidence(root)
        if repo:
            self.import_repo(repo)
        self.db.commit()
        # Phase 203: the SER record, for runs now in the database. Last, so the
        # frame scores it summarises are in.
        if HERE not in sys.path:
            sys.path.insert(0, HERE)
        import ser_record
        _rows, counts = ser_record.scan(captures, db=self.db, hash_files=ser_hash, say=self.out)
        self.ser_counts = counts

    def summary(self):
        lines = ["Imported:"]
        for k in sorted(self.counts):
            lines.append("  %-16s %d" % (k, self.counts[k]))
        if not self.counts:
            lines.append("  nothing new")
        if getattr(self, "ser_counts", None):
            lines.append("SER records: " + ", ".join("%s %d" % kv for kv in sorted(self.ser_counts.items())))
        lines.append("Skipped:")
        for why in sorted(self.skipped):
            lines.append("  %-60s %d" % (why, len(self.skipped[why])))
        if self.hw_recordings:
            lines.append("Recordings named in real-rig session logs: %d (already known %d; found by the log's path %d; "
                         "from the log alone %d)" % (
                             len(self.hw_recordings),
                             len(self.hw_recordings) - self.log_runs["with_record"] - self.log_runs["log_only"],
                             self.log_runs["with_record"], self.log_runs["log_only"]))
            for folder, n in sorted(self.log_runs["folders"].values(), key=lambda x: -x[1])[:5]:
                lines.append("  %d of them were written to %s" % (n, folder))
            if self.log_runs["darks"]:
                lines.append("  %d of them are darks: stored with frame type Dark and left out of the nights below"
                             % self.log_runs["darks"])
        nights = self.hardware_nights()
        if nights:
            lines.append("Nights with real-rig runs in the database: " +
                         ", ".join("%s (%d)" % (k, v) for k, v in sorted(nights.items())))
        return "\n".join(lines)


def default_db(root):
    """TelemetryDir from rig.ini beside the exe is not known here; the default is <root>\\telemetry."""
    return os.path.join(root, "telemetry", "telemetry.db")


# ── Self-test ───────────────────────────────────────────────────

def self_test():
    import ntpath
    assert source_name(r"S:\Captures\a_quality.txt", r"D:\RadukCapture",
                       ntpath.relpath) == "import:S:/Captures/a_quality.txt"
    assert source_name(r"D:\RadukCapture\captures\a.txt", r"D:\RadukCapture",
                       ntpath.relpath) == "import:captures/a.txt"
    assert source_name(r"D:\Other\a.txt", r"D:\RadukCapture",
                       ntpath.relpath) == "import:D:/Other/a.txt"
    assert folder_key(r"s:\captures") == folder_key(r"S:\Captures\\") == folder_key("S:/captures")
    assert is_dark_recording(r"D:\RadukCapture\captures\Darks\Dark_10ms_g300_640x480_8bit.ser")
    assert is_dark_recording(r"S:\caps\darks\x.ser") and not is_dark_recording(r"S:\caps\sat.ser")
    fails = []

    def check(ok, what):
        print("  [%s] %s" % ("PASS" if ok else "FAIL", what))
        if not ok:
            fails.append(what)

    print("telemetry_import self-test (phase 196.0)")
    check(schema_in_step(), "schema and migrations equal src/core/Telemetry.h")
    # 2026-12-12: the line says how many gaps caught up; the counts read the same either way.
    for line, want in (("Frames: ZWO ASI678MC: 97972 frames at 215.3 fps (nominal 215.4, median 4.64 ms, "
                        "exposure-limited); dropped: camera/USB 0, our buffer 0; skipped by choice 0; "
                        "timestamp gaps 10 implying 11 missing, 11 unexplained", ("10", "11", "11")),
                       ("Frames: ZWO ASI678MC: 97972 frames at 215.3 fps (nominal 215.4, median 4.64 ms, "
                        "exposure-limited); dropped: camera/USB 0, our buffer 0; skipped by choice 0; "
                        "timestamp gaps 10 (10 caught up) implying 0 missing, 0 unexplained", ("10", "0", "0"))):
        fm = FRAMES.match(line)
        check(fm is not None and fm.groups()[-3:] == want, "drop line read: gaps %s, missing %s, unexplained %s" % want)

    # A 196.0 (version 1) database is brought up to version 2.
    v1 = sqlite3.connect(":memory:")
    v1.executescript("CREATE TABLE meta (key TEXT PRIMARY KEY, value TEXT); "
                     "INSERT INTO meta VALUES ('schema_version', '1'); "
                     "CREATE TABLE eaf_move (id INTEGER PRIMARY KEY, session_id INTEGER, t_utc_ms INTEGER, commanded INTEGER, "
                     "reached INTEGER, backlash INTEGER, duration_ms INTEGER, source TEXT); "
                     "CREATE TABLE lock_event (id INTEGER PRIMARY KEY, session_id INTEGER, t_utc_ms INTEGER, kind TEXT, "
                     "reason TEXT, source TEXT); INSERT INTO eaf_move (commanded) VALUES (100);")
    v1.executescript(SCHEMA_SQL)
    migrate(v1)
    cols = [r[1] for r in v1.execute("PRAGMA table_info(eaf_move)")]
    check("result" in cols and "from_pos" in cols and
          v1.execute("SELECT value FROM meta WHERE key='schema_version'").fetchone()[0] == str(SCHEMA_VERSION) and
          v1.execute("SELECT commanded FROM eaf_move").fetchone()[0] == 100,
          "a version 1 database migrates to version 2 and keeps its rows")
    migrate(v1)
    check(True, "migrating twice is harmless")
    v1.close()

    with tempfile.TemporaryDirectory() as tmp:
        root = os.path.join(tmp, "RadukCapture")
        logs, data, caps = (os.path.join(root, x) for x in ("logs", "data", "captures"))
        for d in (logs, data, os.path.join(caps, "2026-11-21"), os.path.join(root, "field-results", "n1")):
            os.makedirs(d)

        # A hardware night 2026-11-21 21:00 local to 01:00, and an emulator afternoon.
        def w(p, text):
            with open(p, "w", encoding="utf-8") as f:
                f.write(text)
        w(os.path.join(logs, "session_20261121_210000.log"),
          "[21:00:00] [SYSTEM      ] Started -- HARDWARE\n"
          "[21:05:00] [SEEING      ] forecast none given | measured median 6.5, best 8.0 over 120 samples, target Saturn\n"
          "[21:10:00] [CAPTURE     ] Recording started: D:\\RadukCapture\\captures\\2026-11-21\\sat1.ser\n"
          "[21:11:00] [CAPTURE     ] Frames: ZWO ASI678MC: 9000 frames at 150.0 fps (nominal 150.2, median 6.66 ms, "
          "transfer-limited); dropped: camera/USB 3, our buffer 0; skipped by choice 0; timestamp gaps 2 implying 4 "
          "missing, 1 unexplained\n"
          "[23:59:59] [SYSTEM      ] tick\n"
          "[01:00:00] [SYSTEM      ] Shutdown\n")
        # 11-07: captures went to another folder, the record has no camera
        # name, one was renamed for WinJUPOS, and one has no sidecar at all.
        other = os.path.join(tmp, "Planets")
        os.makedirs(other)
        w(os.path.join(logs, "session_20261107_200000.log"),
          "[20:00:00] [SYSTEM      ] Started -- HARDWARE\n"
          "[20:30:00] [CAPTURE     ] Recording started: %s  640x480  8-bit\n"
          "[20:31:00] [CAPTURE     ] Recording stopped: 9000 frames  2 drops  2700.0 MB  60.0s\n"
          "[20:40:00] [CAPTURE     ] Recording started: %s  640x480  8-bit\n"
          "[20:41:00] [CAPTURE     ] Recording stopped: 6000 frames  0 drops  1800.0 MB  60.0s\n"
          "[20:50:00] [CAPTURE     ] Recording started: %s  640x480  8-bit\n"
          "[20:51:00] [CAPTURE     ] Recording stopped: 3000 frames  1 drops  900.0 MB  30.0s\n"
          "[21:00:00] [CAPTURE     ] Recording started: %s  640x480  8-bit\n"
          "[21:00:01] [CAPTURE     ] Recording stopped: 0 frames, nothing kept\n"
          "[22:00:00] [SYSTEM      ] Shutdown\n" % (
              os.path.join(other, "sat_a.ser"), os.path.join(other, "sat_b.ser"),
              os.path.join(other, "sat_c.ser"), os.path.join(other, "empty.ser")))
        s07 = time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime(local_to_utc_ms(2026, 11, 7, 20, 30, 0) / 1000))
        w(os.path.join(other, "sat_a_observation.txt"), "file = sat_a.ser\ntarget = Saturn\nstart_utc = %s\n" % s07)
        w(os.path.join(other, "sat_a_quality.txt"), "10\n20\n")
        w(os.path.join(other, "2026-11-07-2040_6-sat_b_observation.txt"),
          "file = 2026-11-07-2040_6-sat_b.ser\ntarget = Saturn\n")
        # 11-09: a night of darks only, into a Darks folder, sidecars gone.
        w(os.path.join(logs, "session_20261109_200000.log"),
          "[20:00:00] [SYSTEM      ] Started -- HARDWARE\n"
          "[20:30:00] [CAPTURE     ] Recording started: %s  640x480  8-bit\n"
          "[20:31:00] [CAPTURE     ] Recording stopped: 500 frames  0 drops  150.0 MB  10.0s\n"
          "[22:00:00] [SYSTEM      ] Shutdown\n" % os.path.join(other, "Darks", "Dark_10ms_g300_640x480_8bit.ser"))
        w(os.path.join(logs, "session_20261122_140000.log"),
          "[14:00:00] [SYSTEM      ] Started -- EMULATOR\n"
          "[14:05:00] [SEEING      ] forecast none given | measured median 9.9, best 9.9 over 50 samples, target Jupiter\n"
          "[15:00:00] [SYSTEM      ] Shutdown\n")
        w(os.path.join(logs, "session_20261120_100000.log"), "[10:00:00] [SYSTEM      ] no start line\n")

        hw_start = time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime(local_to_utc_ms(2026, 11, 21, 21, 10, 0) / 1000))
        emu_start = time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime(local_to_utc_ms(2026, 11, 22, 14, 10, 0) / 1000))
        cd = os.path.join(caps, "2026-11-21")
        w(os.path.join(cd, "sat1_observation.txt"),
          "# header\nfile = sat1.ser\ntarget = Saturn\nstart_utc = %s\nframes = 9000\ngain = 300\n"
          "site_lat_deg = 47.1234\nsite_lon_deg = -122.4321\ncamera = ZWO ASI678MC\n" % hw_start)
        w(os.path.join(cd, "sat1_quality.txt"), "# RadukCapture quality scores\n# Frames: 3\n51.5\n60.25\n44\n")
        w(os.path.join(cd, "emu1_observation.txt"),
          "file = emu1.ser\ntarget = Jupiter\nstart_utc = %s\ncamera = ZWO ASI678MC [EMU]\n" % emu_start)
        w(os.path.join(cd, "emu1_quality.txt"), "99\n99\n")
        w(os.path.join(cd, "old_observation.txt"), "file = old.ser\ntarget = Mars\nstart_utc = %s\n" % emu_start)
        w(os.path.join(cd, "hw2_observation.txt"), "file = hw2.ser\ntarget = Saturn\nstart_utc = %s\n" % hw_start)
        w(os.path.join(cd, "hw2.ser"), "raw")

        t_hw = local_to_utc_ms(2026, 11, 21, 22, 0, 0) // 1000
        t_emu = local_to_utc_ms(2026, 11, 22, 14, 30, 0) // 1000
        w(os.path.join(logs, "focus_history.jsonl"),
          json.dumps({"kind": "sweep", "id": "a", "unix": t_hw, "at": {"target": "Saturn", "focuser_temp_c": 4.5},
                      "success": True, "start": 160000, "result": 165984}) + "\n" +
          json.dumps({"kind": "followup", "sweep": "a", "sweep_unix": t_hw, "settled": 168893}) + "\n" +
          json.dumps({"kind": "sweep", "id": "b", "unix": t_emu, "at": {"target": "Jupiter"}, "success": True}) + "\n" +
          "not json\n")
        hdr = "kind,target,utc,lst_h,lat_deg,lon_deg,miss_deg\n"
        u_hw = time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime(t_hw))
        u_emu = time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime(t_emu))
        w(os.path.join(data, "pointing_log.csv"),
          hdr + "goto,Saturn,%s,1.0,47.1,-122.4,2.5\nlocked,Jupiter,%s,1.0,47.1,-122.4,0.1\n" % (u_hw, u_emu))
        w(os.path.join(data, "pointing_model_emu.csv"), "timestamp,az\n")
        w(os.path.join(root, "field-results", "n1", "results.json"), json.dumps({"emulator": True, "steps": []}))

        repo = os.path.join(tmp, "repo")
        os.makedirs(os.path.join(repo, "docs", "sky_confirmations.d"))
        w(os.path.join(repo, "docs", "sky_sessions.json"), json.dumps([{"date": "2026-11-07", "version": ""}]))
        w(os.path.join(repo, "docs", "sky_confirmations.jsonl"),
          "# comment\n" + json.dumps({"phase": "176", "result": "pass", "date": "2026-11-24"}) + "\n")

        dbp = os.path.join(tmp, "tel", "telemetry.db")
        os.makedirs(os.path.dirname(dbp))
        imp = Importer(dbp, out=lambda *a: None)
        imp.run_all(root, [caps], repo)
        q = lambda sql, *a: imp.db.execute(sql, a).fetchall()

        check(q("SELECT COUNT(*) FROM session")[0][0] == 3, "only the HARDWARE sessions imported")
        r07 = dict(q("SELECT file, frames FROM run WHERE file IN ('sat_a.ser', '2026-11-07-2040_6-sat_b.ser', 'sat_c.ser', 'empty.ser')"))
        check("sat_a.ser" in r07, "record found by the log's path, though it has no camera name")
        check("2026-11-07-2040_6-sat_b.ser" in r07, "record found under its WinJUPOS name")
        check(r07.get("sat_c.ser") == 3000, "no sidecar left: the run from the log alone, 3000 frames")
        check("empty.ser" not in r07, "a recording that kept nothing is not a run")
        check(q("SELECT COUNT(*) FROM frame WHERE run_file = 'sat_a.ser'")[0][0] == 2, "its frames from the quality file")
        check("2026-11-07" in imp.hardware_nights(), "night 2026-11-07 found")
        dk = "Dark_10ms_g300_640x480_8bit.ser"
        check(q("SELECT frame_type FROM run WHERE file = ?", dk) == [("Dark",)], "a log-only recording in Darks is a Dark")
        check("2026-11-09" not in imp.hardware_nights(), "a night of darks only is not a sky night")
        summ = imp.summary()
        summ = "\n".join(summ) if isinstance(summ, list) else str(summ)
        check("1 of them are darks" in summ and "2026-11-09" not in summ, "the summary names the darks apart")
        imp.db.execute("UPDATE run SET frame_type = NULL WHERE file = ?", (dk,))
        imp.db.commit()
        sess = q("SELECT end_utc_ms - start_utc_ms FROM session WHERE start_utc_ms = ?", local_to_utc_ms(2026, 11, 21, 21, 0, 0))[0][0]
        check(sess == 4 * 3600 * 1000, "a log past midnight ends the next morning")
        check(q("SELECT measured_median FROM seeing") == [(6.5,)], "hardware seeing tally kept, emulator's 9.9 not")
        d = q("SELECT run_file, frames_written, dropped_sdk, unexplained, exposure_limited FROM drop_ledger")
        check(d == [("sat1.ser", 9000, 3, 1, 0)], "drop ledger parsed from the log")
        runs = dict(q("SELECT file, raw_deleted FROM run WHERE file IN ('sat1.ser', 'hw2.ser', 'emu1.ser', 'old.ser')"))
        check(set(runs) == {"sat1.ser", "hw2.ser"}, "runs: hardware kept; [EMU] and unplaced no-camera skipped")
        check(runs.get("sat1.ser") == 1 and runs.get("hw2.ser") == 0, "raw_deleted says which SER is gone")
        obs = q("SELECT obs FROM run WHERE file = 'sat1.ser'")[0][0]
        check("site_" not in obs and "47.12" not in obs and "target = Saturn" in obs, "site taken out of the run")
        check(q("SELECT idx, sharpness FROM frame WHERE run_file = 'sat1.ser' ORDER BY idx") ==
              [(0, 51.5), (1, 60.25), (2, 44.0)], "per-frame sharpness from _quality.txt")
        check(q("SELECT COUNT(*) FROM frame WHERE run_file = 'emu1.ser'")[0][0] == 0, "no emulator frames")
        check(q("SELECT id, best_pos FROM focus_sweep") == [("a", 165984)], "focus: hardware sweep only")
        check(q("SELECT settled_pos FROM focus_followup") == [(168893,)], "focus followup: where you settled")
        p = q("SELECT event, target, row FROM pointing")
        check(len(p) == 1 and p[0][:2] == ("goto", "Saturn") and "lat_deg" not in p[0][2],
              "pointing: hardware row, site removed")
        check(q("SELECT COUNT(*) FROM selftest")[0][0] == 0, "emulator self-test skipped")
        check(q("SELECT night FROM sky_night") == [("2026-11-07",)], "sky nights from the repo")
        check(q("SELECT phase, mark FROM confirmation") == [("176", "pass")], "confirmations from the repo")
        check("emulator pointing model" in imp.skipped, "pointing_model_emu.csv named as skipped")
        check("2026-11-21" in imp.hardware_nights(), "night 2026-11-21 found among the real-rig nights")
        check(imp.ser_counts.get("not a readable SER") == 1 and not q("SELECT 1 FROM ser_record"),
              "phase 203: the SER step ran; a file that is not a SER is not recorded")

        # Again: nothing changes.
        before = {t: q("SELECT COUNT(*) FROM %s" % t)[0][0] for t in TABLES_WITH_SOURCE + ("frame",)}
        imp2 = Importer(dbp, out=lambda *a: None)
        imp2.run_all(root, [caps], repo)
        after = {t: imp2.db.execute("SELECT COUNT(*) FROM %s" % t).fetchone()[0] for t in before}
        check(before == after and not imp2.counts, "a second run imports nothing and duplicates nothing")
        check(imp2.db.execute("SELECT frame_type FROM run WHERE file = 'Dark_10ms_g300_640x480_8bit.ser'").fetchall()
              == [("Dark",)], "a dark stored untyped by an earlier import is tagged on the next run")

        # A grown focus history: re-imported, no duplicates.
        with open(os.path.join(logs, "focus_history.jsonl"), "a", encoding="utf-8") as f:
            f.write(json.dumps({"kind": "sweep", "id": "c", "unix": t_hw + 60, "at": {}, "success": False}) + "\n")
        imp3 = Importer(dbp, out=lambda *a: None)
        imp3.run_all(root, [caps], repo)
        ids = [r[0] for r in imp3.db.execute("SELECT id FROM focus_sweep ORDER BY id")]
        check(ids == ["a", "c"], "a grown file is re-imported without duplicates")

        # An app-written run wins over the import of the same file.
        imp3.db.execute("DELETE FROM import_source")
        imp3.db.execute("UPDATE run SET source = 'app', frames = 1 WHERE file = 'sat1.ser'")
        imp3.db.commit()
        imp4 = Importer(dbp, out=lambda *a: None)
        imp4.run_all(root, [caps], repo)
        check(imp4.db.execute("SELECT frames, source FROM run WHERE file = 'sat1.ser'").fetchone() == (1, "app"),
              "the app's own row is never replaced by an import")
        for i in (imp, imp2, imp3, imp4):
            i.db.close()

    print("%s (%d failure%s)" % ("FAILED" if fails else "ALL PASSED", len(fails), "" if len(fails) == 1 else "s"))
    return 1 if fails else 0


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--root", help="the data root (D:\\RadukCapture)")
    ap.add_argument("--db", help="telemetry.db (default <root>\\telemetry\\telemetry.db; use rig.ini TelemetryDir)")
    ap.add_argument("--captures", action="append", help="a captures folder (repeatable; default <root>\\captures)")
    ap.add_argument("--repo", help="a RadukCapture checkout, for docs/sky_sessions.json and confirmations")
    ap.add_argument("--dry-run", action="store_true", help="import into memory and print what would be added")
    ap.add_argument("--keep-unplaced", action="store_true",
                    help="keep rows that fall in no session log (default: skipped, as possibly emulator)")
    ap.add_argument("--no-ser-hash", action="store_true",
                    help="read each SER's header and trailer but skip its sha256 (phase 203)")
    ap.add_argument("--self-test", action="store_true")
    ap.add_argument("--check", action="store_true", help="fail if the schema differs from src/core/Telemetry.h")
    a = ap.parse_args(argv)
    if a.self_test:
        return self_test()
    if a.check:
        if not schema_in_step():
            print("telemetry_import.py: SCHEMA_SQL or MIGRATIONS differ from src/core/Telemetry.h")
            return 1
        print("telemetry schema and migrations: in step with src/core/Telemetry.h")
        return 0
    if not a.root:
        ap.error("--root is required")
    db = a.db or default_db(a.root)
    if not a.dry_run:
        os.makedirs(os.path.dirname(os.path.abspath(db)), exist_ok=True)
    imp = Importer(db, dry_run=a.dry_run, keep_unplaced=a.keep_unplaced)
    imp.run_all(a.root, a.captures or [os.path.join(a.root, "captures")], a.repo,
                ser_hash=not (a.no_ser_hash or a.dry_run))
    print(("Dry run, nothing written. " if a.dry_run else "Database: %s\n" % db) + imp.summary())
    return 0


if __name__ == "__main__":
    sys.exit(main())
