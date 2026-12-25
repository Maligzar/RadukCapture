#pragma once
// ============================================================
// Telemetry.h -- phase 196.0: one database every feature learns from
// ============================================================
//
// The owner, 2026-12-05: "We will need to make sure to keep a database of
// the telemetry so that I don't have to keep the files" -- the 11-07 and
// 11-21 sky SERs were deleted for space, and with them the only copy of
// some of what those nights measured. Then: "we should be leveraging all of
// this together since it is all related" -- GoTo, autofocus, lock and
// seeing each kept their own store (pointing_log.csv, focus_history.jsonl,
// the drop ledger and seeing tally only as log text), and no question that
// crosses two of them could be asked.
//
// So: one SQLite file, telemetry.db, in TelemetryDir (rig.ini; default
// <data root>\telemetry), kept forever. Every row carries the same keys --
// the session (one launch, its start in UTC ms), the run (the recording's
// file name) and the time in UTC ms -- so focus can be read against
// temperature AND altitude AND seeing, and a GoTo miss against the time
// since ALIGN.
//
// THE EMULATOR NEVER WRITES HERE. The owner, 2026-12-05: "make sure it
// ignores emulator data." An emulated Jupiter at seeing 9.9 is not
// something to learn from (the phase 124 rule), so main.cpp does not open
// the store when the app runs as the emulator, and the importer skips
// emulator logs, captures (camera "[EMU]") and pointing_model_emu.csv, and
// any focus or pointing row it cannot place inside a HARDWARE session. The
// rig column stays in the schema only so a row's origin is explicit.
//
// The existing files are still written (dual write): AS!3 users read
// _quality.txt, CI reads docs/sky_sessions.json, focus_mcp.py reads the
// jsonl. A file is retired only when nothing reads it (196.4).
//
// This header is pure: the schema, the record type, the SQL and spool
// text for a record, the builders for each kind, and the sink core code
// emits to. The queue, the writer thread and the spool are
// core/TelemetryStore.h; the SQLite calls are core/TelemetrySqlite.h.
// tools/telemetry_import.py creates the same schema (its --check compares
// it with kSchemaSql below) and backfills from the files already on disk.
// Plan: docs/Phase196-Plan-Telemetry-Database.md.
// ============================================================

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

namespace raduk::core::telemetry {

// 1: 196.0. 2: 196.1 (eaf_move from/leg/result, lock_event target,
// track_sample). 3: 197.0 (usb_device, usb_event: core/UsbTelemetry.h).
// 4: 198.3 (focus_point, focus_decision: REFINE's probes and every
// REFINE / keeper decision, with why). 5: 199.1 (mount_move: every move
// of the mount after alignment, in the HOME count's frame). 6: 174.4
// (env_sample: humidity, cloud, wind and the focuser's position over the
// night, one value a row, for the Focus and temperature window's record).
// 7: the SER record, stages A.0 and A.1 (ser_record: what each SER held,
// kept after the file is gone; stack: stacks made from a run; run_tag:
// tags such as no_stack or golden. core/SerRecord.h,
// docs/Phase203-Plan-SER-Record.md). 8: align_point (every ALIGN, plate
// solve and centred lock the pointing model could learn from, with what
// became of it; AltAzPointingModel.h, the owner 2026-12-19).
// A fresh database is created at the newest version; an
// older one is brought up by kMigrations, in order (see MigrationSql).
// Changing it: the checklist in SCHEMA-CHANGES.md, beside this file
// (phase 224.0, architecture plan A0.2).
inline constexpr int kSchemaVersion = 8;

// The whole schema. tools/telemetry_import.py --check reads the text
// between the BEGIN and END markers and fails CI if its own copy differs.
// Every table carries session_id / run_file / t_utc_ms / rig where they
// apply. Tables 196.0 does not fill yet are created now so the schema is
// stable for the importer and later stages.
// TELEMETRY-SCHEMA-BEGIN
inline constexpr const char* kSchemaSql = R"SQL(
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
)SQL";
// TELEMETRY-SCHEMA-END

