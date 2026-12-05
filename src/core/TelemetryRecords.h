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
// adds per-frame rows, autofocus sweeps, EAF moves, mount commands and
// pointing events.
// ============================================================

#include "DropLedger.h"
#include "ObservationRecord.h"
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

} // namespace raduk::core::telemetry
