# ============================================================
#  RadukCapture test suite
#
#  Builds and runs every test listed below. Exits non-zero if any
#  fails, so it can gate a merge.
#
#  Adding a test: drop a .cpp in this folder whose main() returns 0
#  on success and non-zero on failure, then add one line to $Tests.
#
#  These run on the bench with no camera, mount or sky. Anything
#  needing hardware belongs in docs\CLEAR-NIGHT-CHECKLIST.md
#  instead, because it cannot gate anything.
# ============================================================

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
$out  = Join-Path $PSScriptRoot "_build"
New-Item -ItemType Directory -Force -Path $out | Out-Null

# name -> extra source files it needs to link, and optional extra
# compiler flags. "Asan" builds it under AddressSanitizer: for code that
# parses bytes from the network, where an out-of-bounds read that lands
# on mapped memory passes every ordinary test.
$Tests = @(
    @{ Name = "histogram_accuracy"; Sources = @("src\core\FrameAnalyzer.cpp") }
    @{ Name = "adc_alignment";      Sources = @("src\core\ADCAlignment.cpp") }
    @{ Name = "sensor_analysis";    Sources = @("src\core\FrameAnalyzer.cpp") }
    @{ Name = "write_buffer_sizing"; Sources = @() }
    @{ Name = "sky_conditions";     Sources = @() }
    @{ Name = "capture_thread_submit"; Sources = @("src\core\CaptureManager.cpp", "src\core\WriteBuffer.cpp", "src\core\SERWriter.cpp", "src\core\FITSWriter.cpp", "src\core\AVIWriter.cpp") }
    @{ Name = "capture_write_fail"; Sources = @("src\core\CaptureManager.cpp", "src\core\WriteBuffer.cpp", "src\core\SERWriter.cpp", "src\core\FITSWriter.cpp", "src\core\AVIWriter.cpp") }
    @{ Name = "cache_guard";        Sources = @("src\core\CaptureManager.cpp", "src\core\WriteBuffer.cpp", "src\core\SERWriter.cpp", "src\core\FITSWriter.cpp", "src\core\AVIWriter.cpp") }   # phase 210.0
    @{ Name = "ai_context_facts";   Sources = @() }
    @{ Name = "object_knowledge";   Sources = @() }
    @{ Name = "object_panel_text"; Sources = @() }
    @{ Name = "object_facts";      Sources = @() }   # phase 214.0: the object panel's rotating facts
    @{ Name = "slew_variable";     Sources = @() }
    @{ Name = "mount_jog";         Sources = @() }
    @{ Name = "planet_apparent_size"; Sources = @() }
    @{ Name = "align_bodies";      Sources = @() }   # 2026-12-19: planet ALIGN = the map's GoTo
    @{ Name = "profile_notes";     Sources = @() }
    @{ Name = "profile_per_target"; Sources = @() }
    @{ Name = "focus_verdict";     Sources = @() }
    @{ Name = "recentre";          Sources = @() }
    @{ Name = "observation_record"; Sources = @() }
    @{ Name = "hardware_link";     Sources = @() }
    @{ Name = "ws_protocol";       Sources = @("src\net\APEXTelemetry.cpp"); Asan = $true }
    @{ Name = "ws_fuzz";           Sources = @("src\net\APEXTelemetry.cpp"); Asan = $true }
    @{ Name = "ws_server_loopback"; Sources = @("src\net\WebSocketServer.cpp", "src\net\APEXTelemetry.cpp"); Asan = $true }
    @{ Name = "preview_frame";     Sources = @("src\net\PreviewStreamer.cpp") }
    @{ Name = "dashboard_launch";  Sources = @() }
    @{ Name = "telemetry_night";   Sources = @("src\net\APEXTelemetry.cpp") }
    @{ Name = "dock_geometry";     Sources = @() }
    @{ Name = "capture_wedge";     Sources = @() }
    @{ Name = "seeing_tally";      Sources = @() }
    @{ Name = "drop_ledger";       Sources = @() }
    @{ Name = "ser_drop_audit";    Sources = @() }
    @{ Name = "pixel_format";      Sources = @() }
    @{ Name = "net_policy";        Sources = @() }
    @{ Name = "flight_feed";       Sources = @(); Asan = $true }   # phase 204.0: parses bytes from the internet
    @{ Name = "flight_watch";      Sources = @() }                 # phase 204.1: each aircraft's path through this sky
    @{ Name = "aircraft_run";      Sources = @() }                 # phase 204.3: the aircraft a recording caught
    @{ Name = "sky_scene";         Sources = @(); Asan = $true }   # phase 213.0: parses launch schedules from the internet
    @{ Name = "app_feed";          Sources = @() }
    @{ Name = "af_controller";     Sources = @() }
    @{ Name = "focus_preset";      Sources = @() }
    @{ Name = "rec_controller";    Sources = @() }
    @{ Name = "autorun_controller"; Sources = @() }
    @{ Name = "runs_report"; Sources = @() }
    @{ Name = "runs_wait"; Sources = @() }
    @{ Name = "meridian_slack"; Sources = @() }
    @{ Name = "alt_lag"; Sources = @() }
    @{ Name = "fast_alt_band"; Sources = @() }   # 2026-12-19: Jupiter past the meridian, 2026-12-17
    @{ Name = "centred_band"; Sources = @() }    # phase 219.0: the altitude band once centred (2026-12-19)
    @{ Name = "alt_catchup"; Sources = @() }   # phase 218.0: the altitude motor that falls behind, 2026-12-20
    @{ Name = "jupiter_sanity"; Sources = @() }
    @{ Name = "ini_keep"; Sources = @() }
    @{ Name = "track_learn"; Sources = @() }
    @{ Name = "focus_trim"; Sources = @() }
    @{ Name = "precession";      Sources = @() }
    @{ Name = "pointing_record"; Sources = @() }
    @{ Name = "hand_control_check"; Sources = @() }
    @{ Name = "locate_search";   Sources = @() }
    @{ Name = "chase";           Sources = @() }   # 2026-12-20, phase 208: CHASE, LOCATE's legs, the pointing offset
    @{ Name = "altaz_pointing_model"; Sources = @() }
    @{ Name = "tool_runner";     Sources = @() }
    @{ Name = "stack_replay";    Sources = @() }
    @{ Name = "live_stack";      Sources = @() }
    @{ Name = "tier_mover";      Sources = @() }
    @{ Name = "quick_stack";     Sources = @() }
    @{ Name = "stack_harness";   Sources = @() }
    @{ Name = "feature_confirm"; Sources = @() }
    @{ Name = "text_fit";        Sources = @() }
    @{ Name = "handback_watch";  Sources = @() }
    @{ Name = "follow_crossing"; Sources = @() }
    @{ Name = "centroid_bias";   Sources = @() }
    @{ Name = "sky_rates";       Sources = @() }
    @{ Name = "status_fit";      Sources = @() }
    @{ Name = "runs_baseline"; Sources = @() }
    @{ Name = "recording_cap";   Sources = @() }
    @{ Name = "hand_step";       Sources = @() }
    @{ Name = "flush_status";    Sources = @() }
    @{ Name = "focus_panel_text"; Sources = @() }
    @{ Name = "temp_text";       Sources = @() }
    @{ Name = "clock_text";      Sources = @() }
    @{ Name = "emu_fault";         Sources = @() }
    @{ Name = "slew_watch";        Sources = @() }
    @{ Name = "device_identity";   Sources = @() }
    @{ Name = "camera_replug";     Sources = @() }
    @{ Name = "acquire_frame";     Sources = @() }
    @{ Name = "slew_frame";        Sources = @() }   # phase 217.0
    @{ Name = "fault_injection";   Sources = @("src\core\CaptureManager.cpp", "src\core\WriteBuffer.cpp", "src\core\SERWriter.cpp", "src\core\FITSWriter.cpp", "src\core\AVIWriter.cpp") }
    @{ Name = "app_headless";      Sources = @("src\core\CaptureManager.cpp", "src\core\WriteBuffer.cpp", "src\core\SERWriter.cpp", "src\core\FITSWriter.cpp", "src\core\AVIWriter.cpp") }
    @{ Name = "imaging_train";     Sources = @() }
    @{ Name = "disc_focal_length"; Sources = @() }   # 2026-12-14: the working focal length, from Jupiter's disc
    @{ Name = "focal_length_calibration"; Sources = @() }   # 2026-12-14: the focal length, set once per train
    @{ Name = "leoben_weather";    Sources = @() }
    @{ Name = "sky_weather";       Sources = @() }
    @{ Name = "sky_weather_client"; Sources = @() }
    @{ Name = "site_weather";      Sources = @() }
    @{ Name = "validation_log";    Sources = @() }
    @{ Name = "sky_run";           Sources = @() }
    @{ Name = "sky_run_controller"; Sources = @() }
    @{ Name = "park_controller"; Sources = @() }
    @{ Name = "sky_run_view"; Sources = @() }
    @{ Name = "self_test"; Sources = @() }
    @{ Name = "rig_check"; Sources = @() }   # phase 200.0: RIG CHECK on a simulated rig
    @{ Name = "weather_view"; Sources = @() }
    @{ Name = "af_keep"; Sources = @() }
    @{ Name = "focus_donut"; Sources = @() }
    @{ Name = "rgb_align"; Sources = @() }
    @{ Name = "tracking_state"; Sources = @() }
    @{ Name = "pad_map"; Sources = @() }
    @{ Name = "tracking_confirm"; Sources = @() }
    @{ Name = "af_sweep_judge"; Sources = @() }
    @{ Name = "guide_windup"; Sources = @() }
    @{ Name = "disk_budget"; Sources = @() }
    @{ Name = "dark_plan"; Sources = @() }
    @{ Name = "focus_history"; Sources = @() }
    @{ Name = "focus_replay"; Sources = @() }
    @{ Name = "focus_temp_model"; Sources = @() }
    @{ Name = "af_run"; Sources = @() }   # phase 174.6
    @{ Name = "focus_hud"; Sources = @() }   # phase 174.7
    @{ Name = "view_layout"; Sources = @() }   # phase 207.0
    @{ Name = "telemetry_deck"; Sources = @() }   # phase 212.0
    @{ Name = "telemetry"; Sources = @() }
    @{ Name = "pixel_samples"; Sources = @() }   # phase 196.2
    @{ Name = "ser_delete_view"; Sources = @() }   # phase 203.6
    @{ Name = "rig_model"; Sources = @() }   # phase 205.0: the rig model from telemetry.db
    @{ Name = "rec_checklist"; Sources = @() }   # phase 220.0: one checklist before REC
    @{ Name = "target_profile"; Sources = @() }   # phase 221.0: the target profile on the object panel
    @{ Name = "eaf_bluetooth"; Sources = @() }   # phase 222.0: the EAF on Bluetooth while its cable is out, and its battery
    @{ Name = "data_age"; Sources = @() }   # phase 223.0: every fetched layer says how old it is
    @{ Name = "frame_sink_budget"; Sources = @("src\core\CaptureManager.cpp", "src\core\WriteBuffer.cpp", "src\core\SERWriter.cpp", "src\core\FITSWriter.cpp", "src\core\AVIWriter.cpp") }   # phase 224.0: the frame sink's consumers on full-sensor frames
    @{ Name = "ready_recheck"; Sources = @() }   # phase 199.4: READY's Re-check now asks the hand control, pulsing green
    @{ Name = "mount_pos_feed"; Sources = @() }   # phase 227.0: the mount read on its own thread, nothing lost in a flush
    @{ Name = "track_limits"; Sources = @() }   # phase 228.0: tonight's stick-slip, creep and azimuth lag, measured
    @{ Name = "app_shell"; Sources = @("src\core\CaptureManager.cpp", "src\core\WriteBuffer.cpp", "src\core\SERWriter.cpp", "src\core\FITSWriter.cpp", "src\core\AVIWriter.cpp", "src\core\USBTrafficManager.cpp", "src\net\WebSocketServer.cpp", "src\net\APEXTelemetry.cpp", "src\net\PreviewStreamer.cpp") }   # architecture A1.1: RunApp's locals as the shell's members, built in place
    @{ Name = "grs_data"; Sources = @() }   # phase 225.0: the Red Spot from JUPOS's measurements, one timeline
    @{ Name = "rig_model_view"; Sources = @() }   # phase 205.0: TOOLS > RIG MODEL
    @{ Name = "database_vault"; Sources = @() }   # phase 206.0: database sizes and checked backups
    @{ Name = "database_vault_sqlite"; Sources = @() }   # phase 206.0: a real backup while the database is written
    @{ Name = "usb_telemetry"; Sources = @() }   # phase 197.0
    @{ Name = "dew_heater"; Sources = @() }   # 2026-12-23: the Smart DewHeater 2x on the DEW tab
    @{ Name = "storage_view"; Sources = @() }   # 2026-12-23: the storage picture on OUTPUT
    @{ Name = "screen_rotation"; Sources = @() }
    @{ Name = "problem_report"; Sources = @() }
    @{ Name = "report_outbox";  Sources = @() }   # 2026-12-23: an unsent REPORT is kept and sent again
    @{ Name = "probe_centre";   Sources = @() }   # 2026-12-23, phase 208.2: two probe moves centre a find with no calibration
    @{ Name = "mutual_events";     Sources = @() }
    @{ Name = "sntp_offset";       Sources = @() }
    @{ Name = "phemu_sheet";       Sources = @() }
    @{ Name = "moon_photometry";   Sources = @() }
    @{ Name = "target_meter";      Sources = @() }
    @{ Name = "exposure_band";     Sources = @() }
    @{ Name = "mount_home";        Sources = @() }   # phase 199.0: the turn count and home
    @{ Name = "alignment_filter";  Sources = @() }   # phase 199.2: one misread does not unalign
    @{ Name = "home_controller";   Sources = @() }   # phase 199.0: the drive home
    @{ Name = "pointing_drift";    Sources = @() }   # phase 201: where it points, and drift
    @{ Name = "busy_glow";         Sources = @() }
    @{ Name = "display_stretch";   Sources = @() }
    @{ Name = "af_direction_fit";  Sources = @() }
    @{ Name = "focuser_safety";    Sources = @() }
    @{ Name = "focus_replace";     Sources = @() }
    @{ Name = "focus_hand_step";   Sources = @() }
    @{ Name = "focuser_trust";     Sources = @() }
    @{ Name = "af_exposure_window"; Sources = @() }
    @{ Name = "af_sample_window";  Sources = @() }
    @{ Name = "af_overshoot";      Sources = @() }
    @{ Name = "focus_calibration"; Sources = @() }
    @{ Name = "focus_refine";      Sources = @() }
    @{ Name = "focus_refine_routine"; Sources = @() }
    @{ Name = "focus_walk";        Sources = @() }   # phase 198.6: the slope, tonight's baseline, hand fixes
    @{ Name = "focus_approach"; Sources = @() }
    @{ Name = "focus_approach_routine"; Sources = @() }
    @{ Name = "af_fine_pass";      Sources = @() }
    @{ Name = "af_monte_carlo";    Sources = @() }
    @{ Name = "af_fine_fit";       Sources = @() }
    @{ Name = "ring_monotonic";    Sources = @() }
    @{ Name = "af_readiness";      Sources = @() }
    @{ Name = "jupiter_events";    Sources = @() }
    @{ Name = "jupiter_plan";      Sources = @() }
    @{ Name = "omm_elements";      Sources = @() }
    @{ Name = "ser_timestamp_midpoint"; Sources = @() }
    @{ Name = "paths_resolution"; Sources = @() }
    @{ Name = "ascom_driver_choice"; Sources = @() }
    @{ Name = "device_interfaces"; Sources = @() }
    @{ Name = "push_to";          Sources = @() }
    @{ Name = "solve_frame";      Sources = @() }   # phase 209.0
    @{ Name = "solve_shot";       Sources = @() }   # phase 209.1
    @{ Name = "pixel_wcs";        Sources = @() }
    @{ Name = "plate_scale_check"; Sources = @() }
    @{ Name = "emulator_target_size"; Sources = @() }
    @{ Name = "emulator_star_psf"; Sources = @() }
    @{ Name = "emulator_targets";  Sources = @() }
    @{ Name = "lunar_surface";    Sources = @() }
    @{ Name = "star_metrics";     Sources = @() }
    @{ Name = "night_hierarchy";  Sources = @() }
    @{ Name = "visual_tokens";    Sources = @() }
    @{ Name = "audience_layout"; Sources = @() }
    @{ Name = "operator_palette"; Sources = @() }
    @{ Name = "lunar_framing";   Sources = @() }
    @{ Name = "lunar_features";  Sources = @() }
    @{ Name = "satellite_passes"; Sources = @() }
    @{ Name = "satellite_image_lock"; Sources = @() }
    @{ Name = "satellite_plan";   Sources = @() }
    @{ Name = "window_chrome";    Sources = @() }
    @{ Name = "horizons_targets"; Sources = @() }
    @{ Name = "motion_lock";      Sources = @() }
    @{ Name = "pointing_score";   Sources = @() }
    @{ Name = "session_stats";    Sources = @() }
    @{ Name = "scenario_runner";  Sources = @() }
    @{ Name = "full_frame_lock";  Sources = @("src\core\FrameAnalyzer.cpp") }
    @{ Name = "target_finder";    Sources = @() }
    @{ Name = "rate_guide";       Sources = @() }
    @{ Name = "tracking_emulator"; Sources = @() }
    @{ Name = "tracking_transit"; Sources = @() }   # phase 175.0: a lock held through the meridian
    @{ Name = "tracking_alt_lag"; Sources = @() }   # phase 218.0: the real lock with a slow altitude motor
    @{ Name = "tracking_az_lag"; Sources = @() }    # phase 219.1: an azimuth base that drags, said on screen
    @{ Name = "alt_approach"; Sources = @() }       # phase 219.3: a GoTo ends lifting the front-heavy tube
    @{ Name = "tracking_moon"; Sources = @() }      # phase 211: the Moon's motion in the lock's rates
    @{ Name = "moon_register"; Sources = @() }      # phase 216: where on the Moon a frame is
    @{ Name = "moon_anchor"; Sources = @() }        # phase 216: trust, the hold's aim, measured footprints
    @{ Name = "geometry_reuse"; Sources = @() }
    @{ Name = "rate_fold"; Sources = @() }
    @{ Name = "ae_rebalance"; Sources = @() }
    @{ Name = "seeing_display"; Sources = @() }
    @{ Name = "log_archive"; Sources = @() }
    @{ Name = "goto_miss"; Sources = @() }
    @{ Name = "sun_guard"; Sources = @() }
    @{ Name = "mount_stop_all"; Sources = @() }
    @{ Name = "mount_link"; Sources = @("src\core\NexStarMount.cpp") }   # debt S5: the real driver over a fake port that goes silent
    @{ Name = "mount_reopen"; Sources = @("src\core\NexStarMount.cpp") } # phase 219.2: the port reopened while the link is lost
    @{ Name = "throughput_test"; Sources = @() }
    @{ Name = "detail_meter"; Sources = @() }
    @{ Name = "retro_ring"; Sources = @() }
    @{ Name = "retro_save"; Sources = @() }   # phase 186.1b
    @{ Name = "collimation_donut"; Sources = @() }
    @{ Name = "collimation_coach"; Sources = @() }
    @{ Name = "seeing_arcsec"; Sources = @() }
    @{ Name = "seeing_feed"; Sources = @() }
    @{ Name = "seeing_run"; Sources = @() }   # phase 188.1b
    @{ Name = "thermal_readiness"; Sources = @() }
    @{ Name = "thermal_feed"; Sources = @() }   # phase 189.1
    @{ Name = "transit_plan"; Sources = @() }
    @{ Name = "transit_desk"; Sources = @() }   # phase 190.1: the list, arming and the countdown
    @{ Name = "timing_check"; Sources = @() }
    @{ Name = "winjupos_package"; Sources = @() }
    @{ Name = "apparition_ledger"; Sources = @() }
    @{ Name = "focus_tone"; Sources = @() }
    @{ Name = "autofocus_saturn"; Sources = @() }
    @{ Name = "focus_metric";     Sources = @() }
    @{ Name = "focus_metric_compare"; Sources = @() }
    @{ Name = "neo_list";         Sources = @() }
    @{ Name = "mosaic_run";      Sources = @() }
    @{ Name = "moon_map";        Sources = @() }
    @{ Name = "moon_map_run";    Sources = @() }
    @{ Name = "lunar_footprint"; Sources = @() }
    @{ Name = "lunar_gazetteer"; Sources = @() }
    @{ Name = "moon_render";     Sources = @() }
    @{ Name = "moon_tile";       Sources = @() }
    @{ Name = "night_plan";      Sources = @() }
    @{ Name = "camera_panel";    Sources = @() }
    @{ Name = "camera_controls"; Sources = @() }
    @{ Name = "exposure_rails"; Sources = @() }
    @{ Name = "workspace_state"; Sources = @() }
    @{ Name = "motion";          Sources = @() }
    @{ Name = "object_panel_fit"; Sources = @() }
    @{ Name = "share_caption";   Sources = @() }
    @{ Name = "rec_timer";       Sources = @("src\core\CaptureManager.cpp", "src\core\WriteBuffer.cpp", "src\core\SERWriter.cpp", "src\core\FITSWriter.cpp", "src\core\AVIWriter.cpp") }
    @{ Name = "fits_format";     Sources = @() }
    @{ Name = "roi_follower";    Sources = @() }
    @{ Name = "derotation_limit"; Sources = @() }
    @{ Name = "surface_lock";    Sources = @() }
    @{ Name = "toolbar_layout";  Sources = @() }
    @{ Name = "autorun";         Sources = @() }
    @{ Name = "seeing_monitor";  Sources = @() }
    @{ Name = "fits_writer";     Sources = @("src\core\CaptureManager.cpp", "src\core\WriteBuffer.cpp", "src\core\SERWriter.cpp", "src\core\FITSWriter.cpp", "src\core\AVIWriter.cpp") }
    @{ Name = "capture_writer";  Sources = @("src\core\SERWriter.cpp", "src\core\FITSWriter.cpp") }
    # Roadmap item 1: runs killed mid-write, rebuilt from their journals
    @{ Name = "capture_recovery"; Sources = @("src\core\CaptureManager.cpp", "src\core\WriteBuffer.cpp", "src\core\SERWriter.cpp", "src\core\FITSWriter.cpp", "src\core\AVIWriter.cpp") }
    @{ Name = "capture_header_live"; Sources = @("src\core\SERWriter.cpp", "src\core\FITSWriter.cpp") }
    # Phase 147: AVI recordings (the layout with no Windows, then the writer)
    @{ Name = "avi_format";      Sources = @() }
    @{ Name = "avi_writer";      Sources = @("src\core\CaptureManager.cpp", "src\core\WriteBuffer.cpp", "src\core\SERWriter.cpp", "src\core\FITSWriter.cpp", "src\core\AVIWriter.cpp") }
    # Phase 148: the TAKE TIFF still
    @{ Name = "tiff_writer";     Sources = @() }
    @{ Name = "shot_diff";       Sources = @() }
    @{ Name = "web_theme";       Sources = @() }
    @{ Name = "night_coverage";  Sources = @() }
    @{ Name = "emulator_nexstar"; Sources = @() }
    @{ Name = "fade_watch";      Sources = @() }
    @{ Name = "target_naming";   Sources = @() }
    @{ Name = "button_state";    Sources = @() }
    @{ Name = "wide_messages";   Sources = @() }
    @{ Name = "command_palette"; Sources = @() }
    @{ Name = "tone_synth";      Sources = @() }
    @{ Name = "dark_scrollbars"; Sources = @() }
    @{ Name = "crash_diag";      Sources = @() }
    @{ Name = "report_dialog";   Sources = @() }
    @{ Name = "fits_to_ser";     Sources = @() }
    @{ Name = "fits_batch";      Sources = @() }
    @{ Name = "ser_reader";      Sources = @("src\core\SERWriter.cpp", "src\core\FITSWriter.cpp"); Asan = $true }
    @{ Name = "build_freshness"; Sources = @() }   # 2026-12-12: an exe older than its checkout says so
    @{ Name = "sky_map_orientation"; Sources = @() }   # 2026-12-19: North up, East right
)