// What brings a database at version N-1 to N. Only ever appended to: a
// released step is never edited. tools/telemetry_import.py keeps the same
// list (--check compares them).
// TELEMETRY-MIGRATIONS-BEGIN
struct Migration { int to; const char* sql; };
inline constexpr Migration kMigrations[] = {
    {2, "ALTER TABLE eaf_move ADD COLUMN from_pos INTEGER; ALTER TABLE eaf_move ADD COLUMN leg INTEGER; ALTER TABLE eaf_move ADD COLUMN result TEXT; ALTER TABLE lock_event ADD COLUMN target TEXT;"},
    {3, "CREATE TABLE IF NOT EXISTS usb_device (id INTEGER PRIMARY KEY, session_id INTEGER, t_utc_ms INTEGER, instance TEXT, role TEXT, name TEXT, vid TEXT, pid TEXT, speed TEXT, super_capable INTEGER, controller INTEGER, controller_name TEXT, hub_path TEXT, port INTEGER, driver TEXT, child_driver TEXT, drives TEXT, com_port TEXT, problem INTEGER, conn_status TEXT, source TEXT); CREATE TABLE IF NOT EXISTS usb_event (id INTEGER PRIMARY KEY, session_id INTEGER, t_utc_ms INTEGER, kind TEXT, instance TEXT, role TEXT, name TEXT, detail TEXT, source TEXT); CREATE INDEX IF NOT EXISTS ix_usb_event_t ON usb_event (t_utc_ms);"},
    {4, "CREATE TABLE IF NOT EXISTS focus_point (id INTEGER PRIMARY KEY, session_id INTEGER, t_utc_ms INTEGER, refine_id TEXT, target TEXT, pos INTEGER, offset_steps INTEGER, direction INTEGER, exposure_ms REAL, gain REAL, peak REAL, score REAL, spread REAL, snr REAL, weight REAL, frames INTEGER, spikes INTEGER, kept INTEGER, why TEXT, source TEXT); CREATE TABLE IF NOT EXISTS focus_decision (id INTEGER PRIMARY KEY, session_id INTEGER, t_utc_ms INTEGER, refine_id TEXT, target TEXT, kind TEXT, pos_before INTEGER, pos_after INTEGER, baseline_pos INTEGER, zone_steps INTEGER, zone_source TEXT, fit_pos REAL, fit_sigma REAL, focuser_temp_c REAL, camera_temp_c REAL, predicted REAL, applied REAL, variance REAL, score_ratio REAL, peak_ratio REAL, exposure_ms REAL, gain REAL, decision TEXT, why TEXT, source TEXT); CREATE INDEX IF NOT EXISTS ix_focus_point_ref ON focus_point (refine_id);"},
    {5, "CREATE TABLE IF NOT EXISTS mount_move (id INTEGER PRIMARY KEY, session_id INTEGER, t_utc_ms INTEGER, kind TEXT, cause TEXT, frame TEXT, start_utc_ms INTEGER, from_az REAL, from_alt REAL, to_az REAL, to_alt REAL, home_az REAL, home_alt REAL, home_source TEXT, hc_alt REAL, hc_az REAL, detail TEXT, source TEXT); CREATE INDEX IF NOT EXISTS ix_mount_move_t ON mount_move (t_utc_ms);"},
    {6, "CREATE TABLE IF NOT EXISTS env_sample (id INTEGER PRIMARY KEY, session_id INTEGER, t_utc_ms INTEGER, quantity TEXT, value REAL, unit TEXT, source TEXT); CREATE INDEX IF NOT EXISTS ix_env_sample_t ON env_sample (quantity, t_utc_ms);"},
    {7, "CREATE TABLE IF NOT EXISTS ser_record (run_file TEXT PRIMARY KEY, path TEXT, machine TEXT, size_bytes INTEGER, mtime_utc_ms INTEGER, sha256 TEXT, colour TEXT, width INTEGER, height INTEGER, bit_depth INTEGER, frames_header INTEGER, frames INTEGER, recovered INTEGER, observer TEXT, instrument TEXT, telescope TEXT, header_utc_ms INTEGER, trailer INTEGER, first_utc_ms INTEGER, last_utc_ms INTEGER, median_interval_ms REAL, fps REAL, gaps INTEGER, max_gap_ms REAL, time_source TEXT, scores INTEGER, sharp_p10 REAL, sharp_p50 REAL, sharp_p90 REAL, best_second_utc_ms INTEGER, best_second_sharp REAL, cm_sys1_deg REAL, cm_sys2_deg REAL, cm_sys3_deg REAL, complete INTEGER, read_utc_ms INTEGER, source TEXT); CREATE TABLE IF NOT EXISTS stack (id INTEGER PRIMARY KEY, run_file TEXT, tool TEXT, frames_used INTEGER, path TEXT, machine TEXT, sha256 TEXT, t_utc_ms INTEGER, source TEXT, UNIQUE (run_file, machine, path)); CREATE TABLE IF NOT EXISTS run_tag (run_file TEXT, tag TEXT, set_by TEXT, t_utc_ms INTEGER, note TEXT, source TEXT, PRIMARY KEY (run_file, tag)); CREATE INDEX IF NOT EXISTS ix_stack_run ON stack (run_file);"},
    {8, "CREATE TABLE IF NOT EXISTS align_point (id INTEGER PRIMARY KEY, session_id INTEGER, t_utc_ms INTEGER, target TEXT, kind TEXT, mode TEXT, outcome TEXT, ra_j2000_h REAL, dec_j2000 REAL, true_alt REAL, true_az REAL, hc_alt REAL, hc_az REAL, frame TEXT, frame_alt REAL, frame_az REAL, off_alt_arcmin REAL, off_az_arcmin REAL, sep_arcmin REAL, check_miss_arcmin REAL, model_points INTEGER, model_terms INTEGER, model_rms_arcmin REAL, detail TEXT, source TEXT); CREATE INDEX IF NOT EXISTS ix_align_point_t ON align_point (t_utc_ms);"},
};
// TELEMETRY-MIGRATIONS-END

