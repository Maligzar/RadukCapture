#pragma once
// ============================================================
//  RigCheck -- phase 200.0: the gear itself, with no sky
//
//  The owner (2026-12-12): he watched tests\run-tests.ps1 say it was
//  testing autofocus and the EAF while nothing at the scope moved, and
//  asked for those tests on the actual hardware. They are bench tests on
//  simulated devices by design (tests/README.md), and the SKY SELF-TEST
//  (phase 195) that does drive the real gear needs a target, the dark
//  window and an aligned mount. RIG CHECK is the fourth mode of that same
//  window: the camera, the EAF and the mount, each driven through the
//  app's own path, indoors or in daylight, with a person at the scope.
//
//  The owner's five choices (2026-12-12, "Build with these"):
//    1. a mode in the Sky self-test window, not a second button;
//    2. the mount moves in short slow jogs (at most 1.5 s each, at most
//       2 degrees from where it started on either axis, and none while
//       the cable wrap is over its limit); HOME and park stay out;
//    3. STOP halts every device where it is; a test that ends by passing
//       or failing puts each device back where it started, a STOP does not;
//    4. the camera unplug test stays out;
//    5. a rig check writes its own results file only: it is not sky
//       evidence and opens no pull request.
//  And before the first move, ARM: the person says they are at the scope.
//  An arm lasts ten minutes and ends with every run.
//
//  This file is the pure half: which bench suite stands for what (the
//  sort of all 227), the moves' envelope, the arm, the catalog and the
//  results. app/RigCheckController.h carries the checks out through hooks,
//  so the same steps run headless in tests/rig_check.cpp against a
//  simulated rig, on the emulator build (the dry run), and on the gear.
//
//  Pure: no Windows. tests/rig_check.cpp.
// ============================================================

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace raduk::core::rigcheck {

// ── The sort of the bench suites ─────────────────────────────
//
// What each suite in tests\run-tests.ps1 exercises, and so what a run on
// the gear can and cannot say about it:
//   Logic     arithmetic, parsing, files, text and layout: nothing on the
//             gear would test it better, so it stays on the bench
//   Rig       a device path that has a form with no sky
//   Sky       a device path that needs a target (the self-test's groups)
//   Fault     an injected failure: run live only where a safe form exists
//   Emulator  a test of the simulator itself, meaningless on the gear
enum class Kind { Logic, Rig, Sky, Fault, Emulator };

inline const char* KindText(Kind k) {
    switch (k) {
        case Kind::Logic:    return "logic";
        case Kind::Rig:      return "rig";
        case Kind::Sky:      return "sky";
        case Kind::Fault:    return "fault";
        case Kind::Emulator: return "emulator";
    }
    return "?";
}

struct Suite {
    const char* name;
    Kind        kind;
    const char* live;   // the rig check that stands for it on the gear, or "" none
    const char* note;   // why, when live is empty or the form differs
};

// Every suite the gate builds that is not Logic. A suite missing from this
// table is Logic; tests/rig_check.cpp checks the table against
// run-tests.ps1's list so a new device suite cannot slip in as logic.
inline const std::vector<Suite>& Classified() {
    static const std::vector<Suite> s = {
        // The mount, with no sky.
        {"slew_variable",      Kind::Rig, "rig-mount", "the jogs drive the axis at a set rate, variable where the mount has it"},
        {"mount_jog",          Kind::Rig, "rig-mount", "four jogs, each axis each way, read back"},
        {"emulator_nexstar",   Kind::Rig, "rig-mount", "the mount answers: version, positions, tracking mode"},
        {"hand_control_check", Kind::Rig, "rig-mount", "the hand control's clock and site warning, recorded"},
        {"ascom_driver_choice",Kind::Rig, "rig-mount", "which connection answered, recorded"},
        {"mount_home",         Kind::Rig, "",          "HOME stays out of a rig check (the owner's choice 2)"},
        {"home_controller",    Kind::Rig, "",          "HOME stays out of a rig check (the owner's choice 2)"},
        {"park_controller",    Kind::Rig, "",          "park stays out of a rig check (the owner's choice 2)"},
        {"sun_guard",          Kind::Rig, "",          "the guard refuses a GoTo, and a GoTo needs an aligned mount: the sky self-test"},
        // The EAF.
        {"focus_hand_step",    Kind::Rig, "rig-eaf",   "moves across the backlash, each read back"},
        {"hand_step",          Kind::Rig, "rig-eaf",   "a move past the travel guard is refused before it is sent"},
        {"focus_replace",      Kind::Rig, "rig-eaf",   "a move sent while moving replaces the one in flight"},
        {"focuser_trust",      Kind::Rig, "rig-eaf",   "the kept position is trusted, recorded"},
        {"device_interfaces",  Kind::Rig, "rig-eaf",   "the EAF and the camera answer through their interfaces"},
        // The camera.
        {"camera_controls",    Kind::Rig, "rig-camera", "exposure and gain set and read back"},
        {"device_identity",    Kind::Rig, "rig-camera", "the camera's model, firmware and serial"},
        {"acquire_frame",      Kind::Rig, "rig-camera", "the box goes to a third and back, frames at each size"},
        {"capture_thread_submit", Kind::Rig, "rig-camera", "a 10 s recording off the capture thread"},
        {"capture_writer",     Kind::Rig, "rig-camera", "the 10 s recording's file"},
        {"rec_timer",          Kind::Rig, "rig-camera", "the 10 s recording stops at its length"},
        {"throughput_test",    Kind::Rig, "rig-camera", "the 10 s recording's drop ledger"},
        {"usb_telemetry",      Kind::Rig, "",           "not in rig check v1: the USB panel already shows the live devices"},
        {"capture_header_live",Kind::Rig, "",           "not in rig check v1: needs a FITS recording, the 10 s one is in the current format"},
        {"fits_writer",        Kind::Rig, "",           "not in rig check v1: needs a FITS recording, the 10 s one is in the current format"},
        {"app_headless",       Kind::Rig, "",           "the app core itself is what runs a rig check; nothing separate to run"},
        {"dark_plan",          Kind::Rig, "",           "not in rig check v1: RUN DARKS is its own button, run with the camera capped"},
        // Needs a target: the sky self-test's ground.
        {"af_controller",      Kind::Sky, "", "autofocus needs a target"},
        {"focus_trim",         Kind::Sky, "", "autofocus needs a target"},
        {"af_exposure_window", Kind::Sky, "", "autofocus needs a target"},
        {"af_sample_window",   Kind::Sky, "", "autofocus needs a target"},
        {"af_overshoot",       Kind::Sky, "", "autofocus needs a target"},
        {"focus_refine_routine", Kind::Sky, "", "autofocus needs a target"},
        {"focus_approach_routine", Kind::Sky, "", "autofocus needs a target"},
        {"af_fine_pass",       Kind::Sky, "", "autofocus needs a target"},
        {"autofocus_saturn",   Kind::Sky, "", "autofocus needs a target"},
        {"af_fine_fit",        Kind::Sky, "", "autofocus needs a target"},
        {"focus_calibration",  Kind::Sky, "", "autofocus needs a target"},
        {"tracking_emulator",  Kind::Sky, "", "tracking needs a target"},
        {"tracking_transit",   Kind::Sky, "", "tracking needs a target"},
        {"tracking_alt_lag",   Kind::Sky, "", "tracking needs a target"},
        {"tracking_az_lag",    Kind::Sky, "", "tracking needs a target"},
        {"rate_guide",         Kind::Sky, "", "guiding needs a target"},
        {"locate_search",      Kind::Sky, "", "the search needs a target"},
        {"lunar_framing",      Kind::Sky, "", "the Moon"},
        {"mosaic_run",         Kind::Sky, "", "the Moon"},
        {"moon_map_run",       Kind::Sky, "", "the Moon"},
        {"night_plan",         Kind::Sky, "", "a night of targets"},
        {"rec_controller",     Kind::Sky, "", "recording on a target"},
        {"autorun_controller", Kind::Sky, "", "Autorun on a target"},
        {"autorun",            Kind::Sky, "", "Autorun on a target"},
        {"runs_wait",          Kind::Sky, "", "RUNS waits on the seeing"},
        {"sky_run_controller", Kind::Sky, "", "the sky self-test itself"},
        {"seeing_monitor",     Kind::Sky, "", "the seeing needs a target"},
        // Injected failures.
        {"focuser_safety",     Kind::Fault, "rig-eaf",   "safe form: the move past the guard must be refused, nothing moves"},
        {"slew_watch",         Kind::Fault, "rig-mount", "safe form: a jog that does not move the axis is caught at its time limit"},
        {"camera_replug",      Kind::Fault, "",          "the unplug test stays out (the owner's choice 4)"},
        {"capture_write_fail", Kind::Fault, "",          "not in rig check v1: a safe form (a folder that refuses writes) is possible"},
        {"emu_fault",          Kind::Fault, "",          "injects device faults the real gear cannot be told to have"},
        {"fault_injection",    Kind::Fault, "",          "injects device faults the real gear cannot be told to have"},
        {"goto_miss",          Kind::Fault, "",          "a missed GoTo needs a target"},
        {"handback_watch",     Kind::Fault, "",          "a hand-back drift needs tracking on a target"},
        // The simulator's own tests.
        {"emulator_target_size", Kind::Emulator, "", "tests the simulated sky"},
        {"emulator_star_psf",    Kind::Emulator, "", "tests the simulated sky"},
        {"emulator_targets",     Kind::Emulator, "", "tests the simulated sky"},
    };
    return s;
}

inline const Suite* FindSuite(const std::string& name) {
    for (const auto& s : Classified()) if (name == s.name) return &s;
    return nullptr;
}

inline Kind KindOf(const std::string& name) {
    const Suite* s = FindSuite(name);
    return s ? s->kind : Kind::Logic;
}

// The bench suites a rig check stands for on the gear.
inline std::vector<std::string> SuitesFor(const std::string& group) {
    std::vector<std::string> v;
    for (const auto& s : Classified()) if (group == s.live) v.push_back(s.name);
    return v;
}

struct Counts { int logic = 0, rig = 0, sky = 0, fault = 0, emulator = 0, live = 0; int Total() const { return logic + rig + sky + fault + emulator; } };

// The sort, over the gate's list of suite names.
inline Counts Count(const std::vector<std::string>& gateSuites) {
    Counts c;
    for (const auto& n : gateSuites) {
        const Suite* s = FindSuite(n);
        switch (s ? s->kind : Kind::Logic) {
            case Kind::Logic:    c.logic++; break;
            case Kind::Rig:      c.rig++; break;
            case Kind::Sky:      c.sky++; break;
            case Kind::Fault:    c.fault++; break;
            case Kind::Emulator: c.emulator++; break;
        }
        if (s && s->live[0]) c.live++;
    }
    return c;
}

// The gate's size when this was written. tests/rig_check.cpp reads
// tests/run-tests.ps1 and fails when it no longer matches, so a new suite
// is sorted (added to Classified, or counted as logic here) on the day it
// lands.
constexpr int kBenchSuites = 298;   // 227 sorted on 2026-12-12, rig_check itself, mount_stop_all, pointing_drift, focus_preset and build_freshness (logic); mount_link, af_run, lunar_footprint, af_monte_carlo and capture_recovery (logic, 2026-12-13); af_fine_fit (sky, 2026-12-13); focus_hud, ser_delete_view, disc_focal_length and focal_length_calibration (logic, 2026-12-14); focus_approach (logic) and focus_approach_routine (sky, 2026-12-14); stack_harness (logic, 2026-12-14); pixel_samples (logic, 2026-12-15); retro_save (logic, 2026-12-15); avi_format, avi_writer and tiff_writer (logic, 2026-12-16); thermal_feed (logic, 2026-12-16); collimation_coach (logic, 2026-12-16); seeing_run (logic, 2026-12-16); transit_desk (logic, 2026-12-16); alignment_filter (logic, 2026-12-19); sky_map_orientation (logic, 2026-12-19); fast_alt_band (logic, 2026-12-19); flight_feed (logic, 2026-12-19); rig_model and rig_model_view (logic, 2026-12-19); database_vault and database_vault_sqlite (logic, 2026-12-19); view_layout (logic, 2026-12-19); cache_guard (logic, 2026-12-20); telemetry_deck (logic, 2026-12-20); chase (logic, 2026-12-20); align_bodies (logic, 2026-12-19); slew_frame (logic, 2026-12-20); alt_catchup (logic) and tracking_alt_lag (sky, 2026-12-20); focus_walk (logic, 2026-12-20); object_facts (logic, 2026-12-20); solve_frame and solve_shot (logic, 2026-12-20); tracking_moon (logic, 2026-12-20); moon_register and moon_anchor (logic, 2026-12-20); sky_scene (logic, 2026-12-20); report_outbox (logic, 2026-12-23); storage_view (logic, 2026-12-23); dew_heater (logic, 2026-12-23); probe_centre (logic, 2026-12-23); centred_band (logic, 2026-12-24); tracking_az_lag (sky, 2026-12-24); mount_reopen (logic, 2026-12-24); alt_approach (logic, 2026-12-24); rec_checklist (logic, 2026-12-24); target_profile (logic, 2026-12-24); eaf_bluetooth (logic, 2026-12-24); data_age (logic, 2026-12-25); frame_sink_budget (logic, 2026-12-25); ready_recheck (logic, 2026-12-25); grs_data (logic, 2026-12-25); mount_pos_feed (logic, 2026-12-25); track_limits (logic, 2026-12-25); app_shell (logic, 2026-12-25); flight_watch (logic, 2026-12-26); aircraft_run (logic, 2026-12-26)

// The sort the app reports without reading the gate's list: every suite
// not in Classified is logic.
inline Counts BenchSort() {
    Counts c;
    int classified = 0;
    for (const auto& s : Classified()) {
        classified++;
        switch (s.kind) {
            case Kind::Rig:      c.rig++; break;
            case Kind::Sky:      c.sky++; break;
            case Kind::Fault:    c.fault++; break;
            case Kind::Emulator: c.emulator++; break;
            default:             c.logic++; break;
        }
        if (s.live[0]) c.live++;
    }
    c.logic += kBenchSuites - classified;
    return c;
}

// ── The envelope: how far anything may move ──────────────────

// UNVERIFIED(item 86): jog length, the cap, the move, stop and return tolerances and the EAF span, on the real gear
struct Envelope {
    // The mount (the owner's choice 2).
    int    jogPreset   = 6;      // 32x sidereal, about 0.13 deg/s (JogRateArcsecPerSec)
    double jogSec      = 1.5;    // each jog's length; about 0.2 degrees
    double axisCapDeg  = 2.0;    // never further than this from the start, either axis
    double minMoveDeg  = 0.05;   // a jog that moved less did not move
    double stopDriftDeg = 0.03;  // after a stop, the axis holds within this
    double returnTolDeg = 0.15;  // back at the start within this
    double settleSec   = 1.5;    // after a stop, before a reading counts
    double readLimitSec = 5;     // no fresh position this long: the mount is not answering
    // The EAF.
    int    eafSpan     = 200;    // steps either side of the start
    int    eafTolSteps = 2;      // a landing within this
    double eafStartSec = 3;      // a move that has not started by now was dropped
    double eafMoveLimitSec = 60;
    int    eafPastGuard = 500;   // the refused move: this far beyond the guard
    // The camera.
    double camSettleSec = 2;     // after a change, before reading it back
    double recordSec   = 10;
    double recordGraceSec = 30;
    // The arm.
    double armSec      = 600;    // ten minutes
};

// The signed shortest azimuth difference b - a, in degrees, -180..180.
inline double AzDelta(double a, double b) {
    double d = std::fmod(b - a, 360.0);
    if (d > 180) d -= 360;
    if (d < -180) d += 360;
    return d;
}

// How far the mount is from where the check started, on each axis.
struct Offset { double az = 0, alt = 0; double Worst() const { return std::max(std::fabs(az), std::fabs(alt)); } };
inline Offset OffsetFrom(double az0, double alt0, double az, double alt) {
    return {AzDelta(az0, az), alt - alt0};
}

// Whether a jog may start: the axis's offset now plus the most the jog
// could add (its rate times its length, and half again for a late stop)
// stays inside the cap. axis 0 azimuth, 1 altitude.
inline bool JogFits(const Envelope& e, const Offset& now, int axis, int dir, double degPerSec, std::string* why = nullptr) {
    const double reach = degPerSec * e.jogSec * 1.5;
    const double cur = axis == 0 ? now.az : now.alt;
    const double after = cur + (dir > 0 ? reach : -reach);
    if (std::fabs(after) > e.axisCapDeg) {
        if (why) {
            char b[160];
            std::snprintf(b, sizeof b, "the jog could reach %.2f deg from the start on the %s axis, past the %.1f deg cap",
                          std::fabs(after), axis == 0 ? "azimuth" : "altitude", e.axisCapDeg);
            *why = b;
        }
        return false;
    }
    return true;
}

// The EAF's five landings around the start, inside [0, max]: the span
// shrinks to fit when the start is near an end. Empty when even 20 steps
// will not fit (the guard is too narrow to test moves in).
inline std::vector<int> EafTargets(int start, int maxPos, int span) {
    if (maxPos > 0) {
        const int room = std::min(start, maxPos - start);
        span = std::min(span, room);
    } else {
        span = std::min(span, start);
    }
    if (span < 20) return {};
    return {start + span, start - span, start + span / 2, start - span / 2, start};
}

// ── The arm ──────────────────────────────────────────────────

class Arm {
public:
    void Set(double now) { m_at = now; }
    void Clear() { m_at = -1; }
    bool Armed(double now, double limitSec) const { return m_at >= 0 && now - m_at <= limitSec; }
    double LeftSec(double now, double limitSec) const { return Armed(now, limitSec) ? limitSec - (now - m_at) : 0; }
private:
    double m_at = -1;
};

// ── The checks ───────────────────────────────────────────────

enum Device : unsigned { kCamera = 1, kFocuser = 2, kMount = 4 };

struct Test {
    const char* id;
    const char* title;
    unsigned    devices;
    int         budgetSec;
};

// In the order a run takes them: the camera moves nothing, then the EAF,
// then the mount, so the parts that move start only once the rest works.
inline const std::vector<Test>& Catalog() {
    static const std::vector<Test> c = {
        {"rig-camera", "Camera: identity, exposure and gain, box change, a 10 s recording", kCamera, 120},
        {"rig-eaf",    "EAF: five moves across the backlash, a replaced move, the travel guard", kFocuser, 300},
        {"rig-mount",  "Mount: four short jogs, a stop that holds, back to the start", kMount, 180},
    };
    return c;
}

inline const Test* FindTest(const std::string& id) {
    for (const auto& t : Catalog()) if (id == t.id) return &t;
    return nullptr;
}

enum class Status { Pending, Running, Passed, Failed, NotAvailable, NotReached, Stopped };

inline const char* StatusText(Status s) {
    switch (s) {
        case Status::Pending:      return "pending";
        case Status::Running:      return "running";
        case Status::Passed:       return "passed";
        case Status::Failed:       return "failed";
        case Status::NotAvailable: return "not-available";
        case Status::NotReached:   return "not-reached";
        case Status::Stopped:      return "stopped";
    }
    return "?";
}

// One device reading, with what it should have been when there is a
// criterion (hasExpected), and the check it belongs to.
struct Reading {
    std::string check, what;
    double value = 0, expected = 0;
    bool hasExpected = false;
    std::string unit;
};

struct CheckResult { std::string name; Status status = Status::Pending; std::string detail; };

struct Entry {
    std::string id;
    Status status = Status::Pending;
    std::string detail;
    double startSec = 0, endSec = 0;
    std::vector<CheckResult> checks;
    std::vector<Reading> readings;
    std::string returned;   // where the devices were left: "start", "where it stopped", ""
};

// ── The results file ─────────────────────────────────────────

inline std::string Json(const std::string& s) {
    std::string o = "\"";
    for (char c : s) {
        if (c == '"' || c == '\\') { o += '\\'; o += c; }
        else if (c == '\n') o += "\\n";
        else if ((unsigned char)c < 0x20) o += ' ';
        else o += c;
    }
    return o + "\"";
}
inline std::string Num(double v) {
    if (!std::isfinite(v)) return "null";
    char b[48];
    std::snprintf(b, sizeof b, "%.6g", v);
    return b;
}

struct RunInfo {
    std::string stamp, night, appVersion, stopReason;
    bool emulator = false;
    Counts sort;
};

// rigcheck-<stamp>.json. "evidence" is always false: a rig check settles
// no feature in REPORT (the owner's choice 5), so tools that read sky
// confirmations never mistake it for one.
inline std::string ResultsJson(const RunInfo& r, const std::vector<Entry>& entries) {
    std::string o = "{\n  \"kind\": \"rig-check\",\n  \"version\": 1,\n";
    o += "  \"stamp\": " + Json(r.stamp) + ",\n  \"night\": " + Json(r.night) + ",\n";
    o += "  \"app\": " + Json(r.appVersion) + ",\n";
    o += std::string("  \"emulator\": ") + (r.emulator ? "true" : "false") + ",\n";
    o += "  \"evidence\": false,\n";
    o += "  \"stop_reason\": " + Json(r.stopReason) + ",\n";
    o += "  \"bench_suites\": {\"logic\": " + std::to_string(r.sort.logic) + ", \"rig\": " + std::to_string(r.sort.rig) +
         ", \"sky\": " + std::to_string(r.sort.sky) + ", \"fault\": " + std::to_string(r.sort.fault) +
         ", \"emulator\": " + std::to_string(r.sort.emulator) + ", \"with_a_live_check\": " + std::to_string(r.sort.live) +
         ", \"note\": " + Json("logic, sky, emulator and unsafe fault suites stay on the bench (tests\\run-tests.ps1); this run does not claim them") + "},\n";
    o += "  \"tests\": [";
    for (size_t i = 0; i < entries.size(); i++) {
        const Entry& e = entries[i];
        o += i ? ",\n    {" : "\n    {";
        o += "\"id\": " + Json(e.id) + ", \"status\": " + Json(StatusText(e.status)) + ", \"detail\": " + Json(e.detail);
        o += ", \"seconds\": " + Num(e.endSec > e.startSec ? e.endSec - e.startSec : 0);
        o += ", \"devices_left\": " + Json(e.returned);
        o += ", \"stands_for\": [";
        const auto suites = SuitesFor(e.id);
        for (size_t k = 0; k < suites.size(); k++) o += (k ? ", " : "") + Json(suites[k]);
        o += "], \"checks\": [";
        for (size_t k = 0; k < e.checks.size(); k++)
            o += (k ? ", " : "") + std::string("{\"name\": ") + Json(e.checks[k].name) + ", \"status\": " +
                 Json(StatusText(e.checks[k].status)) + ", \"detail\": " + Json(e.checks[k].detail) + "}";
        o += "], \"readings\": [";
        for (size_t k = 0; k < e.readings.size(); k++) {
            const Reading& m = e.readings[k];
            o += (k ? ", " : "") + std::string("{\"check\": ") + Json(m.check) + ", \"what\": " + Json(m.what) +
                 ", \"value\": " + Num(m.value) + ", \"unit\": " + Json(m.unit);
            if (m.hasExpected) o += ", \"expected\": " + Num(m.expected);
            o += "}";
        }
        o += "]}";
    }
    o += entries.empty() ? "]\n}\n" : "\n  ]\n}\n";
    return o;
}

} // namespace raduk::core::rigcheck