# ── Locate the compiler ─────────────────────────────────────
$vswhere = Join-Path ${env:ProgramFiles(x86)} "Microsoft Visual Studio\Installer\vswhere.exe"
if (-not (Test-Path $vswhere)) {
    Write-Host "[tests] vswhere not found - is Visual Studio installed?"
    exit 1
}
$vsPath = & $vswhere -latest -property installationPath
$vcvars = Join-Path $vsPath "VC\Auxiliary\Build\vcvars64.bat"
if (-not (Test-Path $vcvars)) {
    Write-Host "[tests] vcvars64.bat not found under $vsPath"
    exit 1
}

# EAF_SDK joins ASI_SDK here because a test that includes the
# device headers needs both. Without it, anything pulling
# EAFEmulator.h outside an emulator build cannot find
# EAF_focuser.h.
$inc = "/I `"$root\src`" /I `"$root\external\ASI_SDK\include`" /I `"$root\external\EAF_SDK\include`""
$failed = 0
# Phase 153.0: each failure's last lines, repeated in the summary, so the
# end of a long CI log says what failed and why.
$failedTails = @()

# ── sqlite3.dll beside the test binaries ────────────────────
#
# object_knowledge loads SQLite at runtime, exactly as the app does,
# and ObjectKnowledgeDB fails GRACEFULLY when the DLL is absent. So a
# missing DLL does not announce itself -- it just turns the whole
# knowledge base into "not available", which is the failure mode that
# hid an unread 2.4 MB database for months in the first place.
#
# This was passing only because the DLL had been copied here by hand
# during development. _build is gitignored, so on a clean checkout
# the gate failed. Copy it as part of the run.
$sqlite = Join-Path $root "external\sqlite3\lib\x64\sqlite3.dll"
if (Test-Path $sqlite) {
    Copy-Item $sqlite (Join-Path $out "sqlite3.dll") -Force
} else {
    Write-Host "[tests] WARNING: $sqlite not found - object_knowledge will fail"
}