// The script that takes a database from `from` to kSchemaVersion and
// records it, in one transaction. from <= 0: a database just created from
// kSchemaSql, already at the newest shape, which only needs its version
// written. "" when there is nothing to do.
inline std::string MigrationSql(int from) {
    if (from >= kSchemaVersion) return "";
    std::string s = "BEGIN;\n";
    if (from > 0)
        for (const Migration& m : kMigrations)
            if (m.to > from && m.to <= kSchemaVersion) { s += m.sql; s += '\n'; }
    s += "INSERT OR REPLACE INTO meta (key, value) VALUES ('schema_version', '" + std::to_string(kSchemaVersion) + "');\n";
    return s + "COMMIT;";
}

// Opening pragmas: WAL so a reader (the importer, an MCP tool) never blocks
// the writer; NORMAL sync is safe in WAL (a power cut can lose the last
// batch, never corrupt the file).
inline constexpr const char* kOpenPragmas =
    "PRAGMA journal_mode=WAL; PRAGMA synchronous=NORMAL; PRAGMA foreign_keys=OFF;";

// ── A value and a record ────────────────────────────────────

struct Value {
    enum Kind { Null, Int, Real, Text } kind = Null;
    long long   i = 0;
    double      r = 0.0;
    std::string s;

    static Value N() { return {}; }
    static Value I(long long v) { Value x; x.kind = Int; x.i = v; return x; }
    // NaN and infinity are "not known": stored as NULL, never as a number.
    static Value R(double v) { Value x; if (std::isfinite(v)) { x.kind = Real; x.r = v; } return x; }
    static Value T(const std::string& v) { Value x; x.kind = Text; x.s = v; return x; }
    // -1 (or below) as "not known", the convention of the structs it comes from.
    static Value IKnown(long long v) { return v < 0 ? N() : I(v); }
};

enum class OnConflict { Abort, Ignore, Replace };

struct Record {
    std::string table;
    std::vector<std::pair<std::string, Value>> cols;
    OnConflict conflict = OnConflict::Abort;

    Record& Set(const std::string& k, Value v) { cols.emplace_back(k, std::move(v)); return *this; }
};

