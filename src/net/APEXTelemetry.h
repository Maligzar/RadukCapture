#pragma once
// ============================================================
// APEXTelemetry.h — Phase 4: APEX dashboard telemetry
// Aggregates all RadukCapture state into a JSON broadcast
// consumed by the APEX dashboard RC tab on a remote machine.
//
// JSON fields match exactly what the APEX RC tab expects:
//   rc_running, fps, exposure_ms, gain, gamma, wb_red, wb_blue,
//   usb_bw, sensor_temp, temp_unit, width, height, bit_depth,
//   eaf_position, eaf_temp, eaf_moving,
//   mount_ra, mount_dec, mount_tracking,
//   recording, frames_recorded, frames_dropped, limit_frames,
//   elapsed_sec, bytes_written, write_rate_mbs,
//   ram_used_slots, ram_total_slots, disk_free_gb,
//   output_dir, file_prefix, capture_file,
//   seeing_score, seeing_rms, histogram[256],
//   session_events[]
//
// Usage (render loop, every 500ms or on state change):
//   APEXTelemetry tel;
//   tel.rc_running   = true;
//   tel.fps          = stats.fps.load();
//   // ... fill remaining fields ...
//   wsServer.Broadcast(tel.ToJSON());
// ============================================================

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <string>
#include <vector>
#include <array>
#include <cstdint>
#include <cstdio>
#include <sstream>
#include "core/Paths.h"
#include <iomanip>
#include <limits>
#include <cmath>

namespace raduk::net {

struct SessionEvent {
    std::string msg;
    std::string type; // "info", "ok", "warn", "err"
};

struct APEXTelemetry {
    // ── Identity ────────────────────────────────────────────
    bool        rc_running     = false;
    std::string camera;          // the connected camera's name (phase 149.0)

    // ── Camera ──────────────────────────────────────────────
    double      fps            = 0.0;
    double      exposure_ms    = 8.0;
    int         gain           = 100;
    int         gamma          = 50;
    int         wb_red         = 52;
    int         wb_blue        = 47;
    int         usb_bw         = 80;
    float       sensor_temp    = 0.0f;
    int         width          = 0;   // the live format, set each tick
    int         height         = 0;
    int         bit_depth      = 8;

    // ── EAF ─────────────────────────────────────────────────
    int         eaf_position   = 0;
    float       eaf_temp       = 0.0f;
    bool        eaf_moving     = false;
    // Phase 157.0e: the position checked against the saved one. While
    // eaf_trusted is false, Dash shows both numbers and the two answers
    // (focuser_trust restore|accept). True when no focuser is open.
    bool        eaf_trusted        = true;
    int         eaf_saved_position = -1;
    std::string eaf_trust_problem;

    // ── Mount ────────────────────────────────────────────────
    std::string mount_ra       = "--h --m --s";
    std::string mount_dec      = "+-- -- --";
    std::string mount_tracking = "OFF";

    // ── Capture ─────────────────────────────────────────────
    bool        recording       = false;
    uint32_t    frames_recorded = 0;
    int         frames_dropped  = 0;
    uint32_t    limit_frames    = 0;
    double      elapsed_sec     = 0.0;
    uint64_t    bytes_written   = 0;
    double      write_rate_mbs  = 0.0;

    // ── RAM buffer ───────────────────────────────────────────
    int         ram_used_slots  = 0;
    int         ram_total_slots = 512;

    // ── Storage ──────────────────────────────────────────────
    double      disk_free_gb    = 0.0;
    std::string output_dir      = raduk::core::Paths::Captures();
    std::string file_prefix     = "Jupiter";
    std::string capture_file;

    // ── Analysis ─────────────────────────────────────────────
    float       seeing_score    = 0.0f;
    float       seeing_rms      = 0.0f;
    // Phase 188.1b: seeing in arcseconds (core/SeeingFeed.h). NaN (null)
    // with no figure yet; seeing_text says why, or the figure's summary.
    // Additive: an older dashboard ignores them.
    double      seeing_arcsec   = std::numeric_limits<double>::quiet_NaN();
    std::string seeing_mode     = "planet";   // "planet" | "dimm"
    bool        seeing_rough    = false;
    double      seeing_shake_hz = 0.0;        // 0 = no shake found
    std::string seeing_text;
    std::array<uint32_t,256> histogram{};

    // ── Planet lock / centroid tracking (Phase 5) ─────────────
    bool        planet_lock     = false;
    // Phase 157.0c: the frame now, and whether an acquire has widened it.
    // Dash's ROI cell read roi_w/roi_h for months and was never sent them.
    int         roi_w           = 0;
    int         roi_h           = 0;
    bool        acquire_wide    = false;
    float       drift_ra_as     = 0.0f;   // arcseconds, + = East
    float       drift_dec_as    = 0.0f;   // arcseconds, + = South

    // ── Phase 132.10d: the app's night vision, so the dashboard follows
    // the toggle live. Additive: an older dashboard ignores it.
    bool        night_vision    = false;