# ── The AddressSanitizer runtime beside the test binaries ───
#
# Same reason as sqlite3.dll: an /fsanitize=address exe will not start
# without it, and it lives in the toolset's bin folder, not on PATH.
# object_knowledge opens <data root>\data\object_knowledge.db. With no
# DataRoot and no D:\RadukCapture the data root is the folder holding the
# test exe, so the database has to be there, as the app build puts it.
$kdb = Join-Path $root "data\object_knowledge.db"
if (Test-Path $kdb) {
    New-Item -ItemType Directory -Force -Path (Join-Path $out "data") | Out-Null
    Copy-Item $kdb (Join-Path $out "data\object_knowledge.db") -Force
} else {
    Write-Host "[tests] WARNING: $kdb not found - object_knowledge will fail"
}

$asanDll = $null
$verFile = Join-Path $vsPath "VC\Auxiliary\Build\Microsoft.VCToolsVersion.default.txt"
if (Test-Path $verFile) {
    $ver = (Get-Content $verFile -TotalCount 1).Trim()
    $cand = Join-Path $vsPath "VC\Tools\MSVC\$ver\bin\Hostx64\x64\clang_rt.asan_dynamic-x86_64.dll"
    if (Test-Path $cand) {
        $asanDll = $cand
        # Skip an identical copy: a still-running ASan binary holds the
        # DLL open, and overwriting it would fail the whole gate.
        $dst = Join-Path $out (Split-Path $cand -Leaf)
        if (-not (Test-Path $dst) -or (Get-Item $dst).Length -ne (Get-Item $cand).Length) {
            Copy-Item $cand $dst -Force
        }
    }
}
if (-not $asanDll) {
    Write-Host "[tests] WARNING: AddressSanitizer runtime not found - ASan suites will fail to start"
}