// A table or column name: lower-case letters, digits and '_' only, so a
// name can never carry SQL. Every name here is a literal in this file; the
// check is for the spool, which is read back from disk.
inline bool SafeName(const std::string& n) {
    if (n.empty() || n.size() > 64) return false;
    for (char c : n)
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_')) return false;
    return !(n[0] >= '0' && n[0] <= '9');
}

inline std::string SqlQuote(const std::string& s) {
    std::string o = "'";
    for (char c : s) {
        if (c == '\'') o += "''";
        else if (c == '\0') continue;      // SQLite text would end there
        else o += c;
    }
    return o + "'";
}

inline std::string SqlLiteral(const Value& v) {
    char b[40];
    switch (v.kind) {
    case Value::Int:  snprintf(b, sizeof(b), "%lld", v.i); return b;
    case Value::Real: snprintf(b, sizeof(b), "%.17g", v.r); return b;
    case Value::Text: return SqlQuote(v.s);
    default:          return "NULL";
    }
}

// One INSERT for a record, or "" if any name is not safe.
inline std::string InsertSql(const Record& r) {
    if (!SafeName(r.table) || r.cols.empty()) return "";
    std::string o = "INSERT ";
    if (r.conflict == OnConflict::Ignore) o += "OR IGNORE ";
    else if (r.conflict == OnConflict::Replace) o += "OR REPLACE ";
    o += "INTO " + r.table + " (";
    std::string vals;
    for (size_t k = 0; k < r.cols.size(); ++k) {
        if (!SafeName(r.cols[k].first)) return "";
        if (k) { o += ", "; vals += ", "; }
        o += r.cols[k].first;
        vals += SqlLiteral(r.cols[k].second);
    }
    return o + ") VALUES (" + vals + ");";
}

// ── The spool: one JSON object per line ─────────────────────
//
// When the database cannot be opened (the S drive asleep, unplugged, or a
// network path), records go to <data root>\telemetry\spool\*.jsonl and are
// replayed into the database the next time it opens. Self-contained so a
// person (or the importer) can read a spool without the app.
//   {"t":"seeing","m":"i","c":{"session_id":1,"target":"Jupiter","x":null}}
// m is the conflict mode: a abort, i ignore, r replace.

inline void JsonEscapeTo(std::string& o, const std::string& s) {
    o += '"';
    for (unsigned char c : s) {
        switch (c) {
        case '"':  o += "\\\""; break;
        case '\\': o += "\\\\"; break;
        case '\n': o += "\\n";  break;
        case '\r': o += "\\r";  break;
        case '\t': o += "\\t";  break;
        default:
            if (c < 0x20) { char b[8]; snprintf(b, sizeof(b), "\\u%04x", c); o += b; }
            else o += (char)c;
        }
    }
    o += '"';
}

inline std::string SpoolLine(const Record& r) {
    std::string o = "{\"t\":";
    JsonEscapeTo(o, r.table);
    o += ",\"m\":\"";
    o += r.conflict == OnConflict::Ignore ? 'i' : r.conflict == OnConflict::Replace ? 'r' : 'a';
    o += "\",\"c\":{";
    for (size_t k = 0; k < r.cols.size(); ++k) {
        if (k) o += ',';
        JsonEscapeTo(o, r.cols[k].first);
        o += ':';
        const Value& v = r.cols[k].second;
        char b[40];
        switch (v.kind) {
        case Value::Int:  snprintf(b, sizeof(b), "%lld", v.i); o += b; break;
        // A trailing ".0" marks a whole-number real as a real on the way back.
        case Value::Real:
            snprintf(b, sizeof(b), "%.17g", v.r);
            o += b;
            if (std::string(b).find_first_of(".eEn") == std::string::npos) o += ".0";
            break;
        case Value::Text: JsonEscapeTo(o, v.s); break;
        default:          o += "null";
        }
    }
    return o + "}}";
}