    // ── Phase 162: the Moon map. `moonmap_cells` is one letter a section
    // in capture order: C captured, L wanted and in sunlight, T wanted on
    // the terminator, D wanted and dark. Empty with no project.
    std::string moonmap_name;
    int         moonmap_side     = 0;
    int         moonmap_captured = 0;
    int         moonmap_total    = 0;
    int         moonmap_lit      = 0;       // wanted and in sunlight now
    bool        moonmap_ready    = false;   // every section captured
    bool        moonmap_running  = false;
    std::string moonmap_section;            // the one a run is on
    std::string moonmap_phase;
    std::string moonmap_selected;
    std::string moonmap_cells;

    // ── Phase 163: the night plan for planets and stars. `nightplan_rows`
    // is one row a visit, then one a target not planned, joined by ';';
    // each row is "slew|runs|target|why|state|visit" (182.2: visit is the
    // plan's visit number from 1, for SET and REMOVE, or empty). The two lists are names
    // joined by '|'. Additive: an older dashboard ignores them.
    bool        nightplan_running = false;
    bool        nightplan_paused  = false;   // 163b: PAUSE, then CONTINUE re-plans
    std::string nightplan_state;
    std::string nightplan_target;
    std::string nightplan_ticked;
    std::string nightplan_candidates;
    std::string nightplan_rows;
    double      nightplan_visit_min = 20.0;   // 182.2: PLAN's visit length; 0 is ALL

    // Phase 156.2a: park (app/ParkController.h). park_state is idle,
    // slewing, parked or failed; park_reason says why it failed; park_set
    // is whether rig.ini SkyParkAltAz is set at all. The position itself
    // is not sent.
    std::string park_state = "idle";
    std::string park_reason;
    bool        park_set = false;

    // Phase 156.2a: the sky run (app/SkyRunController.h). skyrun_phase is
    // idle, refused, waiting-dark, running, holding, parking or done;
    // skyrun_rows is "group|target|status|detail" rows joined by ';'.
    std::string skyrun_phase = "idle";
    std::string skyrun_step, skyrun_refusals, skyrun_rows, skyrun_reason;

    // ── Phase 165.4: the weather the app uses (core/SiteWeather.h), so Dash
    // shows it instead of fetching its own. SI and Celsius; a value the
    // reading did not give is NaN and goes out as null. No coordinates.
    // net_offline: rig.ini Offline=1, so Dash asks the internet nothing.
    bool        wx_configured   = false;
    bool        wx_fresh        = false;
    std::string wx_source;          // "internal" | "leoben"
    std::string wx_state;           // why there is no fresh reading
    int         wx_age_min      = -1;
    int64_t     wx_fetched_unix = 0;
    double      wx_cloud_pct    = std::numeric_limits<double>::quiet_NaN();
    double      wx_temp_c       = std::numeric_limits<double>::quiet_NaN();
    double      wx_humidity_pct = std::numeric_limits<double>::quiet_NaN();
    double      wx_wind_ms      = std::numeric_limits<double>::quiet_NaN();
    double      wx_gust_ms      = std::numeric_limits<double>::quiet_NaN();
    double      wx_dew_c        = std::numeric_limits<double>::quiet_NaN();
    double      wx_msl_hpa      = std::numeric_limits<double>::quiet_NaN();
    double      wx_seeing_7timer = std::numeric_limits<double>::quiet_NaN();
    std::string wx_dew_risk;
    std::string wx_verdict;
    int         wx_score        = -1;
    bool        net_offline     = false;

    // ── Phase 189.1: thermal readiness (core/ThermalFeed.h), Celsius.
    // thermal_state: no_focuser, no_air, learning, steady, cooling,
    // trailing or ready. thermal_mirror_air_c is the model's estimate,
    // null until it has fitted the tube; thermal_ready_min is -1 unknown.
    std::string thermal_state = "no_focuser";
    double      thermal_tube_air_c   = std::numeric_limits<double>::quiet_NaN();
    double      thermal_mirror_air_c = std::numeric_limits<double>::quiet_NaN();
    double      thermal_ready_min    = -1.0;
    double      thermal_air_rate_cph = std::numeric_limits<double>::quiet_NaN();
    double      thermal_trail_c      = std::numeric_limits<double>::quiet_NaN();

    // ── Session events (cleared after each broadcast) ─────────
    std::vector<SessionEvent> session_events;

    // ── JSON serialiser ───────────────────────────────────────
    std::string ToJSON() const;

private:
    static std::string jsonStr(const std::string& s);
};

// ── Command parser ────────────────────────────────────────────
// Parses incoming JSON commands from the APEX dashboard.
// Returns false if cmd is empty / unrecognised.
//
// Supported commands:
//   start_capture              — begin recording (no arg)
//   stop_capture               — stop recording (no arg)
//   load_profile   arg=name    — apply named profile ("Jupiter", "Saturn", …)
//   move_eaf       arg=pos     — absolute EAF position (integer string)
//   goto_target    arg=name    — GoTo named object ("Jupiter", "M42", …)
//
// JSON format (string arg):  {"cmd":"load_profile","arg":"Jupiter"}
// JSON format (numeric arg): {"cmd":"move_eaf","arg":"14500"}
//
struct APEXCommand {
    std::string cmd;        // command name
    std::string arg;        // string argument (may be empty)

    // Convenience: parse arg as integer. Returns defaultVal if arg is not numeric.
    int ArgInt(int defaultVal = 0) const;

    static bool Parse(const std::string& json, APEXCommand& out);
};

} // namespace raduk::net