# ── The compiler's environment, read once ───────────────────
#
# 2026-12-12: each test used to start its own cmd that ran vcvars64.bat
# before cl, a few seconds each, 227 times. Read the environment it sets
# once and give it to this process; every cl below inherits it.
$envDump = cmd /c "`"$vcvars`" >nul 2>&1 && set"
if ($LASTEXITCODE -ne 0) {
    Write-Host "[tests] vcvars64.bat failed"
    exit 1
}
foreach ($line in $envDump) {
    if ($line -match '^([^=]+)=(.*)$') {
        [Environment]::SetEnvironmentVariable($matches[1], $matches[2])
    }
}
if (-not (Get-Command cl -ErrorAction SilentlyContinue)) {
    Write-Host "[tests] cl not found after vcvars64.bat"
    exit 1
}

# ── Build every test, in parallel where PowerShell allows ───
#
# 2026-12-12: the builds are independent, so they run side by side under
# PowerShell 7 (CI's pwsh). Windows PowerShell 5.1, which run-tests.bat
# starts, has no -Parallel and builds one at a time, as before. Each test
# gets its own object folder so two builds of a shared source never write
# the same .obj. RADUK_TEST_JOBS=1 forces one at a time.
#
# The tests themselves still RUN one at a time, after every build is
# done, because some are timing-sensitive and would fail on a busy CPU.
$jobs = [Environment]::ProcessorCount
if ($env:RADUK_TEST_JOBS) { $jobs = [Math]::Max(1, [int]$env:RADUK_TEST_JOBS) }

# A string, not a scriptblock: ForEach-Object -Parallel cannot take a
# scriptblock through $using:.
$buildCode = @'
param($t, $root, $out, $inc, $testDir)
$name  = $t.Name
$src   = Join-Path $testDir "$name.cpp"
$extra = ($t.Sources | ForEach-Object { "`"$root\$_`"" }) -join " "
$exe   = Join-Path $out "$name.exe"
$obj   = Join-Path $out "obj\$name"
New-Item -ItemType Directory -Force -Path $obj | Out-Null
$flags = if ($t.Asan) { "/fsanitize=address /Zi /Fd:`"$out\$name.pdb`"" } else { "" }
$cmd = "cl /nologo /std:c++20 /EHsc /O2 $flags $inc `"$src`" $extra /Fe:`"$exe`" /Fo:`"$obj\\`""
$log = @(cmd /c $cmd 2>&1 | ForEach-Object { "$_" })
[pscustomobject]@{ Name = $name; Ok = ($LASTEXITCODE -eq 0); Log = $log }
'@

$built = @{}
$testDir = $PSScriptRoot
$started = Get-Date
if ($PSVersionTable.PSVersion.Major -ge 7 -and $jobs -gt 1) {
    Write-Host ""
    Write-Host "--- building $($Tests.Count) tests, $jobs at a time ---"
    $Tests | ForEach-Object -ThrottleLimit $jobs -Parallel {
        $sb = [scriptblock]::Create($using:buildCode)
        & $sb $_ $using:root $using:out $using:inc $using:testDir
    } | ForEach-Object { $built[$_.Name] = $_ }
} else {
    $sb = [scriptblock]::Create($buildCode)
    foreach ($t in $Tests) {
        Write-Host "--- building $($t.Name) ---"
        $r = & $sb $t $root $out $inc $testDir
        $built[$r.Name] = $r
    }
}
Write-Host "--- builds took $([int]((Get-Date) - $started).TotalSeconds) s ---"

foreach ($t in $Tests) {
    $name = $t.Name
    $exe  = Join-Path $out "$name.exe"
    $b    = $built[$name]

    Write-Host ""
    if (-not $b -or -not $b.Ok) {
        $tail = if ($b) { @($b.Log | Select-Object -Last 15) } else { @("(no build result)") }
        Write-Host "[FAIL] $name did not compile:"
        $tail | ForEach-Object { Write-Host "    $_" }
        $failedTails += ,@("$name (did not compile)", $tail)
        $failed++
        continue
    }

    Write-Host "--- running $name ---"
    $runOut = @()
    & $exe 2>&1 | ForEach-Object { Write-Host $_; $runOut += "$_" }
    if ($LASTEXITCODE -ne 0) {
        Write-Host "[FAIL] $name"
        # Phase 161.4a: the lines that SAY what failed, as well as the last
        # ones. A long suite's failing check can be thousands of lines above
        # its end, and the tail alone showed only the case after it.
        $said = @($runOut | Where-Object { $_ -match '\bFAIL(ED)?\b' } | Select-Object -First 20)
        $failedTails += ,@($name, @($said + @('...') + @($runOut | Select-Object -Last 40)))
        $failed++
    } else {
        Write-Host "[OK]   $name"
    }
}

Write-Host ""
Write-Host "============================================================"
if ($failed -eq 0) {
    Write-Host " ALL $($Tests.Count) TEST(S) PASSED"
    Write-Host "============================================================"
    exit 0
} else {
    Write-Host " $failed of $($Tests.Count) TEST(S) FAILED"
    Write-Host "============================================================"
    foreach ($ft in $failedTails) {
        Write-Host ""
        Write-Host "--- $($ft[0]): what failed, then its last lines ---"
        $ft[1] | ForEach-Object { Write-Host "    $_" }
    }
    exit 1
}