namespace detail {
inline void SkipWs(const std::string& s, size_t& p) {
    while (p < s.size() && (s[p] == ' ' || s[p] == '\t')) ++p;
}
inline bool ParseString(const std::string& s, size_t& p, std::string& out) {
    SkipWs(s, p);
    if (p >= s.size() || s[p] != '"') return false;
    ++p;
    out.clear();
    while (p < s.size()) {
        char c = s[p++];
        if (c == '"') return true;
        if (c != '\\') { out += c; continue; }
        if (p >= s.size()) return false;
        char e = s[p++];
        switch (e) {
        case '"': out += '"'; break;
        case '\\': out += '\\'; break;
        case '/': out += '/'; break;
        case 'n': out += '\n'; break;
        case 'r': out += '\r'; break;
        case 't': out += '\t'; break;
        case 'u': {
            if (p + 4 > s.size()) return false;
            unsigned v = 0;
            for (int k = 0; k < 4; ++k) {
                char h = s[p++];
                v <<= 4;
                if (h >= '0' && h <= '9') v |= (unsigned)(h - '0');
                else if (h >= 'a' && h <= 'f') v |= (unsigned)(h - 'a' + 10);
                else if (h >= 'A' && h <= 'F') v |= (unsigned)(h - 'A' + 10);
                else return false;
            }
            if (v < 0x80) out += (char)v;
            else return false;   // the writer only escapes control characters
            break;
        }
        default: return false;
        }
    }
    return false;
}
inline bool Expect(const std::string& s, size_t& p, char c) {
    SkipWs(s, p);
    if (p >= s.size() || s[p] != c) return false;
    ++p;
    return true;
}
} // namespace detail

// Reads a SpoolLine back. False for anything malformed (a torn last line
// after a power cut), which the replay skips and counts.
inline bool ParseSpoolLine(const std::string& line, Record& r) {
    using namespace detail;
    r = Record{};
    size_t p = 0;
    std::string k;
    if (!Expect(line, p, '{')) return false;
    if (!ParseString(line, p, k) || k != "t" || !Expect(line, p, ':') || !ParseString(line, p, r.table)) return false;
    if (!Expect(line, p, ',') || !ParseString(line, p, k) || k != "m" || !Expect(line, p, ':')) return false;
    std::string m;
    if (!ParseString(line, p, m) || m.size() != 1) return false;
    r.conflict = m[0] == 'i' ? OnConflict::Ignore : m[0] == 'r' ? OnConflict::Replace : OnConflict::Abort;
    if (!Expect(line, p, ',') || !ParseString(line, p, k) || k != "c" || !Expect(line, p, ':') || !Expect(line, p, '{'))
        return false;
    SkipWs(line, p);
    if (p < line.size() && line[p] == '}') ++p;
    else {
        for (;;) {
            std::string name;
            if (!ParseString(line, p, name) || !Expect(line, p, ':')) return false;
            SkipWs(line, p);
            if (p >= line.size()) return false;
            Value v;
            if (line[p] == '"') {
                std::string sv;
                if (!ParseString(line, p, sv)) return false;
                v = Value::T(sv);
            } else if (line.compare(p, 4, "null") == 0) {
                p += 4;
            } else {
                size_t q = p;
                while (q < line.size() && (std::string("+-0123456789.eE").find(line[q]) != std::string::npos)) ++q;
                if (q == p) return false;
                const std::string num = line.substr(p, q - p);
                p = q;
                if (num.find_first_of(".eE") != std::string::npos) {
                    char* end = nullptr;
                    const double d = std::strtod(num.c_str(), &end);
                    if (!end || *end) return false;
                    v = Value::R(d);
                } else {
                    char* end = nullptr;
                    const long long i = std::strtoll(num.c_str(), &end, 10);
                    if (!end || *end) return false;
                    v = Value::I(i);
                }
            }
            r.cols.emplace_back(name, v);
            if (Expect(line, p, ',')) continue;
            if (Expect(line, p, '}')) break;
            return false;
        }
    }
    if (!Expect(line, p, '}')) return false;
    SkipWs(line, p);
    return p == line.size() && SafeName(r.table);
}

