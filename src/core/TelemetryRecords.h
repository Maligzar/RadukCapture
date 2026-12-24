#pragma once
// ============================================================
// TelemetryRecords.h -- phase 196.0: the rows each feature writes
// ============================================================
//
// One builder per kind, from the struct the feature already has, so a
// feature's wiring is one Emit line. Pure; tests/telemetry.cpp checks each.
//
// 196.0 writes what was only ever log text (and so rolled off after 30
// launches): the drop ledger, the hourly seeing tally, the RUNS baseline,
// and the run itself (the observation record, the site taken out). 196.1
// adds per-frame rows (Telemetry.h FrameFile), autofocus sweeps and their
// followups, EAF moves, mount commands, lock events, a once-a-second lock
// sample, pointing events and temperatures.
// ============================================================

#include "DropLedger.h"
#include "FocusHistory.h"
#include "ObservationRecord.h"
#include "PointingRecord.h"
#include "RunsBaseline.h"
#include "SeeingTally.h"
#include "Telemetry.h"

namespace raduk::core::telemetry {

// The recording, from its observation record. Replace: the importer may
// have put the same file in first from its _observation.txt.
inline Record RunRow(const ObservationRecord& o, const std::string& obsText, long long sessionId) {
    Record r;
    r.table = "run";
    r.conflict = OnConflict::Replace;
    auto num = [](double v) { return Value::R(v); };
    r.Set("file", Value::T(o.file))
     .Set("session_id", sessionId > 0 ? Value::I(sessionId) : Value::N())
     .Set("rig", Value::T("sky"))
     .Set("target", Value::T(o.target)).Set("profile", Value::T(o.profile))
     .Set("filter", Value::T(o.filter)).Set("frame_type", Value::T(o.frameType))
     .Set("start_utc_ms", o.startUnix > 0 ? Value::I(o.startUnix * 1000) : Value::N())
     .Set("end_utc_ms", o.endUnix > 0 ? Value::I(o.endUnix * 1000) : Value::N())
     .Set("duration_s", num(o.durationSec))
     .Set("frames", Value::IKnown(o.frames)).Set("frames_dropped", Value::IKnown(o.framesDropped))
     .Set("exposure_ms", num(o.exposureMs)).Set("gain", num(o.gain))
     .Set("width", o.width > 0 ? Value::I(o.width) : Value::N())
     .Set("height", o.height > 0 ? Value::I(o.height) : Value::N())
     .Set("bit_depth", o.bitDepth > 0 ? Value::I(o.bitDepth) : Value::N())
     .Set("focuser_pos", Value::IKnown(o.focuserPos)).Set("focuser_temp_c", num(o.focuserTempC))
     .Set("alt_deg", num(o.altDeg)).Set("az_deg", num(o.azDeg))
     .Set("obs", Value::T(StripSite(obsText)))
     .Set("source", Value::T("app"));
    return r;
}

inline Record DropRow(const std::string& runFile, const std::string& camera, const DropReport& d, long long sessionId) {
    Record r;
    r.table = "drop_ledger";
    r.conflict = OnConflict::Replace;
    auto u = [](uint64_t v) { return Value::I((long long)v); };
    r.Set("run_file", Value::T(runFile))
     .Set("session_id", sessionId > 0 ? Value::I(sessionId) : Value::N())
     .Set("camera", Value::T(camera))
     .Set("frames_written", u(d.framesWritten)).Set("dropped_sdk", u(d.droppedSdk))
     .Set("dropped_buffer", u(d.droppedBuffer)).Set("skipped_by_choice", u(d.skippedByChoice))
     .Set("gaps", d.haveTiming ? u(d.gaps) : Value::N())
     .Set("implied_missing", d.haveTiming ? u(d.impliedMissing) : Value::N())
     .Set("unexplained", d.haveTiming ? u(d.unexplained) : Value::N())
     .Set("median_interval_ms", d.haveTiming ? Value::R(d.medianIntervalMs) : Value::N())
     .Set("effective_fps", d.haveTiming ? Value::R(d.effectiveFps) : Value::N())
     .Set("nominal_fps", d.haveTiming ? Value::R(d.nominalFps) : Value::N())
     .Set("exposure_limited", d.haveTiming ? Value::I(d.exposureLimited ? 1 : 0) : Value::N())
     .Set("source", Value::T("app"));
    return r;
}

inline Record SeeingRow(const SeeingTally::Summary& s, long long tUtcMs, long long periodSec, long long sessionId) {
    Record r;
    r.table = "seeing";
    auto opt = [](double v) { return v >= 0 ? Value::R(v) : Value::N(); };
    r.Set("session_id", sessionId > 0 ? Value::I(sessionId) : Value::N())
     .Set("rig", Value::T("sky")).Set("t_utc_ms", Value::I(tUtcMs))
     .Set("target", Value::T(s.target)).Set("period_s", Value::I(periodSec))
     .Set("measured_median", Value::R(s.median)).Set("measured_best", Value::R(s.best))
     .Set("samples", Value::I((long long)s.samples))
     .Set("forecast_7timer", opt(s.forecast.seeing7Timer))
     .Set("jet200_kmh", opt(s.forecast.jet200Kmh)).Set("jet250_kmh", opt(s.forecast.jet250Kmh))
     .Set("source", Value::T("app"));
    return r;
}

inline Record BaselineRow(const RunsBaseline& b, long long tUtcMs, long long sessionId) {
    Record r;
    r.table = "runs_baseline";
    const RunsSnapshot& s = b.at;
    r.Set("session_id", sessionId > 0 ? Value::I(sessionId) : Value::N())
     .Set("rig", Value::T("sky")).Set("t_utc_ms", Value::I(tUtcMs))
     .Set("target", Value::T(b.target))
     .Set("focus_pos", Value::IKnown(s.focusPos)).Set("sharp_pct", Value::R(s.sharpPct))
     .Set("focuser_temp_c", Value::R(s.focuserTempC)).Set("alt_deg", Value::R(s.altDeg))
     .Set("target_x", s.targetSeen ? Value::R(s.targetX) : Value::N())
     .Set("target_y", s.targetSeen ? Value::R(s.targetY) : Value::N())
     .Set("exposure_ms", Value::R(s.exposureMs)).Set("gain", Value::IKnown(s.gain))
     .Set("source", Value::T("app"));
    return r;
}

inline Value SessionValue(long long sid) { return sid > 0 ? Value::I(sid) : Value::N(); }

// ── 196.1 ───────────────────────────────────────────────────

// A PLANET LOCK / CENTROID stage change or loss. kind: "searching",
// "calibrating", "locked", "off", "lost", "reacquired", "yielded",
// "abandoned".
inline Record LockEventRow(const std::string& kind, const std::string& reason, const std::string& target,
                           long long tUtcMs, long long sessionId) {
    Record r;
    r.table = "lock_event";
    r.Set("session_id", SessionValue(sessionId)).Set("t_utc_ms", Value::I(tUtcMs))
     .Set("kind", Value::T(kind)).Set("reason", reason.empty() ? Value::N() : Value::T(reason))
     .Set("target", target.empty() ? Value::N() : Value::T(target)).Set("source", Value::T("app"));
    return r;
}

// Where the target sat against the frame centre, at most once a second
// while the lock corrects: the lock's error against seeing and exposure.
inline Record TrackSampleRow(const std::string& stage, double cx, double cy, double errXPx, double errYPx,
                             double arcsecPerPx, double altDeg, double azDeg, long long tUtcMs, long long sessionId) {
    Record r;
    r.table = "track_sample";
    const double errAs = (arcsecPerPx > 0) ? std::sqrt(errXPx * errXPx + errYPx * errYPx) * arcsecPerPx : NAN;
    r.Set("session_id", SessionValue(sessionId)).Set("t_utc_ms", Value::I(tUtcMs)).Set("stage", Value::T(stage))
     .Set("cx", Value::R(cx)).Set("cy", Value::R(cy)).Set("err_x_px", Value::R(errXPx)).Set("err_y_px", Value::R(errYPx))
     .Set("err_arcsec", Value::R(errAs)).Set("arcsec_per_px", arcsecPerPx > 0 ? Value::R(arcsecPerPx) : Value::N())
     .Set("alt_deg", Value::R(altDeg)).Set("az_deg", Value::R(azDeg)).Set("source", Value::T("app"));
    return r;
}

// A once-a-second gate for a sample stream (steady ms).
class Every {
public:
    explicit Every(long long periodMs) : m_period(periodMs) {}
    bool Due(long long nowMs) {
        if (m_next != 0 && nowMs < m_next) return false;
        m_next = nowMs + m_period;
        return true;
    }
private:
    long long m_period, m_next = 0;
};

// The pointing_log.csv row as JSON keyed by its header, the site taken
// out: the same shape tools/telemetry_import.py stores, so an imported
// row and the app's own for the same event are one row (UNIQUE t, event,
// target; OR IGNORE).
inline Record PointingRow(const PointingRecord& p, long long sessionId) {
    std::string hdr = PointingCsvHeader(), line = PointingCsvLine(p);
    while (!hdr.empty() && (hdr.back() == '\n' || hdr.back() == '\r')) hdr.pop_back();
    while (!line.empty() && (line.back() == '\n' || line.back() == '\r')) line.pop_back();
    auto split = [](const std::string& s) {
        std::vector<std::string> v; size_t a = 0;
        for (;;) { size_t b = s.find(',', a); v.push_back(s.substr(a, b == std::string::npos ? b : b - a));
                   if (b == std::string::npos) break; a = b + 1; }
        return v;
    };
    const auto h = split(hdr), c = split(line);
    std::vector<std::pair<std::string, std::string>> kv;
    for (size_t i = 0; i < h.size() && i < c.size(); ++i)
        if (h[i] != "lat_deg" && h[i] != "lon_deg") kv.emplace_back(h[i], c[i]);
    std::sort(kv.begin(), kv.end());     // json.dumps(sort_keys=True)
    std::string j = "{";
    for (size_t i = 0; i < kv.size(); ++i) {
        if (i) j += ", ";
        JsonEscapeTo(j, kv[i].first); j += ": "; JsonEscapeTo(j, kv[i].second);
    }
    j += "}";
    const int64_t t = ParseUtcIso(p.utc);
    Record r;
    r.table = "pointing";
    r.conflict = OnConflict::Ignore;
    r.Set("session_id", SessionValue(sessionId)).Set("rig", Value::T("sky"))
     .Set("t_utc_ms", t > 0 ? Value::I((long long)t * 1000) : Value::N())
     .Set("event", Value::T(p.kind)).Set("target", Value::T(p.target)).Set("row", Value::T(j))
     .Set("source", Value::T("app"));
    return r;
}

inline Record FocusSweepRow(const focushist::Sweep& s, const std::string& json, long long sessionId) {
    Record r;
    r.table = "focus_sweep";
    r.conflict = OnConflict::Ignore;
    r.Set("id", Value::T(s.id)).Set("session_id", SessionValue(sessionId)).Set("rig", Value::T("sky"))
     .Set("t_utc_ms", Value::I((long long)s.unixSec * 1000))
     .Set("target", Value::T(s.at.target)).Set("filter", Value::T(s.at.filter))
     .Set("start_pos", Value::I(s.start)).Set("best_pos", Value::I(s.result)).Set("success", Value::I(s.success ? 1 : 0))
     .Set("focuser_temp_c", Value::R(s.at.focuserTempC)).Set("alt_deg", Value::R(s.at.altDeg))
     .Set("seeing", Value::R(s.at.seeing)).Set("json", Value::T(json)).Set("source", Value::T("app"));
    return r;
}

inline Record FocusFollowupRow(const focushist::Followup& f, const std::string& json) {
    Record r;
    r.table = "focus_followup";
    // Phase 198.6: written as it stands at each hand rest ("open") and again
    // when it closes, under the same key: the newest replaces the last.
    r.conflict = OnConflict::Replace;
    const int settled = f.rests.empty() ? f.sweepResult : f.rests.back().pos;
    r.Set("sweep_id", Value::T(f.sweepId)).Set("t_utc_ms", Value::I((long long)f.sweepUnix * 1000))
     .Set("settled_pos", Value::I(settled)).Set("json", Value::T(json)).Set("source", Value::T("app"));
    return r;
}

// One EAF move from command to end. result: "arrived", "short" (stopped
// short of the leg), "device" (the SDK refused), or "refused: <why>" (the
// app's own guard; reached and duration NULL). backlash: the one-sided
// approach's overshoot, leg minus target (0 for a direct move).
inline Record EafMoveRow(int fromPos, int target, int leg, int reached, const std::string& result,
                         long long durationMs, long long tUtcMs, long long sessionId) {
    Record r;
    r.table = "eaf_move";
    r.Set("session_id", SessionValue(sessionId)).Set("t_utc_ms", Value::I(tUtcMs))
     .Set("commanded", Value::I(target)).Set("reached", Value::IKnown(reached))
     .Set("backlash", leg >= 0 ? Value::I((long long)leg - target) : Value::N())
     .Set("duration_ms", Value::IKnown(durationMs)).Set("source", Value::T("app"))
     .Set("from_pos", Value::IKnown(fromPos)).Set("leg", Value::IKnown(leg)).Set("result", Value::T(result));
    return r;
}

// The NexStar commands asked several times a second (positions, alignment,
// slewing, time, version, model, tracking): kept only when they fail or
// take over a second, which is when they matter (2026-11-07: the timeouts
// nobody could see). Every other command -- GoTo, sync, slew, stop,
// tracking mode -- is always kept.
inline bool IsNexStarPoll(char c) {
    switch (c) { case 'e': case 'E': case 'z': case 'Z': case 'L': case 'J': case 't':
                 case 'V': case 'm': case 'w': case 'h': return true;
                 default: return false; }
}
inline bool ShouldRecordMountCmd(const char* cmd, int len, bool ok, double latencyMs) {
    if (!cmd || len <= 0) return false;
    if (!IsNexStarPoll(cmd[0])) return true;
    return !ok || latencyMs > 1000.0;
}
// The command letter, then its bytes in hex; the reply as text with
// unprintables in hex.
inline std::string CmdText(const char* p, int len, bool skipFirst) {
    std::string o;
    char b[8];
    for (int i = skipFirst ? 1 : 0; i < len; ++i) {
        const unsigned char c = (unsigned char)p[i];
        if (!skipFirst && c >= 0x20 && c < 0x7f) o += (char)c;
        else { snprintf(b, sizeof(b), "%02x", c); if (!o.empty() && skipFirst) o += ' '; o += b; }
    }
    return o;
}
inline Record MountCmdRow(const char* cmd, int cmdLen, const char* resp, int respLen, bool ok,
                          double latencyMs, long long tUtcMs, long long sessionId) {
    Record r;
    r.table = "mount_cmd";
    const unsigned char c0 = cmdLen > 0 ? (unsigned char)cmd[0] : 0;
    char first[8];
    if (c0 >= 0x20 && c0 < 0x7f) { first[0] = (char)c0; first[1] = 0; }
    else snprintf(first, sizeof(first), "%02x", c0);
    r.Set("session_id", SessionValue(sessionId)).Set("t_utc_ms", Value::I(tUtcMs))
     .Set("command", Value::T(first)).Set("args", cmdLen > 1 ? Value::T(CmdText(cmd, cmdLen, true)) : Value::N())
     .Set("response", resp && respLen > 0 ? Value::T(CmdText(resp, respLen, false)) : Value::N())
     .Set("latency_ms", Value::R(latencyMs)).Set("timed_out", Value::I(ok ? 0 : 1)).Set("source", Value::T("app"));
    return r;
}

// sensor: "focuser", "camera"; phase 174.4: "area_air", "area_dew_point"
// (source: the weather source, "internal" or "leoben"). A temperature
// plugged in later is one more name ("dew_controller_air", source the
// device), so nothing about the table changes for it.
inline Record TemperatureRow(const std::string& sensor, double celsius, long long tUtcMs, long long sessionId,
                             const std::string& source = "app") {
    Record r;
    r.table = "temperature";
    r.Set("session_id", SessionValue(sessionId)).Set("t_utc_ms", Value::I(tUtcMs))
     .Set("sensor", Value::T(sensor)).Set("celsius", Value::R(celsius)).Set("source", Value::T(source));
    return r;
}

// Phase 174.4: anything else measured over the night that focus is read
// against, one value a row: "humidity_pct", "cloud_pct", "wind_ms" (from
// the weather source) and "focuser_pos" (steps, from the app). A new
// quantity is a new name, not a new table.
inline Record EnvSampleRow(const std::string& quantity, double value, const std::string& unit,
                           long long tUtcMs, long long sessionId, const std::string& source) {
    Record r;
    r.table = "env_sample";
    r.Set("session_id", SessionValue(sessionId)).Set("t_utc_ms", Value::I(tUtcMs))
     .Set("quantity", Value::T(quantity)).Set("value", Value::R(value))
     .Set("unit", Value::T(unit)).Set("source", Value::T(source));
    return r;
}

// ── 205.0b ──────────────────────────────────────────────────

// What was true while the lock sampled its error, for the rig model to
// read the error against: env_sample rows beside each track_sample (same
// session, same t_utc_ms), so no schema change. Quantities:
//   lock_seeing       score 0..10, every sample while the seeing is fresh
//   lock_exposure_ms  ms   } on a change, and once a minute so a window
//   lock_gain         gain }   of the night always has a value near it
//   lock_app_driving  0/1  } (1: this app drives the axes; 0: the hand
//                            control tracks)
// The target is lock_event.target, filled from the same Context.
class LockContextSampler {
public:
    static constexpr long long kRepeatMs = 60000;
    std::vector<Record> Take(const Context& c, int appDriving, long long tUtcMs, long long sessionId) {
        std::vector<Record> out;
        auto row = [&](const char* q, double v, const char* unit) {
            out.push_back(EnvSampleRow(q, v, unit, tUtcMs, sessionId, "app"));
        };
        if (std::isfinite(c.seeing)) row("lock_seeing", c.seeing, "score");
        const bool repeat = m_lastRepeat == 0 || tUtcMs - m_lastRepeat >= kRepeatMs || tUtcMs < m_lastRepeat;
        bool any = false;
        if (c.exposureMs > 0 && (repeat || c.exposureMs != m_exposure)) { row("lock_exposure_ms", c.exposureMs, "ms"); m_exposure = c.exposureMs; any = true; }
        if (c.gain >= 0 && (repeat || c.gain != m_gain))                { row("lock_gain", c.gain, "gain");            m_gain = c.gain; any = true; }
        if (appDriving >= 0 && (repeat || appDriving != m_driving))     { row("lock_app_driving", appDriving ? 1.0 : 0.0, "0/1"); m_driving = appDriving; any = true; }
        if (repeat && any) m_lastRepeat = tUtcMs;
        return out;
    }
private:
    double m_exposure = NAN, m_gain = NAN;
    int m_driving = -1;
    long long m_lastRepeat = 0;
};

// ── 198.3 ───────────────────────────────────────────────────
// REFINE's probes and every REFINE / keeper decision, with why. Plain
// structs so this header needs nothing from the routine; main.cpp fills
// them from AutofocusRoutine::LastRefine() / LastKeep() and the sweep's
// conditions. refineId is the focus_sweep row's id.

struct FocusPointIn {
    std::string refineId, target;
    int pos = 0, offset = 0, dir = 0;
    double exposureMs = NAN, gain = NAN, peak = NAN;
    double score = NAN, spread = NAN, snr = NAN, weight = NAN;
    int frames = 0, spikes = 0; bool kept = false; std::string why;
};
inline Record FocusPointRow(const FocusPointIn& p, long long tUtcMs, long long sessionId) {
    Record r;
    r.table = "focus_point";
    r.Set("session_id", SessionValue(sessionId)).Set("t_utc_ms", Value::I(tUtcMs))
     .Set("refine_id", Value::T(p.refineId)).Set("target", p.target.empty() ? Value::N() : Value::T(p.target))
     .Set("pos", Value::I(p.pos)).Set("offset_steps", Value::I(p.offset)).Set("direction", Value::I(p.dir))
     .Set("exposure_ms", Value::R(p.exposureMs)).Set("gain", Value::R(p.gain)).Set("peak", Value::R(p.peak))
     .Set("score", Value::R(p.score)).Set("spread", Value::R(p.spread)).Set("snr", Value::R(p.snr))
     .Set("weight", Value::R(p.weight)).Set("frames", Value::I(p.frames)).Set("spikes", Value::I(p.spikes))
     .Set("kept", Value::I(p.kept ? 1 : 0)).Set("why", p.why.empty() ? Value::N() : Value::T(p.why))
     .Set("source", Value::T("app"));
    return r;
}

// kind: "refine" (an AUTO FOCUS REFINE) or "keep" (the in-run keeper).
// predicted / applied / variance are the keeper's offset from the RUNS
// baseline (steps, steps, steps^2); fit_pos minus baseline_pos is what the
// image said, beside what the temperature model predicted.
struct FocusDecisionIn {
    std::string refineId, target, kind;
    int posBefore = 0, posAfter = 0, baselinePos = -1, zoneSteps = 0; std::string zoneSource;
    double fitPos = NAN, fitSigma = NAN, focuserTempC = NAN, cameraTempC = NAN;
    double predicted = NAN, applied = NAN, variance = NAN, scoreRatio = NAN, peakRatio = NAN;
    double exposureMs = NAN, gain = NAN;
    std::string decision, why;
};
inline Record FocusDecisionRow(const FocusDecisionIn& d, long long tUtcMs, long long sessionId) {
    Record r;
    r.table = "focus_decision";
    r.Set("session_id", SessionValue(sessionId)).Set("t_utc_ms", Value::I(tUtcMs))
     .Set("refine_id", Value::T(d.refineId)).Set("target", d.target.empty() ? Value::N() : Value::T(d.target))
     .Set("kind", Value::T(d.kind)).Set("pos_before", Value::I(d.posBefore)).Set("pos_after", Value::I(d.posAfter))
     .Set("baseline_pos", Value::IKnown(d.baselinePos)).Set("zone_steps", Value::I(d.zoneSteps))
     .Set("zone_source", d.zoneSource.empty() ? Value::N() : Value::T(d.zoneSource))
     .Set("fit_pos", Value::R(d.fitPos)).Set("fit_sigma", Value::R(d.fitSigma))
     .Set("focuser_temp_c", Value::R(d.focuserTempC)).Set("camera_temp_c", Value::R(d.cameraTempC))
     .Set("predicted", Value::R(d.predicted)).Set("applied", Value::R(d.applied)).Set("variance", Value::R(d.variance))
     .Set("score_ratio", Value::R(d.scoreRatio)).Set("peak_ratio", Value::R(d.peakRatio))
     .Set("exposure_ms", Value::R(d.exposureMs)).Set("gain", Value::R(d.gain))
     .Set("decision", Value::T(d.decision)).Set("why", d.why.empty() ? Value::N() : Value::T(d.why))
     .Set("source", Value::T("app"));
    return r;
}

// 199.1: one move of the mount after alignment, or a HOME event. The
// owner, 2026-12-12: "log each step after alignment so we know exactly
// where to return." Azimuths are the HOME count's (core/MountHome.h):
// unwrapped, so a row's to_az minus home_az is the turn HOME would undo,
// and the rows in order replay every turn since home was set. frame says
// whose degrees they are ("encoder": the motor controllers', "altaz": the
// hand control's). kind: "move" (cause: what the app commanded, NULL for
// the hand control), "tracking" (creep, every half degree), "home_set",
// "home_dropped", "home_start", "home_end" (detail: the result).
struct MountMoveIn {
    std::string kind, cause, frame;
    long long startUtcMs = -1;
    double fromAz = NAN, fromAlt = NAN, toAz = NAN, toAlt = NAN;
    double homeAz = NAN, homeAlt = NAN; std::string homeSource;
    double hcAlt = NAN, hcAz = NAN;
    std::string detail;
};
inline Record MountMoveRow(const MountMoveIn& m, long long tUtcMs, long long sessionId) {
    auto text = [](const std::string& s) { return s.empty() ? Value::N() : Value::T(s); };
    Record r;
    r.table = "mount_move";
    r.Set("session_id", SessionValue(sessionId)).Set("t_utc_ms", Value::I(tUtcMs))
     .Set("kind", Value::T(m.kind)).Set("cause", text(m.cause)).Set("frame", text(m.frame))
     .Set("start_utc_ms", Value::IKnown(m.startUtcMs))
     .Set("from_az", Value::R(m.fromAz)).Set("from_alt", Value::R(m.fromAlt))
     .Set("to_az", Value::R(m.toAz)).Set("to_alt", Value::R(m.toAlt))
     .Set("home_az", Value::R(m.homeAz)).Set("home_alt", Value::R(m.homeAlt)).Set("home_source", text(m.homeSource))
     .Set("hc_alt", Value::R(m.hcAlt)).Set("hc_az", Value::R(m.hcAz))
     .Set("detail", text(m.detail)).Set("source", Value::T("app"));
    return r;
}

// The owner, 2026-12-19: every ALIGN stamps a point. One row per ALIGN,
// plate solve, centred lock and point along a held lock, with what the
// pointing model made of it. Kept forever, also when the model is cleared
// or off (rig.ini AltAzModel=0, where an ALIGN syncs the hand control and
// the row says so), so a night's points can be fitted again later.
//   kind:    align, solve, lock, track
//   mode:    model (AltAzModel=1) or sync (AltAzModel=0)
//   outcome: added, replaced (within a degree of an older point), refused
//            (over 10 degrees off: the wrong target), restarted (the
//            loaded points did not agree; archived, the model starts from
//            this one), synced, sync_refused
//   frame:   "counts" when frame_alt/az are phase 201's motor-count
//            position (unchanged by a sync), "hc" when the hand control's
//            own reading stood in, empty when neither was known.
struct AlignPointIn {
    std::string target, kind, mode, outcome;
    double raJ2000H = NAN, decJ2000 = NAN;
    double trueAlt = NAN, trueAz = NAN;
    double hcAlt = NAN, hcAz = NAN;
    std::string frame;
    double frameAlt = NAN, frameAz = NAN;
    double checkMissArcmin = NAN;   // the loaded points' miss at this point, when it was checked
    int modelPoints = -1, modelTerms = -1;
    double modelRmsArcmin = NAN;
    std::string detail;
};
inline Record AlignPointRow(const AlignPointIn& a, long long tUtcMs, long long sessionId) {
    auto text = [](const std::string& s) { return s.empty() ? Value::N() : Value::T(s); };
    const double D = 3.14159265358979323846 / 180.0;
    double offAlt = NAN, offAz = NAN, sep = NAN;
    if (std::isfinite(a.trueAlt) && std::isfinite(a.hcAlt) && std::isfinite(a.trueAz) && std::isfinite(a.hcAz)) {
        double dAz = std::fmod(a.trueAz - a.hcAz, 360.0);
        if (dAz > 180.0) dAz -= 360.0; else if (dAz < -180.0) dAz += 360.0;
        offAlt = (a.trueAlt - a.hcAlt) * 60.0;
        offAz  = dAz * std::cos(a.trueAlt * D) * 60.0;   // on the sky
        sep = std::sqrt(offAlt * offAlt + offAz * offAz);
    }
    Record r;
    r.table = "align_point";
    r.Set("session_id", SessionValue(sessionId)).Set("t_utc_ms", Value::I(tUtcMs))
     .Set("target", text(a.target)).Set("kind", Value::T(a.kind)).Set("mode", Value::T(a.mode))
     .Set("outcome", Value::T(a.outcome))
     .Set("ra_j2000_h", Value::R(a.raJ2000H)).Set("dec_j2000", Value::R(a.decJ2000))
     .Set("true_alt", Value::R(a.trueAlt)).Set("true_az", Value::R(a.trueAz))
     .Set("hc_alt", Value::R(a.hcAlt)).Set("hc_az", Value::R(a.hcAz))
     .Set("frame", text(a.frame)).Set("frame_alt", Value::R(a.frameAlt)).Set("frame_az", Value::R(a.frameAz))
     .Set("off_alt_arcmin", Value::R(offAlt)).Set("off_az_arcmin", Value::R(offAz)).Set("sep_arcmin", Value::R(sep))
     .Set("check_miss_arcmin", Value::R(a.checkMissArcmin))
     .Set("model_points", a.modelPoints < 0 ? Value::N() : Value::I(a.modelPoints))
     .Set("model_terms", a.modelTerms < 0 ? Value::N() : Value::I(a.modelTerms))
     .Set("model_rms_arcmin", Value::R(a.modelRmsArcmin))
     .Set("detail", text(a.detail)).Set("source", Value::T("app"));
    return r;
}

} // namespace raduk::core::telemetry
