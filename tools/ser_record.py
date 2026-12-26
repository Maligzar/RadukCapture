#!/usr/bin/env python3
"""ser_record.py - Phase 203 (A.0, A.1): keep what a SER held after the file is gone.

The owner, 2026-12-05: "keep a database of the telemetry so that I don't have
to keep the files". telemetry.db (phase 196) already keeps each run's settings
and every frame's sharpness. This adds what only the SER itself knew -- its
header, its timestamp trailer, its size and hash -- as one ser_record row per
run, and a list of the SERs that are now safe to delete. Nothing here deletes
anything.

    Fill the records from SERs still on disk (telemetry_import.py runs this too):
      python tools\\ser_record.py --db S:\\RadukTelemetry\\telemetry.db --scan D:\\RadukCapture\\captures

    On a machine that does not hold the database (Elminster's E drive): write
    an import file, then load it on StarMachine. Only StarMachine writes the db.
      python tools\\ser_record.py --scan E:\\captures --export E:\\ser_records.jsonl
      python tools\\ser_record.py --db S:\\RadukTelemetry\\telemetry.db --load E:\\ser_records.jsonl

    Which SERs are safe to delete, and why the others are not:
      python tools\\ser_record.py --db S:\\RadukTelemetry\\telemetry.db --safe-to-delete [--why]

    Mark a run that will never be stacked (or take the mark off):
      python tools\\ser_record.py --db ... --tag 2026-12-12-0412_3-Jupiter.ser no_stack
      python tools\\ser_record.py --db ... --untag 2026-12-12-0412_3-Jupiter.ser no_stack

Phase 203.3 (the owner, 2026-12-13), golden SERs and the archive:
      python tools\\ser_record.py --db ... --scan E:\\ --all       record SERs the database never saw
      python tools\\ser_record.py --db ... --find-golden           flashes, crossings, Red Spot transits
      python tools\\ser_record.py --db ... --golden RUN | --not-golden RUN
      python tools\\ser_record.py --db ... --archive S:\\GoldenArchive   copies golden SERs, hash-checked
      python tools\\ser_record.py --db ... --keep-clips S:\\SerClips      the 200 best frames of each, cropped

A SER is summarised only when its run is already in the database (or with
--all). The run row
is where the emulator rule is applied (phase 196: the emulator never writes
here, and the importer skips its captures), so a SER with no run is skipped,
not guessed at.

"Safe to delete" means all of these hold (docs/Phase203-Plan-SER-Record.md):
  1. its record is complete: header and trailer read, size and sha256 kept;
  2. every frame's score is in the frame table (one per frame);
  3. its best-frames clip is kept (--keep-clips, 203.4: the 200 sharpest
     frames cropped round the planet, restackable);
  4. a stack is linked, or the run is tagged no_stack;
  5. it was checked for golden moments (--find-golden), is not a golden
     candidate waiting for the owner's word, and if golden, its archive copy
     is verified; it carries no other tag (keep, storm, impact... hold it);
  6. the file on disk is still the one that was summarised (size and time).
The list prints paths and sizes. Deleting is yours to do.

Standard library only; nothing goes online (rule 7).
"""

import argparse
import hashlib
import json
import os
import platform
import sqlite3
import struct
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import telemetry_import as ti  # noqa: E402  (the schema and its migrations)

SER_HEADER = 178
COLOUR = {0: "MONO", 8: "RGGB", 9: "GRBG", 10: "GBRG", 11: "BGGR",
          16: "CYYM", 17: "YCMY", 18: "YMCY", 19: "MYYC", 100: "RGB", 101: "BGR"}
# SER times are 100 ns ticks since 0001-01-01; 621355968000000000 of them
# reach 1970-01-01.
TICKS_AT_UNIX_EPOCH = 621355968000000000
GAP_FACTOR = 1.5          # an interval over 1.5x the median is a gap (core/DropLedger.h)
STAMP_YEARS = (2000, 2100)
# Tags that do not hold a SER back. Every other tag does, except golden once
# its archive copy is verified (archived).
# "aircraft" (phase 204.3, set by the app) only records what came near the
# field; a crossing also sets golden_candidate, which is what holds the SER.
RELEASING_TAGS = ("no_stack", "scanned", "not_golden", "archived", "aircraft")
STACK_EXT = (".tif", ".tiff", ".png", ".fit", ".fits", ".jpg", ".jpeg")
SIDECAR_SKIP = ("_quality.txt", "_observation.txt")

COLUMNS = ("run_file", "path", "machine", "size_bytes", "mtime_utc_ms", "sha256", "colour", "width", "height",
           "bit_depth", "frames_header", "frames", "recovered", "observer", "instrument", "telescope",
           "header_utc_ms", "trailer", "first_utc_ms", "last_utc_ms", "median_interval_ms", "fps", "gaps",
           "max_gap_ms", "time_source", "scores", "sharp_p10", "sharp_p50", "sharp_p90", "best_second_utc_ms",
           "best_second_sharp", "cm_sys1_deg", "cm_sys2_deg", "cm_sys3_deg", "complete", "read_utc_ms", "source")


def ticks_to_utc_ms(t):
    """A SER tick count to UTC ms, or None if it is not a plausible date."""
    if not t or t <= TICKS_AT_UNIX_EPOCH:
        return None
    ms = (t - TICKS_AT_UNIX_EPOCH) // 10000
    lo = (STAMP_YEARS[0] - 1970) * 365.2425 * 86400000
    hi = (STAMP_YEARS[1] - 1970) * 365.2425 * 86400000
    return int(ms) if lo <= ms < hi else None