// ── Where the database may live ─────────────────────────────
//
// SQLite's locking is not reliable over a network share, and WAL needs
// shared memory the share cannot give: a database there can corrupt. A
// UNC path (\\server\share or //server/share) is refused, and the records
// spool locally instead. A mapped network drive letter cannot be told
// from a local one without a Windows call; core/TelemetrySqlite.h checks
// GetDriveType for that.
inline bool IsUncPath(const std::string& p) {
    return p.size() >= 2 && ((p[0] == '\\' && p[1] == '\\') || (p[0] == '/' && p[1] == '/'));
}

// ── The sink ────────────────────────────────────────────────
//
// Core code calls Emit(record); main.cpp installs the store's Post. With
// nothing installed (the bench tests, a tool) Emit does nothing, the same
// shape as CoreLog. Never blocks on the disk: Post only queues.

inline std::mutex& SinkMutex() { static std::mutex m; return m; }
inline std::function<void(Record&&)>& SinkFn() { static std::function<void(Record&&)> f; return f; }

inline void InstallSink(std::function<void(Record&&)> fn) {
    std::lock_guard<std::mutex> lk(SinkMutex());
    SinkFn() = std::move(fn);
}
inline void Emit(Record r) {
    std::function<void(Record&&)> f;
    {
        std::lock_guard<std::mutex> lk(SinkMutex());
        f = SinkFn();
    }
    if (f) f(std::move(r));
}

// The session (one launch) every row of this run of the app belongs to,
// set once at start-up; 0 until then.
inline long long& SessionIdRef() { static long long id = 0; return id; }
inline std::string& RigRef() { static std::string rig = "sky"; return rig; }
inline long long SessionId() { return SessionIdRef(); }
inline const std::string& Rig() { return RigRef(); }

// Phase 205.0b: what the app is doing right now, for rows written by core
// code that does not know it (the lock does not know the target's name or
// the seeing). main.cpp sets each part as it learns it; a row builder
// takes a copy. The seeing is the normalised score of the last analysed
// frame, and counts only while it is fresh (kSeeingFreshMs), so a sample
// taken after analysis stopped is not stamped with an old value.
struct Context {
    std::string target;
    double seeing = NAN;          // SeeingMonitor::Normalised, 0..10
    long long seeingUtcMs = 0;
    double exposureMs = NAN;
    double gain = NAN;
};
inline constexpr long long kSeeingFreshMs = 10000;
inline std::mutex& ContextMutex() { static std::mutex m; return m; }
inline Context& ContextRef() { static Context c; return c; }
inline void SetContextTarget(const std::string& target) {
    std::lock_guard<std::mutex> lk(ContextMutex());
    ContextRef().target = target;
}
inline void SetContextSeeing(double seeing, long long tUtcMs) {
    std::lock_guard<std::mutex> lk(ContextMutex());
    ContextRef().seeing = seeing;
    ContextRef().seeingUtcMs = tUtcMs;
}
inline void SetContextCamera(double exposureMs, double gain) {
    std::lock_guard<std::mutex> lk(ContextMutex());
    ContextRef().exposureMs = exposureMs;
    ContextRef().gain = gain;
}
// The context as of nowUtcMs: a stale seeing reads as NAN.
inline Context ContextAt(long long nowUtcMs) {
    std::lock_guard<std::mutex> lk(ContextMutex());
    Context c = ContextRef();
    if (!(c.seeingUtcMs > 0 && nowUtcMs >= c.seeingUtcMs && nowUtcMs - c.seeingUtcMs <= kSeeingFreshMs))
        c.seeing = NAN;
    return c;
}

// ── Builders ────────────────────────────────────────────────

inline Record SessionStart(long long startUtcMs, const std::string& version, const std::string& rig) {
    Record r;
    r.table = "session";
    r.conflict = OnConflict::Replace;
    r.Set("id", Value::I(startUtcMs)).Set("start_utc_ms", Value::I(startUtcMs))
     .Set("version", Value::T(version)).Set("rig", Value::T(rig)).Set("source", Value::T("app"));
    return r;
}