def sha256_of(path, say=None):
    h = hashlib.sha256()
    size = os.path.getsize(path)
    done, last = 0, time.time()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(8 << 20), b""):
            h.update(chunk)
            done += len(chunk)
            if say and time.time() - last > 10:
                say("  hashing %s: %d%%" % (os.path.basename(path), 100 * done // max(1, size)))
                last = time.time()
    return h.hexdigest()


def read_ser(path):
    """The header and the trailer of a SER: what the file says about itself,
    read without its pixels. Returns a dict, with "error" when it is not a
    SER we can read. An unclosed recording (FrameCount 0, no trailer) is
    counted from its size, as core/SerReader.h does."""
    out = {"path": path}
    size = os.path.getsize(path)
    out["size_bytes"] = size
    with open(path, "rb") as f:
        hdr = f.read(SER_HEADER)
        if len(hdr) < SER_HEADER or hdr[:14] != b"LUCAM-RECORDER":
            out["error"] = "not a SER file"
            return out
        _lu, colour, _le, w, h, depth, count = struct.unpack_from("<7i", hdr, 14)

        def text(off):
            return hdr[off:off + 40].split(b"\0", 1)[0].decode("latin-1").rstrip()
        out.update(colour=COLOUR.get(colour, str(colour)), width=w, height=h, bit_depth=depth,
                   frames_header=count, observer=text(42), instrument=text(82), telescope=text(122))
        out["header_utc_ms"] = ticks_to_utc_ms(struct.unpack_from("<q", hdr, 170)[0])
        if w <= 0 or h <= 0 or not 1 <= depth <= 16:
            out["error"] = "implausible header (%dx%d, %d bit)" % (w, h, depth)
            return out
        planes = 3 if colour in (100, 101) else 1
        frame_bytes = w * h * planes * (2 if depth > 8 else 1)
        whole = (size - SER_HEADER) // frame_bytes
        if 0 < count <= whole:
            frames, recovered = count, 0
        else:
            frames, recovered = whole, 1
        out["frames"], out["recovered"] = frames, recovered
        stamps = []
        trailer_at = SER_HEADER + frames * frame_bytes
        if not recovered and frames and size >= trailer_at + 8 * frames:
            f.seek(trailer_at)
            raw = f.read(8 * frames)
            if len(raw) == 8 * frames:
                stamps = list(struct.unpack("<%dq" % frames, raw))
        out["trailer"] = 1 if stamps else 0
        out["_stamps"] = stamps
    return out


def timing(stamps):
    """First and last frame, median interval, fps, gaps and the longest gap,
    from the trailer's ticks. Stamps that are not dates are left out."""
    ms = [ticks_to_utc_ms(t) for t in stamps]
    if not stamps or any(m is None for m in ms):
        return {}
    ticks = list(stamps)
    d = [b - a for a, b in zip(ticks, ticks[1:])]
    res = {"first_utc_ms": ms[0], "last_utc_ms": ms[-1]}
    pos = sorted(x for x in d if x > 0)
    if pos:
        med = pos[len(pos) // 2]
        gaps = [x for x in d if x > GAP_FACTOR * med]
        res.update(median_interval_ms=med / 1e4, fps=1e7 / med, gaps=len(gaps),
                   max_gap_ms=(max(gaps) / 1e4) if gaps else 0.0)
    return res


def percentile(sorted_vals, p):
    if not sorted_vals:
        return None
    k = (len(sorted_vals) - 1) * p
    lo = int(k)
    hi = min(lo + 1, len(sorted_vals) - 1)
    return sorted_vals[lo] + (sorted_vals[hi] - sorted_vals[lo]) * (k - lo)


def best_second(stamps_ms, scores):
    """The one-second window with the highest mean score: (start ms, mean).
    Frame i's score belongs to frame i's stamp; needs both, the same length."""
    n = len(scores)
    if n == 0 or len(stamps_ms) != n:
        return None, None
    best, best_at = None, None
    j, total = 0, 0.0
    for i in range(n):
        while j < n and stamps_ms[j] - stamps_ms[i] < 1000:
            total += scores[j]
            j += 1
        mean = total / (j - i)
        if best is None or mean > best:
            best, best_at = mean, stamps_ms[i]
        total -= scores[i]
    return best_at, best


def summarise(ser, scores=None, obs=None, machine=None, sha=None, mtime_ms=None, source="import:ser"):
    """One ser_record row (a dict of COLUMNS) from read_ser's output, the
    run's per-frame scores (frame table order) and its observation text."""
    row = dict.fromkeys(COLUMNS)
    for k in COLUMNS:
        if k in ser:
            row[k] = ser[k]
    row["run_file"] = os.path.basename(ser["path"])
    row["machine"] = machine
    row["sha256"] = sha
    row["mtime_utc_ms"] = mtime_ms
    t = timing(ser.get("_stamps") or [])
    row.update(t)
    row["time_source"] = "trailer" if t else ("header" if ser.get("header_utc_ms") else None)
    scores = list(scores or [])
    row["scores"] = len(scores)
    s = sorted(scores)
    row["sharp_p10"], row["sharp_p50"], row["sharp_p90"] = (percentile(s, p) for p in (0.1, 0.5, 0.9))
    if t and scores and len(scores) == ser.get("frames"):
        stamps_ms = [ticks_to_utc_ms(x) for x in ser["_stamps"]]
        row["best_second_utc_ms"], row["best_second_sharp"] = best_second(stamps_ms, scores)
    for k in ("cm_sys1_deg", "cm_sys2_deg", "cm_sys3_deg"):
        try:
            row[k] = float((obs or {})[k])
        except (KeyError, ValueError, TypeError):
            pass
    row["complete"] = 1 if (not ser.get("error") and not ser.get("recovered") and ser.get("trailer")) else 0
    row["read_utc_ms"] = int(time.time() * 1000)
    row["source"] = source
    return row


def obs_dict(text):
    kv = {}
    for line in (text or "").splitlines():
        if "=" in line and not line.lstrip().startswith("#"):
            k, v = line.split("=", 1)
            kv[k.strip()] = v.strip()
    return kv


def open_db(path):
    db = sqlite3.connect(path)
    db.executescript(ti.SCHEMA_SQL)
    ti.migrate(db)
    return db


def upsert(db, row):
    """Insert or refresh a record. A record the app wrote is kept, and only
    the hash and the file's time are added to it if it has none."""
    have = db.execute("SELECT source, sha256, path FROM ser_record WHERE run_file = ?", (row["run_file"],)).fetchone()
    if have and have[0] == "app":
        # 203.7: the owner moves SERs into folders after a night. The app's
        # record keeps its data, but follows the file when the old path is
        # gone, or nothing else (clips, the golden check, the delete list)
        # can find it.
        moved = row.get("path") and have[2] != row["path"] and not os.path.exists(have[2] or "")
        if moved:
            db.execute("UPDATE ser_record SET path = ?, sha256 = COALESCE(sha256, ?), size_bytes = ?, mtime_utc_ms = ? "
                       "WHERE run_file = ?", (row["path"], row.get("sha256"), row["size_bytes"], row["mtime_utc_ms"],
                                              row["run_file"]))
            return "moved: path updated"
        if not have[1] and row.get("sha256"):
            db.execute("UPDATE ser_record SET sha256 = ?, size_bytes = COALESCE(size_bytes, ?), "
                       "mtime_utc_ms = COALESCE(mtime_utc_ms, ?) WHERE run_file = ?",
                       (row["sha256"], row["size_bytes"], row["mtime_utc_ms"], row["run_file"]))
            return "hash added"
        return "kept the app's"
    db.execute("INSERT OR REPLACE INTO ser_record (%s) VALUES (%s)" % (", ".join(COLUMNS), ", ".join("?" * len(COLUMNS))),
               tuple(row[k] for k in COLUMNS))
    return "written"


def find_sers(dirs):
    for d in dirs:
        for dirpath, _dirs, files in os.walk(d):
            for n in sorted(files):
                if n.lower().endswith(".ser"):
                    yield os.path.join(dirpath, n)


def scan(dirs, db=None, hash_files=True, say=print, machine=None, all_sers=False):
    """Summarise every SER under dirs. With db: only SERs whose run is in it,
    written there (all_sers: every SER, run or not; 203.3, the owner's E
    drive holds recordings the database never saw). Without: every readable
    SER, returned for an import file (the run is matched when the file is
    loaded). Stacks found beside each recorded SER are linked. Returns
    (rows, counts)."""
    machine = machine or platform.node()
    rows, counts = [], {}

    def count(k):
        counts[k] = counts.get(k, 0) + 1
    known = None
    if db is not None:
        known = {r[0]: r[1] for r in db.execute("SELECT file, obs FROM run")}
    for path in find_sers(dirs):
        name = os.path.basename(path)
        if known is not None and name not in known and not all_sers:
            count("skipped: no run in the database (emulator, or not imported yet)")
            continue
        st = os.stat(path)
        mtime_ms = int(st.st_mtime * 1000)
        if db is not None:
            prev = db.execute("SELECT size_bytes, mtime_utc_ms, sha256, complete, path FROM ser_record "
                              "WHERE run_file = ?", (name,)).fetchone()
            if prev and prev[0] == st.st_size and prev[1] == mtime_ms and (prev[2] or not hash_files) \
                    and os.path.normcase(prev[4] or "") == os.path.normcase(path):
                count("unchanged since the last read")
                link_stacks(db, name, path, machine, count)
                continue
        try:
            ser = read_ser(path)
        except OSError as e:
            count("could not read")
            say("  could not read %s: %s" % (path, e))
            continue
        if ser.get("error"):
            count("not a readable SER")
            say("  %s: %s" % (path, ser["error"]))
            continue
        scores = []
        if db is not None:
            scores = [r[0] for r in db.execute("SELECT sharpness FROM frame WHERE run_file = ? ORDER BY idx", (name,))]
        obs = obs_dict(known.get(name)) if known else {}
        if not obs:
            obs_path = os.path.splitext(path)[0] + "_observation.txt"
            if os.path.exists(obs_path):
                with open(obs_path, encoding="utf-8", errors="replace") as f:
                    obs = obs_dict(f.read())
        if hash_files and st.st_size > 1 << 30:
            say("  hashing %s (%.1f GB)" % (name, st.st_size / 1e9))
        sha = sha256_of(path, say) if hash_files else None
        row = summarise(ser, scores, obs, machine=machine, sha=sha, mtime_ms=mtime_ms,
                        source="import:ser" if db is not None else "import:ser:" + machine)
        rows.append(row)
        if db is not None:
            count(upsert(db, row))
            if name not in known:
                count("recorded with no run in the database")
            link_stacks(db, name, path, machine, count)
        else:
            count("read")
    if db is not None:
        db.commit()
    return rows, counts


def export(rows, path):
    with open(path, "w", encoding="utf-8") as f:
        for r in rows:
            f.write(json.dumps({k: r[k] for k in COLUMNS}) + "\n")


def load(db, path, say=print):
    """Load an import file written on another machine. A record whose run is
    not in the database is held back and counted, not added."""
    counts = {}
    known = {r[0]: r[1] for r in db.execute("SELECT file, obs FROM run")}
    with open(path, encoding="utf-8") as f:
        for line in f:
            line = line.strip()
            if not line:
                continue
            try:
                o = json.loads(line)
            except ValueError:
                counts["unreadable line"] = counts.get("unreadable line", 0) + 1
                continue
            if not isinstance(o, dict) or o.get("run_file") not in known:
                counts["no run in the database"] = counts.get("no run in the database", 0) + 1
                continue
            row = {k: o.get(k) for k in COLUMNS}
            # The scores live here, not on the other machine: fill them now.
            scores = [r[0] for r in db.execute("SELECT sharpness FROM frame WHERE run_file = ? ORDER BY idx",
                                               (row["run_file"],))]
            row["scores"] = len(scores)
            if scores:
                s = sorted(scores)
                row["sharp_p10"], row["sharp_p50"], row["sharp_p90"] = (percentile(s, p) for p in (0.1, 0.5, 0.9))
            obs = obs_dict(known[row["run_file"]])
            for k in ("cm_sys1_deg", "cm_sys2_deg", "cm_sys3_deg"):
                if row.get(k) is None and k in obs:
                    try:
                        row[k] = float(obs[k])
                    except ValueError:
                        pass
            row["source"] = "import:file:" + os.path.basename(path)
            k = upsert(db, row)
            counts[k] = counts.get(k, 0) + 1
    db.commit()
    return counts


# ── Stacks, golden moments and the archive (203.3) ──────────────

def find_stacks(ser_path):
    """Images made from a SER: in its folder or up to two folders below,
    named after it (AutoStakkert's AS_Pnn folders, the app's <name>_AS
    folder, QUICK STACK's <name>_stack.png, the tier mover's
    <name>_best.._stack.fits). Returns (path, tool) pairs."""
    folder = os.path.dirname(ser_path)
    stem = os.path.splitext(os.path.basename(ser_path))[0].lower()
    out = []
    base_depth = folder.rstrip("\\/").count(os.sep)
    for dirpath, dirs, files in os.walk(folder):
        if dirpath.rstrip("\\/").count(os.sep) - base_depth >= 2:
            dirs[:] = []
        rel = os.path.relpath(dirpath, folder).lower()
        in_stack_dir = rel.startswith(stem + "_as") or os.path.basename(rel).startswith("as_p")
        for n in files:
            low = n.lower()
            if not low.endswith(STACK_EXT) or low.endswith(SIDECAR_SKIP):
                continue
            if not (low.startswith(stem) or (rel.startswith(stem + "_as"))):
                continue
            if rel == "." and not low.startswith(stem + "_"):
                continue
            if in_stack_dir:
                tool = "AutoStakkert"
            elif "_stack." in low:
                tool = "RadukCapture"
            else:
                tool = "unknown"
            out.append((os.path.join(dirpath, n), tool))
    return sorted(out)


def link_stacks(db, run_file, ser_path, machine, count=None):
    n = 0
    for path, tool in find_stacks(ser_path):
        try:
            t_ms = int(os.path.getmtime(path) * 1000)
        except OSError:
            continue
        n += db.execute("INSERT OR IGNORE INTO stack (run_file, tool, path, machine, t_utc_ms, source) "
                        "VALUES (?, ?, ?, ?, ?, 'import:stack')", (run_file, tool, path, machine, t_ms)).rowcount
    if n and count:
        for _ in range(n):
            count("stack linked")
    return n


def tags_of(db, run_file):
    return {r[0]: r[1] for r in db.execute("SELECT tag, note FROM run_tag WHERE run_file = ?", (run_file,))}


def _set_tag(db, run_file, name, note, set_by="tool"):
    db.execute("INSERT OR REPLACE INTO run_tag (run_file, tag, set_by, t_utc_ms, note, source) "
               "VALUES (?, ?, ?, ?, ?, 'tool')", (run_file, name, set_by, int(time.time() * 1000), note))


def red_spot_transit(obs_text):
    """The owner's "moon transits with GRS": the observation record's
    jupiter_disc (phase 144.1) names the Red Spot and a transit."""
    disc = (obs_dict(obs_text or "").get("jupiter_disc") or "").lower()
    return ("red spot" in disc and "transit" in disc), disc


def top_seeing(db, run_file, share=0.1):
    """Whether the run's median sharpness is in its target's top share, the
    nearest the record comes to the owner's "Excellent viewing" (sharpness is
    comparable within a target, not across targets)."""
    r = db.execute("SELECT r.target, s.sharp_p50 FROM ser_record s JOIN run r ON r.file = s.run_file "
                   "WHERE s.run_file = ?", (run_file,)).fetchone()
    if not r or r[1] is None:
        return None
    vals = sorted((x[0] for x in db.execute(
        "SELECT s.sharp_p50 FROM ser_record s JOIN run r ON r.file = s.run_file "
        "WHERE r.target = ? AND s.sharp_p50 IS NOT NULL", (r[0],))), reverse=True)
    rank = vals.index(r[1])
    return rank < max(1, int(round(share * len(vals))))


def find_golden(db, machine=None, say=print, rescan=False):
    """Read the pixels of every SER recorded on this machine that has not
    been checked, and mark golden candidates: flashes and crossings
    (ser_events.py), and a Red Spot with a moon transit in the target's best
    seeing. A candidate holds its SER back until the owner marks it golden
    or not golden. Returns counts."""
    import ser_events
    machine = machine or platform.node()
    counts = {}

    def count(k):
        counts[k] = counts.get(k, 0) + 1
    rows = db.execute("SELECT s.run_file, s.path, s.fps, s.mtime_utc_ms, r.obs FROM ser_record s "
                      "LEFT JOIN run r ON r.file = s.run_file WHERE s.machine = ? COLLATE NOCASE ORDER BY s.run_file",
                      (machine,)).fetchall()
    for run_file, path, fps, mtime, obs in rows:
        if not path or not os.path.exists(path):
            continue
        tags = tags_of(db, run_file)
        if "scanned" in tags and not rescan:
            count("already checked")
            continue
        notes = []
        try:
            ser = read_ser(path)
            stamps = [ticks_to_utc_ms(x) for x in ser.get("_stamps") or []] or None
            say("  checking %s (%d frames)" % (run_file, ser.get("frames") or 0))
            events = ser_events.scan_file(path, stamps_ms=stamps, fps=fps)
        except (OSError, ValueError) as e:
            count("could not read")
            say("  could not read %s: %s" % (path, e))
            continue
        strong = [e for e in events if ser_events.worth_keeping(e)]
        for e in strong:
            notes.append(ser_events.describe(e))
        transit, disc = red_spot_transit(obs)
        if transit:
            best = top_seeing(db, run_file)
            if best or best is None:
                notes.append("%s, %s" % (disc, "seeing among this target's best" if best else "seeing not known"))
        if notes:
            if "golden" not in tags and "not_golden" not in tags:
                _set_tag(db, run_file, "golden_candidate", "; ".join(notes)[:900])
            count("golden candidate")
        weak = len(events) - len(strong)
        _set_tag(db, run_file, "scanned", "%d event%s%s" % (len(events), "" if len(events) == 1 else "s",
                                                           ", %d below the candidate bar" % weak if weak else ""))
        count("checked")
        db.commit()
    return counts


def mark_golden(db, run_file, golden, note=None):
    """The owner's word on a run: golden (kept, and copied to the archive) or
    not golden. Either takes the candidate mark off."""
    if not db.execute("SELECT 1 FROM ser_record WHERE run_file = ? UNION SELECT 1 FROM run WHERE file = ?",
                      (run_file, run_file)).fetchone():
        raise ValueError("no SER or run named %s in the database" % run_file)
    db.execute("DELETE FROM run_tag WHERE run_file = ? AND tag IN ('golden_candidate', 'golden', 'not_golden')",
               (run_file,))
    _set_tag(db, run_file, "golden" if golden else "not_golden", note, set_by="owner")
    db.commit()


def candidates(db):
    return db.execute("SELECT t.run_file, s.path, t.note FROM run_tag t LEFT JOIN ser_record s ON s.run_file = t.run_file "
                      "WHERE t.tag = 'golden_candidate' ORDER BY t.run_file").fetchall()


def files_of(ser_path):
    """The SER and what travels with it: files named after it in its folder,
    and its <name>_AS stacking folder."""
    folder = os.path.dirname(ser_path)
    stem = os.path.splitext(os.path.basename(ser_path))[0].lower()
    out = []
    for n in sorted(os.listdir(folder)):
        p = os.path.join(folder, n)
        low = n.lower()
        if os.path.isfile(p) and (low == stem + ".ser" or low.startswith(stem + "_") or low.startswith(stem + ".")):
            out.append(p)
        elif os.path.isdir(p) and low.startswith(stem + "_as"):
            for dp, _ds, fs in os.walk(p):
                out.extend(os.path.join(dp, f) for f in sorted(fs))
    return out


def archive(db, dest, machine=None, say=print, copy=None):
    """Copy every golden SER on this machine, with its sidecars and stacks,
    to dest/<night>/, and check the copy's sha256 against the record. Only
    a verified copy is marked archived. Copies; never moves or deletes."""
    import shutil
    copy = copy or shutil.copy2
    machine = machine or platform.node()
    counts = {}

    def count(k):
        counts[k] = counts.get(k, 0) + 1
    rows = db.execute("SELECT s.run_file, s.path, s.sha256, s.header_utc_ms FROM ser_record s "
                      "JOIN run_tag t ON t.run_file = s.run_file AND t.tag = 'golden' "
                      "WHERE s.machine = ? COLLATE NOCASE ORDER BY s.run_file", (machine,)).fetchall()
    for run_file, path, sha, hdr_ms in rows:
        if "archived" in tags_of(db, run_file):
            count("already archived")
            continue
        if not path or not os.path.exists(path):
            count("SER not on this machine's disks")
            continue
        if not sha:
            sha = sha256_of(path, say)
            db.execute("UPDATE ser_record SET sha256 = ? WHERE run_file = ?", (sha, run_file))
        night = time.strftime("%Y-%m-%d", time.gmtime((hdr_ms or os.path.getmtime(path) * 1000) / 1000.0))
        root = os.path.dirname(path)
        target_dir = os.path.join(dest, night)
        done = None
        for src in files_of(path):
            to = os.path.join(target_dir, os.path.relpath(src, root))
            os.makedirs(os.path.dirname(to), exist_ok=True)
            say("  copying %s" % src)
            copy(src, to)
            if os.path.normcase(src) == os.path.normcase(path):
                done = to
        if not done:
            count("SER not copied")
            continue
        if sha256_of(done, say) != sha:
            count("copy did not match: not marked")
            say("  the copy of %s does not match its record; it is not marked archived" % run_file)
            continue
        _set_tag(db, run_file, "archived", done)
        count("archived")
        db.commit()
    return counts


# ── The best-frames clip (203.4) ────────────────────────────────
#
# The owner's choice, 2026-12-13: keep a best-frames clip of each SER, so a
# deleted SER can still be restacked small. The CLIP_FRAMES sharpest frames
# (by the frame table's scores), in time order, each cropped to a square
# around the planet in that frame, written as a small SER with their own
# timestamps. Bayer phase is kept (crops start on even pixels).

CLIP_FRAMES = 200
CLIP_MARGIN = 1.6        # crop side = planet's widest extent x this
CLIP_MIN_SIDE = 64


def planet_box(raw, w, h, planes, bps, step=4):
    """Centre and widest extent (pixels) of the bright disc in one frame:
    the pixels (first plane, every step-th) above half way between the
    frame's median and its maximum. 16-bit byte order is the one with the
    smaller median, as ser_events reads it."""
    if bps == 2:
        import ser_events
        a0, a1 = ser_events._decode16(raw, False), ser_events._decode16(raw, True)
        sa = sorted(a0[::max(1, len(a0) // 2048)])
        sb = sorted(a1[::max(1, len(a1) // 2048)])
        px = a0 if sa[len(sa) // 2] <= sb[len(sb) // 2] else a1
    else:
        px = raw
    row = w * planes
    pts = []
    for y in range(0, h, step):
        r = px[y * row: y * row + row: step * planes]
        pts.extend((x * step, y, v) for x, v in enumerate(r))
    if not pts:
        return w // 2, h // 2, 0
    vals = sorted(v for _x, _y, v in pts)
    lo, hi = vals[len(vals) // 2], vals[-1]
    if hi <= lo:
        return w // 2, h // 2, 0
    cut = lo + 0.5 * (hi - lo)
    sx = sy = n = 0
    x0, x1, y0, y1 = w, -1, h, -1
    for x, y, v in pts:
        if v > cut:
            sx += x
            sy += y
            n += 1
            x0, x1, y0, y1 = min(x0, x), max(x1, x), min(y0, y), max(y1, y)
    return sx // n, sy // n, max(x1 - x0, y1 - y0) + step


def write_clip(src, out_path, picks, w, h, planes, bps, stamps, side=None):
    """Write the frames picks (indices) of src, each cropped round its own
    planet, to out_path as a SER (written to .part, then renamed). Reads
    one frame at a time, twice: once to find the planet, once to crop.
    Returns (side, frames written)."""
    frame_bytes = w * h * planes * bps
    with open(src, "rb") as f:
        hdr = bytearray(f.read(SER_HEADER))

        def frame(i):
            f.seek(SER_HEADER + i * frame_bytes)
            return f.read(frame_bytes)
        boxes = [planet_box(frame(i), w, h, planes, bps) for i in picks]
        if side is None:
            ext = sorted(b[2] for b in boxes)[len(boxes) // 2] if boxes else 0
            side = max(CLIP_MIN_SIDE, int(ext * CLIP_MARGIN))
        side = min(side, w, h)
        side -= side % 2
        struct.pack_into("<i", hdr, 26, side)
        struct.pack_into("<i", hdr, 30, side)
        struct.pack_into("<i", hdr, 38, len(picks))
        row = w * planes * bps
        os.makedirs(os.path.dirname(out_path) or ".", exist_ok=True)
        tmp = out_path + ".part"
        with open(tmp, "wb") as o:
            o.write(hdr)
            for i, (cx, cy, _e) in zip(picks, boxes):
                fr = frame(i)
                x0 = min(max(0, cx - side // 2), w - side)
                y0 = min(max(0, cy - side // 2), h - side)
                x0 -= x0 % 2
                y0 -= y0 % 2
                for y in range(y0, y0 + side):
                    o.write(fr[y * row + x0 * planes * bps: y * row + (x0 + side) * planes * bps])
            if stamps:
                o.write(struct.pack("<%dq" % len(picks), *[stamps[i] for i in picks]))
    os.replace(tmp, out_path)
    return side, len(picks)


def keep_clips(db, dest, machine=None, n=CLIP_FRAMES, say=print):
    """A best-frames clip for every SER recorded on this machine that has
    every frame scored and no clip yet. Records each in the sample table
    (kind best_clip, with its sha256). Reads the SERs; changes none."""
    import ser_events
    machine = machine or platform.node()
    counts = {}

    def count(k):
        counts[k] = counts.get(k, 0) + 1
    rows = db.execute("SELECT run_file, path, frames, header_utc_ms FROM ser_record WHERE machine = ? COLLATE NOCASE "
                      "ORDER BY run_file", (machine,)).fetchall()
    for run_file, path, frames, hdr_ms in rows:
        if not path or not os.path.exists(path):
            count("file not at its recorded path: rescan its folder")
            continue
        have = db.execute("SELECT path FROM sample WHERE run_file = ? AND kind = 'best_clip'", (run_file,)).fetchone()
        if have and have[0] and os.path.exists(have[0]):
            count("already has a clip")
            continue
        scores = db.execute("SELECT idx, sharpness FROM frame WHERE run_file = ? ORDER BY idx", (run_file,)).fetchall()
        if not frames or len(scores) != frames:
            count("not every frame scored: no clip")
            continue
        g = ser_events.frame_geometry(path)
        if not g:
            count("not a readable SER")
            continue
        w, h, planes, bps, in_file, _depth = g
        if scores[-1][0] != frames - 1 or in_file < frames:
            count("frame scores do not match the file: no clip")
            continue
        best = sorted(scores, key=lambda s: (-(s[1] if s[1] is not None else float("-inf")), s[0]))[:n]
        picks = sorted(s[0] for s in best)
        ser = read_ser(path)
        stamps = ser.get("_stamps") or None
        night = time.strftime("%Y-%m-%d", time.gmtime((hdr_ms or os.path.getmtime(path) * 1000) / 1000.0))
        stem = os.path.splitext(run_file)[0]
        out = os.path.join(dest, night, "%s_best%d.ser" % (stem, len(picks)))
        say("  clip of %s: %d of %d frames" % (run_file, len(picks), frames))
        try:
            side, k = write_clip(path, out, picks, w, h, planes, bps, stamps)
        except OSError as e:
            count("could not write")
            say("  could not write %s: %s" % (out, e))
            continue
        db.execute("DELETE FROM sample WHERE run_file = ? AND kind = 'best_clip'", (run_file,))
        db.execute("INSERT INTO sample (run_file, kind, path, sha256) VALUES (?, 'best_clip', ?, ?)",
                   (run_file, out, sha256_of(out)))
        db.commit()
        count("clip kept")
    return counts


# ── Tags and the safe-to-delete list ────────────────────────────

def tag(db, run_file, name, set_by="owner", note=None, remove=False):
    name = name.strip().lower()
    if not name or not all(c.isalnum() or c == "_" for c in name):
        raise ValueError("a tag is letters, digits and _ only")
    if remove:
        n = db.execute("DELETE FROM run_tag WHERE run_file = ? AND tag = ?", (run_file, name)).rowcount
    else:
        if not db.execute("SELECT 1 FROM run WHERE file = ? UNION SELECT 1 FROM ser_record WHERE run_file = ?",
                          (run_file, run_file)).fetchone():
            raise ValueError("no run named %s in the database" % run_file)
        n = db.execute("INSERT OR REPLACE INTO run_tag (run_file, tag, set_by, t_utc_ms, note, source) "
                       "VALUES (?, ?, ?, ?, ?, 'tool')", (run_file, name, set_by, int(time.time() * 1000), note)).rowcount
    db.commit()
    return n


def safe_to_delete(db, machine=None, exists=os.path.exists, stat=os.stat):
    """Every SER summarised on this machine and still on disk, with why it is
    held (an empty list when it is safe). Reads only; deletes nothing.
    Returns a list of (run_file, path, size_bytes, reasons). A record read on
    another machine names a path that is not this machine's; scan the drive
    here first to list it here."""
    machine = machine or platform.node()
    out = []
    rows = db.execute("SELECT run_file, path, size_bytes, mtime_utc_ms, sha256, complete, frames FROM ser_record "
                      "WHERE machine = ? COLLATE NOCASE ORDER BY run_file", (machine,)).fetchall()
    for run_file, path, size, mtime, sha, complete, frames in rows:
        if not path or not exists(path):
            continue
        why = []
        try:
            st = stat(path)
            if st.st_size != size or (mtime is not None and int(st.st_mtime * 1000) != mtime):
                why.append("the file changed since it was summarised: run the import again")
        except OSError:
            why.append("cannot read the file's size")
        if not complete:
            why.append("record not complete (no trailer, or an unclosed recording)")
        if not sha:
            why.append("no sha256 yet: run the import without --no-hash")
        n = db.execute("SELECT COUNT(*) FROM frame WHERE run_file = ?", (run_file,)).fetchone()[0]
        if not frames or n != frames:
            why.append("frame scores: %d of %s" % (n, frames))
        clip = db.execute("SELECT path FROM sample WHERE run_file = ? AND kind = 'best_clip'", (run_file,)).fetchone()
        if not clip or not clip[0] or not exists(clip[0]):
            why.append("no best-frames clip kept: run --keep-clips")
        tags = tags_of(db, run_file)
        if not db.execute("SELECT 1 FROM stack WHERE run_file = ?", (run_file,)).fetchone() and "no_stack" not in tags:
            why.append("no stack linked and not tagged no_stack")
        if "scanned" not in tags:
            why.append("not checked for golden moments yet: run --find-golden")
        if "golden_candidate" in tags:
            why.append("golden candidate, waiting for your word: " + (tags["golden_candidate"] or ""))
        if "golden" in tags:
            arch = tags.get("archived")
            ok = False
            if arch and exists(arch):
                try:
                    ok = stat(arch).st_size == size
                except OSError:
                    ok = False
            if not ok:
                why.append("golden, and not yet archived: run --archive")
        held = [t for t in tags if t not in RELEASING_TAGS + ("golden", "golden_candidate")]
        if held:
            why.append("tagged " + ", ".join(sorted(held)))
        out.append((run_file, path, size, why))
    return out


def print_safe_list(items, show_why=False, say=print):
    safe = [i for i in items if not i[3]]
    gb = sum(i[2] or 0 for i in safe) / 1e9
    say("Safe to delete: %d SER%s, %.1f GB. Nothing was deleted." % (len(safe), "" if len(safe) == 1 else "s", gb))
    for run_file, path, size, _ in safe:
        say("  %8.2f GB  %s" % ((size or 0) / 1e9, path))
    held = [i for i in items if i[3]]
    if not held:
        return
    reasons = {}
    for i in held:
        for r in i[3]:
            key = r.split(":")[0] if r.startswith(("frame scores", "golden candidate")) else r
            reasons[key] = reasons.get(key, 0) + 1
    say("Held back: %d SER%s, %.1f GB." % (len(held), "" if len(held) == 1 else "s",
                                            sum(i[2] or 0 for i in held) / 1e9))
    for r, n in sorted(reasons.items(), key=lambda x: -x[1]):
        say("  %4d  %s" % (n, r))
    only_clip = [i for i in held if i[3] == ["no best-frames clip kept: run --keep-clips"]]
    if only_clip:
        say("  %d of them are held only for want of a best-frames clip." % len(only_clip))
    if show_why:
        for run_file, path, _size, why in held:
            say("  %s: %s" % (path, "; ".join(why)))


# ── Self-test ───────────────────────────────────────────────────

def write_test_ser(path, w=4, h=2, frames=5, depth=8, start_utc_ms=1765584000000, interval_ms=10.0,
                   skip_after=None, trailer=True, header_count=None, colour=8):
    """A synthetic SER: a known header, frames of a known byte, and a trailer
    of stamps every interval_ms, with one missing interval after frame
    skip_after (a gap of 3 intervals)."""
    hdr = bytearray(SER_HEADER)
    hdr[0:14] = b"LUCAM-RECORDER"
    struct.pack_into("<7i", hdr, 14, 0, colour, 0, w, h, depth, frames if header_count is None else header_count)
    hdr[42:42 + 8] = b"Observer"
    hdr[82:82 + 15] = b"ZWO ASI678MC   "
    hdr[122:122 + 7] = b"C8 SCT "
    t0 = TICKS_AT_UNIX_EPOCH + start_utc_ms * 10000
    struct.pack_into("<qq", hdr, 162, t0, t0)
    bps = 2 if depth > 8 else 1
    stamps, t = [], t0
    for i in range(frames):
        stamps.append(t)
        t += int(interval_ms * 10000) * (3 if skip_after is not None and i == skip_after else 1)
    with open(path, "wb") as f:
        f.write(bytes(hdr))
        for i in range(frames):
            f.write(bytes([i % 256]) * (w * h * bps))
        if trailer:
            f.write(struct.pack("<%dq" % frames, *stamps))
    return stamps


def self_test():
    fails = []

    def check(ok, what):
        print("  [%s] %s" % ("PASS" if ok else "FAIL", what))
        if not ok:
            fails.append(what)

    print("ser_record self-test (phase 203)")
    check(ti.SCHEMA_VERSION >= 7 and "ser_record" in ti.SCHEMA_SQL and 7 in ti.MIGRATIONS,
          "schema 7 holds ser_record, stack and run_tag")
    check(ticks_to_utc_ms(TICKS_AT_UNIX_EPOCH + 1765584000000 * 10000) == 1765584000000, "SER ticks to UTC ms")
    check(ticks_to_utc_ms(0) is None and ticks_to_utc_ms(5) is None, "a zero or tiny stamp is not a date")
    check(best_second([0, 400, 800, 1200, 1600, 2000], [1, 1, 9, 9, 9, 1]) == (800, 9.0),
          "best second: the one-second window with the highest mean")
    check(best_second([0, 1], [1]) == (None, None), "best second needs a stamp per score")
    check(percentile([1, 2, 3, 4, 5], 0.5) == 3 and percentile([], 0.5) is None, "percentiles")

    with tempfile.TemporaryDirectory() as tmp:
        caps = os.path.join(tmp, "captures", "2026-12-12")
        os.makedirs(caps)
        good = os.path.join(caps, "jup1.ser")
        write_test_ser(good, frames=6, skip_after=2)
        r = read_ser(good)
        check(not r.get("error") and r["frames"] == 6 and r["trailer"] == 1 and r["recovered"] == 0,
              "header and trailer read: 6 frames, trailer present")
        check((r["colour"], r["width"], r["height"], r["bit_depth"]) == ("RGGB", 4, 2, 8), "colour, size and depth")
        check((r["observer"], r["instrument"], r["telescope"]) == ("Observer", "ZWO ASI678MC", "C8 SCT"),
              "observer, instrument and telescope, padding trimmed")
        check(r["header_utc_ms"] == 1765584000000, "header time in UTC ms")
        t = timing(r["_stamps"])
        check(t["median_interval_ms"] == 10.0 and abs(t["fps"] - 100.0) < 1e-9, "median interval 10 ms, 100 fps")
        check(t["gaps"] == 1 and t["max_gap_ms"] == 30.0, "one gap of 30 ms found")
        check(t["first_utc_ms"] == 1765584000000 and t["last_utc_ms"] == 1765584000000 + 70, "first and last frame")

        open_run = os.path.join(caps, "crash.ser")
        write_test_ser(open_run, frames=4, trailer=False, header_count=0)
        r2 = read_ser(open_run)
        check(r2["frames"] == 4 and r2["recovered"] == 1 and r2["trailer"] == 0,
              "an unclosed recording: counted from its size, no trailer")
        check(summarise(r2)["complete"] == 0, "an unclosed recording's record is not complete")
        w16 = os.path.join(caps, "sat16.ser")
        write_test_ser(w16, frames=3, depth=12, colour=0)
        r3 = read_ser(w16)
        check(r3["frames"] == 3 and r3["trailer"] == 1 and r3["colour"] == "MONO", "a 12-bit mono SER")
        bad = os.path.join(caps, "notser.ser")
        with open(bad, "wb") as f:
            f.write(b"x" * 300)
        check(read_ser(bad).get("error") == "not a SER file", "a file that is not a SER is refused")
        emu = os.path.join(caps, "emu.ser")
        write_test_ser(emu, frames=2)

        dbp = os.path.join(tmp, "telemetry.db")
        db = open_db(dbp)
        db.execute("INSERT INTO run (file, obs, source) VALUES ('jup1.ser', 'target = Jupiter\ncm_sys2_deg = 41.25', 'app')")
        db.execute("INSERT INTO run (file, source) VALUES ('crash.ser', 'app')")
        db.execute("INSERT INTO run (file, source) VALUES ('sat16.ser', 'app')")
        db.execute("INSERT INTO run (file, source) VALUES ('notser.ser', 'app')")
        db.executemany("INSERT INTO frame (run_file, idx, sharpness) VALUES ('jup1.ser', ?, ?)",
                       [(0, 10.0), (1, 20.0), (2, 30.0), (3, 90.0), (4, 80.0), (5, 70.0)])
        db.commit()
        rows, counts = scan([os.path.join(tmp, "captures")], db=db, say=lambda *a: None)
        q = lambda sql, *a: db.execute(sql, a).fetchall()
        check(not q("SELECT 1 FROM ser_record WHERE run_file = 'emu.ser'"),
              "a SER with no run in the database is skipped (the emulator rule stands)")
        rec = dict(zip(COLUMNS, q("SELECT %s FROM ser_record WHERE run_file = 'jup1.ser'" % ", ".join(COLUMNS))[0]))
        check(rec["complete"] == 1 and rec["frames"] == 6 and rec["scores"] == 6 and rec["gaps"] == 1,
              "jup1: complete, 6 frames, 6 scores, 1 gap")
        check(rec["sha256"] == sha256_of(good) and rec["size_bytes"] == os.path.getsize(good), "size and sha256 kept")
        check(rec["sharp_p50"] == 50.0 and rec["sharp_p90"] == 85.0, "sharpness percentiles from the frame table")
        # Stamps 0, 10, 20, 50, 60, 70 ms: every window holds the rest of the
        # run, so the best starts at frame 3 (90, 80, 70: mean 80).
        check((rec["best_second_utc_ms"], rec["best_second_sharp"]) == (1765584000000 + 50, 80.0),
              "best second: from frame 3, mean 80")
        check(rec["cm_sys2_deg"] == 41.25, "central meridian from the observation record")
        check(rec["time_source"] == "trailer", "time source: the trailer")
        check(counts.get("not a readable SER") == 1, "the bad file is counted, not stored")

        rows2, counts2 = scan([os.path.join(tmp, "captures")], db=db, say=lambda *a: None)
        check(counts2.get("unchanged since the last read") == 3 and not rows2, "a second scan reads nothing again")

        # The app's own record wins; the import only adds the hash.
        db.execute("UPDATE ser_record SET source = 'app', sha256 = NULL, mtime_utc_ms = 1 WHERE run_file = 'sat16.ser'")
        db.commit()
        _r, c3 = scan([os.path.join(tmp, "captures")], db=db, say=lambda *a: None)
        src, sha = q("SELECT source, sha256 FROM ser_record WHERE run_file = 'sat16.ser'")[0]
        check(src == "app" and sha == sha256_of(w16) and c3.get("hash added") == 1,
              "the app's record is kept; the import adds only its hash")

        # 203.7: the owner moved the SER into a folder after the night. The
        # app's record follows the file; its own data stays.
        moved_dir = os.path.join(tmp, "captures", "640")
        os.makedirs(moved_dir)
        old_path = q("SELECT path FROM ser_record WHERE run_file = 'sat16.ser'")[0][0]
        new_path = os.path.join(moved_dir, "sat16.ser")
        os.replace(old_path, new_path)
        db.execute("UPDATE ser_record SET instrument = 'from the app' WHERE run_file = 'sat16.ser'")
        db.commit()
        _r, c4 = scan([os.path.join(tmp, "captures")], db=db, say=lambda *a: None)
        p4, src4, ins4 = q("SELECT path, source, instrument FROM ser_record WHERE run_file = 'sat16.ser'")[0]
        check(c4.get("moved: path updated") == 1 and p4 == new_path and src4 == "app" and ins4 == "from the app",
              "a moved SER: the app's record takes the new path and keeps its data (%s)" % c4)
        os.replace(new_path, old_path)
        db.execute("UPDATE ser_record SET path = ? WHERE run_file = 'sat16.ser'", (old_path,))
        db.commit()

        # Another machine: an import file, then loaded here.
        other = os.path.join(tmp, "E")
        os.makedirs(other)
        write_test_ser(os.path.join(other, "jup2.ser"), frames=3)
        write_test_ser(os.path.join(other, "stranger.ser"), frames=2)
        exp_rows, _ = scan([other], db=None, machine="Elminster", say=lambda *a: None)
        jf = os.path.join(tmp, "ser_records.jsonl")
        export(exp_rows, jf)
        db.execute("INSERT INTO run (file, obs, source) VALUES ('jup2.ser', 'cm_sys1_deg = 12.5', 'app')")
        db.executemany("INSERT INTO frame (run_file, idx, sharpness) VALUES ('jup2.ser', ?, ?)",
                       [(0, 1.0), (1, 2.0), (2, 3.0)])
        lc = load(db, jf, say=lambda *a: None)
        j2 = q("SELECT machine, scores, sharp_p50, cm_sys1_deg, source FROM ser_record WHERE run_file = 'jup2.ser'")
        check(j2 == [("Elminster", 3, 2.0, 12.5, "import:file:ser_records.jsonl")],
              "an import file from another machine loads, with this database's scores and meridians")
        check(lc.get("no run in the database") == 1 and not q("SELECT 1 FROM ser_record WHERE run_file = 'stranger.ser'"),
              "a record with no run is held back, not added")

        # The safe-to-delete list. Nothing is deleted by it.
        items = {i[0]: i[3] for i in safe_to_delete(db)}
        check("jup2.ser" not in items, "a SER on another machine is not listed here")
        check(any("best-frames clip" in w for w in items["jup1.ser"]) and
              any("no stack linked" in w for w in items["jup1.ser"]), "jup1 held: no samples, no stack")
        check(any("not complete" in w for w in items["crash.ser"]), "an unclosed recording is held")
        kc = keep_clips(db, os.path.join(tmp, "S", "SerClips"), n=4, say=lambda *a: None)
        clip = q("SELECT path, sha256 FROM sample WHERE run_file = 'jup1.ser' AND kind = 'best_clip'")
        check(kc.get("clip kept", 0) >= 1 and clip and os.path.exists(clip[0][0]) and clip[0][1] == sha256_of(clip[0][0]),
              "a best-frames clip is written beside the archive and recorded with its sha256")
        cr = read_ser(clip[0][0])
        check(cr["frames"] == 4 and cr["trailer"] == 1 and (cr["width"], cr["height"]) == (2, 2) and
              [ticks_to_utc_ms(x) for x in cr["_stamps"]] == [1765584000000 + d for d in (20, 50, 60, 70)],
              "the clip holds the 4 sharpest frames (2 to 5), in time order, with their own stamps, cropped to the frame")
        check(keep_clips(db, os.path.join(tmp, "S", "SerClips"), n=4, say=lambda *a: None).get("already has a clip", 0) >= 1,
              "a SER with a clip is not clipped again")
        tag(db, "jup1.ser", "no_stack")
        check({i[0]: i[3] for i in safe_to_delete(db)}["jup1.ser"] ==
              ["not checked for golden moments yet: run --find-golden"], "not yet checked for golden moments: held")
        fg = find_golden(db, say=lambda *a: None)
        check(fg.get("checked", 0) >= 1 and "scanned" in tags_of(db, "jup1.ser"), "the golden check reads it and marks it")
        check(safe_to_delete(db)[[i[0] for i in safe_to_delete(db)].index("jup1.ser")][3] == [],
              "with samples kept, no_stack, and nothing golden found, jup1 is safe")
        check(any(i[0] == "jup1.ser" and i[3] == [] for i in safe_to_delete(db, machine=platform.node().upper())) and
              any(i[0] == "jup1.ser" for i in safe_to_delete(db, machine=platform.node().lower())),
              "the machine name matches in any case (the app writes COMPUTERNAME, upper-case)")
        check(find_golden(db, say=lambda *a: None).get("checked", 0) == 0, "a checked SER is not read again")
        mark_golden(db, "jup1.ser", True)
        held = {i[0]: i[3] for i in safe_to_delete(db)}["jup1.ser"]
        check(held == ["golden, and not yet archived: run --archive"], "a golden SER is held until it is archived")
        mark_golden(db, "jup1.ser", False)
        db.execute("UPDATE frame SET sharpness = sharpness WHERE run_file = 'jup1.ser'")
        db.execute("DELETE FROM frame WHERE run_file = 'jup1.ser' AND idx = 5")
        check(any(w.startswith("frame scores: 5 of 6") for w in {i[0]: i[3] for i in safe_to_delete(db)}["jup1.ser"]),
              "a missing frame score holds it back")
        db.execute("INSERT INTO frame (run_file, idx, sharpness) VALUES ('jup1.ser', 5, 70.0)")
        with open(good, "ab") as f:
            f.write(b"\0")
        check(any("changed since" in w for w in {i[0]: i[3] for i in safe_to_delete(db)}["jup1.ser"]),
              "a file changed after its summary is held back")
        check(os.path.exists(good) and os.path.exists(open_run), "the list deleted nothing")
        try:
            tag(db, "nosuch.ser", "no_stack")
            check(False, "a tag on an unknown run is refused")
        except ValueError:
            check(True, "a tag on an unknown run is refused")
        try:
            tag(db, "jup1.ser", "drop table")
            check(False, "a tag with spaces is refused")
        except ValueError:
            check(True, "a tag with spaces is refused")
        lines = []
        print_safe_list(safe_to_delete(db), show_why=True, say=lines.append)
        check(lines[0].startswith("Safe to delete: 0 SERs") and "Nothing was deleted" in lines[0],
              "the list says what is safe and that nothing was deleted")

        # 203.3: SERs the database never saw, stacks, golden moments, the archive.
        import ser_events
        edrive = os.path.join(tmp, "Edrive", "2026-11-21")
        os.makedirs(os.path.join(edrive, "jup9_AS", "AS_P50"))
        flash = os.path.join(edrive, "jup9.ser")
        ser_events.write_scene_ser(flash, flash=40)
        with open(os.path.join(edrive, "jup9_AS", "AS_P50", "jup9_lapl4_ap20.tif"), "wb") as f:
            f.write(b"tif")
        with open(os.path.join(edrive, "jup9_quality.txt"), "w") as f:
            f.write("1\n")
        with open(os.path.join(edrive, "other_stack.png"), "wb") as f:
            f.write(b"png")
        _r, c = scan([os.path.join(tmp, "Edrive")], db=db, say=lambda *a: None)
        check(c.get("skipped: no run in the database (emulator, or not imported yet)") == 1 and
              not q("SELECT 1 FROM ser_record WHERE run_file = 'jup9.ser'"), "without --all, a SER with no run is skipped")
        _r, c = scan([os.path.join(tmp, "Edrive")], db=db, say=lambda *a: None, all_sers=True)
        check(c.get("recorded with no run in the database") == 1 and q("SELECT frames FROM ser_record WHERE run_file = 'jup9.ser'") == [(80,)],
              "with --all, a SER the database never saw is recorded")
        st = q("SELECT tool, path FROM stack WHERE run_file = 'jup9.ser'")
        check(len(st) == 1 and st[0][0] == "AutoStakkert" and st[0][1].endswith("jup9_lapl4_ap20.tif"),
              "its AutoStakkert stack is linked, another run's stack is not")
        fg = find_golden(db, say=lambda *a: None)
        cand = {r[0]: r[2] for r in candidates(db)}
        check("jup9.ser" in cand and "flash at frame 40" in cand["jup9.ser"], "the flash makes it a golden candidate")
        why = {i[0]: i[3] for i in safe_to_delete(db)}["jup9.ser"]
        check(any(w.startswith("golden candidate") for w in why), "a candidate is held until you decide")
        mark_golden(db, "jup9.ser", True)
        check("golden_candidate" not in tags_of(db, "jup9.ser") and "golden" in tags_of(db, "jup9.ser"),
              "marking it golden takes the candidate mark off")
        arch = os.path.join(tmp, "S", "GoldenArchive")
        ac = archive(db, arch, say=lambda *a: None)
        night = [d2 for d2 in os.listdir(arch)]
        copied = os.path.join(arch, night[0], "jup9.ser")
        check(ac.get("archived") == 1 and os.path.exists(copied) and
              os.path.exists(os.path.join(arch, night[0], "jup9_quality.txt")) and
              os.path.exists(os.path.join(arch, night[0], "jup9_AS", "AS_P50", "jup9_lapl4_ap20.tif")) and
              not os.path.exists(os.path.join(arch, night[0], "other_stack.png")),
              "archive: the SER, its sidecar and its stack are copied, nothing else")
        check(tags_of(db, "jup9.ser").get("archived") == copied and os.path.exists(flash),
              "the verified copy is marked archived; the original is left alone")
        why = {i[0]: i[3] for i in safe_to_delete(db)}["jup9.ser"]
        check(not any("golden" in w for w in why), "once archived, golden no longer holds the E: copy back")
        bad = os.path.join(tmp, "S2")
        mark_golden(db, "jup1.ser", True)
        db.execute("DELETE FROM run_tag WHERE run_file = 'jup1.ser' AND tag = 'archived'")

        def bad_copy(src, to):
            with open(to, "wb") as f:
                f.write(b"truncated")
        ac2 = archive(db, bad, say=lambda *a: None, copy=bad_copy)
        check(ac2.get("copy did not match: not marked") == 1 and "archived" not in tags_of(db, "jup1.ser"),
              "a copy that does not match its record is not marked archived")
        check(red_spot_transit("jupiter_disc = Red Spot 12 min past the meridian; Io shadow transit")[0] and
              not red_spot_transit("jupiter_disc = Io shadow transit")[0], "a Red Spot with a moon transit is recognised")
        db.close()

        # The clip crops round the planet in each frame, on even pixels.
        scene = os.path.join(tmp, "scene.ser")
        ser_events.write_scene_ser(scene, frames=10, w=64, h=48, jitter=False)
        g = ser_events.frame_geometry(scene)
        side, k = write_clip(scene, os.path.join(tmp, "scene_clip.ser"), [2, 5, 7], g[0], g[1], g[2], g[3], None)
        cr = read_ser(os.path.join(tmp, "scene_clip.ser"))
        check(k == 3 and cr["frames"] == 3 and cr["width"] == side and side % 2 == 0 and 32 <= side <= 48,
              "a 64x48 scene with a 24-pixel planet: 3 frames cropped to a %d-pixel square" % side)
        with open(os.path.join(tmp, "scene_clip.ser"), "rb") as f:
            f.seek(SER_HEADER + (side // 2) * side + side // 2)
            centre = f.read(1)[0]
        check(centre >= 140, "the crop is centred on the planet")
        scene16 = os.path.join(tmp, "scene16.ser")
        ser_events.write_scene_ser(scene16, frames=4, w=64, h=48, depth=16, jitter=False)
        with open(scene16, "rb") as f:
            f.seek(SER_HEADER)
            raw16 = f.read(64 * 48 * 2)
        cx, cy, ext = planet_box(raw16, 64, 48, 1, 2)
        check(abs(cx - 32) <= 2 and abs(cy - 24) <= 2 and 16 <= ext <= 32,
              "a 16-bit frame: the planet is found at the centre (%d, %d), %d pixels across" % (cx, cy, ext))

        # A version 6 database (today's on StarMachine) takes migration 7 and keeps its rows.
        v6 = os.path.join(tmp, "v6.db")
        old = sqlite3.connect(v6)
        old.executescript(ti.SCHEMA_SQL + "DROP TABLE ser_record; DROP TABLE stack; DROP TABLE run_tag;"
                          "INSERT OR REPLACE INTO meta (key, value) VALUES ('schema_version', '6');"
                          "INSERT INTO run (file, source) VALUES ('old.ser', 'app');")
        ti.migrate(old)
        names = {r[0] for r in old.execute("SELECT name FROM sqlite_master WHERE type = 'table'")}
        check({"ser_record", "stack", "run_tag"} <= names and
              old.execute("SELECT value FROM meta WHERE key = 'schema_version'").fetchone()[0] == str(ti.SCHEMA_VERSION) and
              old.execute("SELECT COUNT(*) FROM run").fetchone()[0] == 1,
              "a version 6 database migrates to 7 and keeps its rows")
        old.close()

    print("%s (%d failure%s)" % ("FAILED" if fails else "ALL PASSED", len(fails), "" if len(fails) == 1 else "s"))
    return 1 if fails else 0


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--db", help="telemetry.db")
    ap.add_argument("--scan", action="append", help="a folder to look for SERs in (repeatable)")
    ap.add_argument("--export", help="with --scan and no --db: write an import file for the database's machine")
    ap.add_argument("--load", help="load an import file written on another machine")
    ap.add_argument("--no-hash", action="store_true", help="skip the sha256 (fast, but the SER is then not safe to delete)")
    ap.add_argument("--safe-to-delete", action="store_true", help="list the SERs that are safe to delete (deletes nothing)")
    ap.add_argument("--why", action="store_true", help="with --safe-to-delete: say why each held SER is held")
    ap.add_argument("--tag", nargs=2, metavar=("RUN", "TAG"), help="tag a run (no_stack, golden, keep, ...)")
    ap.add_argument("--untag", nargs=2, metavar=("RUN", "TAG"), help="take a tag off a run")
    ap.add_argument("--all", action="store_true", help="with --scan: record SERs whose run is not in the database too")
    ap.add_argument("--find-golden", action="store_true",
                    help="read the pixels of each recorded SER not yet checked and mark golden candidates")
    ap.add_argument("--review", action="store_true", help="list the golden candidates and why")
    ap.add_argument("--golden", metavar="RUN", help="mark a run golden (kept, archived with --archive)")
    ap.add_argument("--not-golden", metavar="RUN", help="mark a run not golden")
    ap.add_argument("--keep-clips", metavar="FOLDER",
                    help="write a best-frames clip of each SER here (the %d sharpest frames, cropped)" % CLIP_FRAMES)
    ap.add_argument("--archive", metavar="FOLDER", help="copy every golden SER here, hash-checked (copies only)")
    ap.add_argument("--self-test", action="store_true")
    a = ap.parse_args(argv)
    if a.self_test:
        return self_test()
    if a.export:
        if a.db or not a.scan:
            ap.error("--export takes --scan and no --db")
        rows, counts = scan(a.scan, db=None, hash_files=not a.no_hash)
        export(rows, a.export)
        print("Wrote %d record%s to %s. Load it on the database's machine with --load." % (
            len(rows), "" if len(rows) == 1 else "s", a.export))
        return 0
    if not a.db:
        ap.error("--db is required")
    if not os.path.exists(a.db):
        ap.error("no database at %s" % a.db)
    db = open_db(a.db)
    did = False
    if a.scan:
        _rows, counts = scan(a.scan, db=db, hash_files=not a.no_hash, all_sers=a.all)
        print("SER records: " + (", ".join("%s %d" % kv for kv in sorted(counts.items())) or "no SERs found"))
        did = True
    if a.load:
        counts = load(db, a.load)
        print("Loaded %s: " % a.load + (", ".join("%s %d" % kv for kv in sorted(counts.items())) or "nothing"))
        did = True
    for pair, remove in ((a.tag, False), (a.untag, True)):
        if pair:
            try:
                n = tag(db, pair[0], pair[1], remove=remove)
            except ValueError as e:
                print("Not done: %s" % e)
                return 1
            print("%s %s on %s (%d row)" % ("Took off" if remove else "Tagged", pair[1], pair[0], n))
            did = True
    for run, golden in ((a.golden, True), (a.not_golden, False)):
        if run:
            try:
                mark_golden(db, run, golden)
            except ValueError as e:
                print("Not done: %s" % e)
                return 1
            print("Marked %s %s" % (run, "golden" if golden else "not golden"))
            did = True
    if a.find_golden:
        counts = find_golden(db)
        print("Golden check: " + (", ".join("%s %d" % kv for kv in sorted(counts.items())) or "no SERs on this machine"))
        did = True
    if a.review or a.find_golden:
        c = candidates(db)
        print("Golden candidates: %d. Mark each with --golden RUN or --not-golden RUN." % len(c))
        for run_file, path, note in c:
            print("  %s  (%s)\n      %s" % (run_file, path or "not on disk", note or ""))
        did = True
    if a.keep_clips:
        counts = keep_clips(db, a.keep_clips)
        print("Best-frames clips in %s: " % a.keep_clips + (", ".join("%s %d" % kv for kv in sorted(counts.items())) or "no SERs"))
        did = True
    if a.archive:
        counts = archive(db, a.archive)
        print("Archive to %s: " % a.archive + (", ".join("%s %d" % kv for kv in sorted(counts.items())) or "no golden SERs"))
        did = True
    if a.safe_to_delete:
        print_safe_list(safe_to_delete(db), show_why=a.why)
        did = True
    if not did:
        ap.error("nothing to do: give --scan, --load, --tag, --untag, --find-golden, --review, --golden, "
                 "--not-golden, --keep-clips, --archive or --safe-to-delete")
    db.close()
    return 0


if __name__ == "__main__":
    sys.exit(main())