// The end is an UPDATE in spirit; written as its own row kind so the spool
// stays insert-only. TelemetryStore turns it into the UPDATE.
inline Record SessionEnd(long long sessionId, long long endUtcMs) {
    Record r;
    r.table = "session_end";   // pseudo-table, handled by EndSql()
    r.Set("id", Value::I(sessionId)).Set("end_utc_ms", Value::I(endUtcMs));
    return r;
}

// The SQL a record runs as: an INSERT, or for the one pseudo-table its UPDATE.
inline std::string RecordSql(const Record& r) {
    if (r.table == "session_end") {
        long long id = 0, end = 0;
        for (auto& c : r.cols) {
            if (c.first == "id" && c.second.kind == Value::Int) id = c.second.i;
            if (c.first == "end_utc_ms" && c.second.kind == Value::Int) end = c.second.i;
        }
        if (id <= 0 || end <= 0) return "";
        char b[128];
        snprintf(b, sizeof(b), "UPDATE session SET end_utc_ms = %lld WHERE id = %lld;", end, id);
        return b;
    }
    return InsertSql(r);
}

// ── Per-frame rows ──────────────────────────────────────────
//
// A run is up to a few million frames, so they never travel as one record
// each: the run's end posts one "frame_file" record naming its
// _quality.txt (after any WinJUPOS rename), and the writer thread reads it
// and inserts the frames in multi-row statements of kFrameChunk. Reading
// happens off the capture and UI threads, from the fast drive.
inline constexpr size_t kFrameChunk = 1000;

inline Record FrameFile(const std::string& runFile, const std::string& qualityPath) {
    Record r;
    r.table = "frame_file";   // pseudo-table, expanded by the store
    r.Set("run_file", Value::T(runFile)).Set("path", Value::T(qualityPath));
    return r;
}

// The scores of a _quality.txt body: one number per line, '#' comments.
inline std::vector<double> ParseQualityScores(const std::string& text) {
    std::vector<double> v;
    size_t p = 0;
    while (p < text.size()) {
        size_t e = text.find('\n', p);
        if (e == std::string::npos) e = text.size();
        size_t f = p;
        while (f < e && (text[f] == ' ' || text[f] == '\t')) ++f;
        if (f < e && text[f] != '#' && text[f] != '\r') {
            char* end = nullptr;
            const std::string line = text.substr(f, e - f);
            const double d = std::strtod(line.c_str(), &end);
            if (end != line.c_str()) v.push_back(d);
        }
        p = e + 1;
    }
    return v;
}

// INSERT OR REPLACE statements for frames [0, n), kFrameChunk rows each.
inline std::string FrameInsertSql(const std::string& runFile, const std::vector<double>& scores) {
    std::string o;
    const std::string rf = SqlQuote(runFile);
    char b[48];
    for (size_t i = 0; i < scores.size(); i += kFrameChunk) {
        o += "INSERT OR REPLACE INTO frame (run_file, idx, sharpness) VALUES ";
        const size_t end = (std::min)(scores.size(), i + kFrameChunk);
        for (size_t k = i; k < end; ++k) {
            if (k > i) o += ", ";
            snprintf(b, sizeof(b), ", %zu, ", k);
            o += "(" + rf + b + SqlLiteral(Value::R(scores[k])) + ")";
        }
        o += ";\n";
    }
    return o;
}

// The observation record's key = value text, with the site taken out (the
// site never goes into a store that may later be shared: project rule) and
// the '#' header dropped (the same boilerplate on every run).
inline std::string StripSite(const std::string& obsText) {
    std::string o;
    size_t p = 0;
    while (p < obsText.size()) {
        size_t e = obsText.find('\n', p);
        if (e == std::string::npos) e = obsText.size();
        const std::string line = obsText.substr(p, e - p);
        const size_t f = line.find_first_not_of(" \t");
        const bool drop = f == std::string::npos || line[f] == '#' ||
                          line.compare(f, 8, "site_lat") == 0 || line.compare(f, 8, "site_lon") == 0;
        if (!drop) { o += line; if (e < obsText.size()) o += '\n'; }
        p = e + 1;
    }
    return o;
}

inline long long UtcMsNow() {
    using namespace std::chrono;
    return (long long)duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count();
}

} // namespace raduk::core::telemetry

