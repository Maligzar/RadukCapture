// ============================================================
// main.cpp — RadukCapture v0.9 Phase 9/10 Complete
// M7:  USB traffic manager
// M9:  Frame analyzer + autofocus routine
// M10: Quality gate (seeing score threshold)
// M12: WebSocket telemetry server → APEX dashboard
// P4:  Remote commands (load_profile, move_eaf, goto_target)
// P4:  Session summary log at shutdown
// Profile EDIT button — modal editor, all fields, persists to disk
// ============================================================

// winsock2.h must come before windows.h to prevent v1 winsock redefinition errors.
// WIN32_LEAN_AND_MEAN stops windows.h from pulling in the old winsock.h.
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <winsock2.h>    // must be first — before windows.h
#include <windows.h>
#include <array>
#include <deque>
#include <shellapi.h>
#include <shellscalingapi.h>  // SetProcessDpiAwarenessContext — must be after windows.h
#include <commdlg.h>          // phase 48: the recall file picker (LEAN_AND_MEAN leaves it out)
#pragma comment(lib, "comdlg32.lib")
#include <cstdio>
#include <cstdlib>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <climits>
#include <mutex>
#include <memory>
#include <string>
#include <thread>
#include <vector>
#include <functional>

#include "Version.h"
#include "core/BitDepthAdvice.h"
#include "core/BuildFreshness.h"
#include "core/DeviceFactory.h"
#include "core/RingBuffer.h"
#include "core/FocusVerdict.h"
#include "core/CaptureThread.h"
#include "core/CaptureManager.h"
#include "core/TiffWriter.h"     // phase 148: TAKE TIFF
#include "core/USBTrafficManager.h"
#include "core/FrameAnalyzer.h"
#include "core/CentroidTracker.h"
#include "core/RigConfig.h"
#include "core/FocalLengthCalibration.h"   // 2026-12-14: the focal length, set once per train
#include "core/SerialPortScan.h"
#include "core/SiteLocator.h"
#include "core/CordWrap.h"
#include "core/MountHome.h"       // phase 199.0: where home is, and the turn count since
#include "core/LocateSearch.h"   // phase 176.5
#include "core/ChaseSolve.h"     // phase 208.0
#include "core/PointingOffset.h" // phase 208.1
#include "core/AltAzPointingModel.h"   // phase 176.2
#include "core/TrackLearn.h"           // 2026-12-06: learn along a held lock
#include "gui/ToolsWindow.h"           // 2026-11-28: the tools, inside the app
#include "gui/SettingsWindow.h"        // 2026-12-15: Settings (the temperature unit)
#include "gui/TextFitCheck.h"          // phase 178.1: the scenario step `fit`
#include "gui/FlatControls.h"          // phase 178.3b
#include "core/SkyMath.h"
#include "core/TextConv.h"
#include "core/Paths.h"
#include "core/Readiness.h"
#include "gui/ReadinessDialog.h"
#include "gui/RigSetupDialog.h"
#include "gui/SiteDialog.h"
#include "gui/AlignHelperDialog.h"
#include "core/Timestamp.h"
#include "core/SessionLog.h"
#include "net/WebSocketServer.h"
#include "net/APEXTelemetry.h"
#include "net/PreviewStreamer.h"
#include "net/LeobenClient.h"     // weather and sky from Leoben, on the home network
#include "net/FlightClient.h"     // phase 204.0: aircraft near the site, direct (never Leoben)
#include "core/SiteWeather.h"     // phase 165.2: the weather fetched here, or Leoben's
#include "core/ValidationLog.h"   // phase 155.4: the night's evidence, as data
#include "gui/Window.h"
#include "gui/PreviewRenderer.h"
#include "gui/Theme.h"
#include "gui/ControlPanel.h"
#include "gui/ToolbarStrip.h"
#include "gui/GoToPanel.h"
#include "gui/SkyMapWindow.h"
#include "core/GuideSolve.h"   // phase 47: a clicked pixel into guide pulses
#include "core/ObservationRecord.h" // phase 48: the record beside each capture, and recall
#include "core/MountProxy.h"   // phase 46: one mount pointer that never goes stale
#include "core/SunGuard.h"     // phase 184: no slew ends at, or passes, the Sun
#include "core/SeeingFeed.h"   // phase 188.1
#include "core/SeeingRun.h"    // phase 188.1b
#include "core/RetroRing.h"    // phase 186.1
#include "core/WorkerSet.h"    // debt C4: side jobs joined at close
#include "core/RetroSave.h"    // phase 186.1b: the save, by phase 135's rules
#include "core/SERWriter.h"
#include "core/CaptureRecovery.h"   // roadmap item 1: runs the app did not finish
#include "app/ThroughputTestController.h"   // phase 146.4: the indoor throughput test as a button
#include "core/HardwareLink.h" // phase 46: what the [HW] button shows and says
#include "core/RoiFollower.h"
#include "core/RelockPolicy.h"
#include "core/AltCatchup.h"        // phase 218.0: SearchWiden
#include "core/SkyRates.h"
#include "core/AcquireFrame.h"   // phase 157.0c
#include "core/SlewFrame.h"      // phase 217.0: the frame after a slew to a planet
#include "core/DashboardLaunch.h" // [DASH]: open the dashboard with its token
#include "core/Scenario.h"        // Phase 125: --scenario, the app tests itself
#include "core/TestProbe.h"
#include "core/CoreLog.h"         // mount/tracker messages into the log
#include "gui/WindowShot.h"
#include "gui/StripDraw.h"
#include "gui/CommandPalette.h"   // 132.7: Ctrl+K
#include "gui/AudioCues.h"        // 132.8: record and fault tones
#include "gui/WebPalette.h"       // 132.9: pages in the app's look
#include "gui/DockWindow.h"        // 134.4a: the dock window
#include "gui/DarkScrollbars.h"   // 132.6b
#include "core/CrashDiag.h"        // what crashed, and where
#include "core/FitsBatch.h"        // [TO SER]: FITS cubes to SER, in the background
#include "core/SessionStats.h"    // [STATS]: phase 124, every session at once
#include "core/NeoDesk.h"         // phase 128: near-Earth objects on the map
#include "core/SkyExtrasDesk.h"   // phase 213.0: launches and the Roadster on the wall map
#include "sky/AircraftSky.h"      // phase 213.0: aircraft as seen from the site
#include "core/PhemuDesk.h"       // phase 141.0: Galilean mutual events
#include "core/JupiterDesk.h"     // phase 137: moon and shadow transits, the Red Spot
#include "sky/JupiterPlan.h"      // phase 144: what is on the disc, for Autorun and the assistant
#include "core/AfReadiness.h"     // phase 139.3
#include "core/BusyGlow.h"        // red edge glow while autofocus runs
#include "core/PhemuSheet.h"      // phase 141.1: IMCCE's observation sheet
#include "core/DisplayStretch.h"  // phase 140.3: the stretch chosen from the target
#include "net/SntpClient.h"       // phase 141.1: the PC clock against UTC
#ifdef RADUK_EMULATOR
#include "net/SntpStandIn.h"      // 2026-12-15: the mutual-event scenario's time server
#endif
#include <shlwapi.h>               // AssocQueryStringW: which browser [DASH] uses
#pragma comment(lib, "shlwapi.lib")
#pragma comment(lib, "advapi32.lib")   // RegGetValueW: finding Edge for [DASH]
#include "gui/ShareView.h"
#include "gui/ObjectPanel.h"
#include "gui/WorkspaceLayout.h"
#include "gui/HistogramWindow.h"
#include "gui/SharpnessWindow.h"
#include "gui/PlayerWindow.h"     // [PLAY]: look through a SER recording
#include "gui/TemperatureWindow.h"
#include "gui/TelemetryDeck.h"   // phase 212.0
#include "gui/MoonMapWindow.h"    // phase 162: the Moon by quadrant and section
#include "sky/LunarGazetteer.h"   // phase 162d: every named place on the Moon
#include "sky/LunarFootprint.h"   // phase 162h: where on the Moon a frame was
#include "gui/MoonTileMaker.h"    // phase 162e: a captured section's picture
#include "gui/WicImage.h"
#include "app/NightPlanController.h"   // phase 163: a night of planets and stars
#include "app/HomeController.h"       // phase 199.0: HOME, unwinding the way it came
#include "app/MoonAnchor.h"           // phase 216: the Moon map as an absolute reference
#include "core/PointingDrift.h"        // phase 201: where it points, and drift since Quick Align
#include "app/ParkController.h"       // phase 156.2a: park, a slew to SkyParkAltAz
#include "app/SkyRunController.h"     // phase 156.2a: the unattended sky run
#include "gui/StatusWindow.h"
#include "gui/LinesWindow.h"       // phases 156.2c, 166.1: SKY RUN and the weather, in the app
#include "gui/ReportDialog.h"      // phase 171: report a problem to Claude
#include "core/ProblemReport.h"
#include "core/RunsReport.h"   // 2026-12-06: the whole RUNS night in a report
#include "app/WeatherView.h"
#include "app/SkyRunView.h"         // phase 156.2c: what the SKY RUN window says
#include "app/RigCheckView.h"        // phase 200.0: RIG CHECK, the gear with no sky
#include "gui/ConfirmToast.h"
#include "gui/ADCAlignWindow.h"
#include "core/ADCAlignment.h"
#include "core/SkyConditions.h"
#include "gui/MountController.h"
#include "gui/GamePad.h"          // Phase 172.0
#include "app/DarkRunController.h"  // Phase 173
#include "app/SolveShotController.h" // phase 209.1: POINT SOLVE's own frame
#include "core/FocusHistory.h"       // Phase 174.0
#include "core/FocusTempModel.h"     // Phase 174.1
#include "core/FocusExpect.h"        // Phase 198.6
#include "core/FocusEnv.h"           // Phase 174.4
#include "core/AfRun.h"             // Phase 174.6
#include "core/ScreenRotation.h"     // screen-burn rotation
#include "core/GoToMiss.h"           // a GoTo that put nothing in the frame (2026-11-24)
#include "core/TrackingConfirm.h"
#include "gui/StatusBar.h"
#include "gui/HelpWindow.h"
#include "gui/AIChatPanel.h"
#include "gui/NotificationBar.h"
#include "gui/ObjectInfoPanel.h"
#include "core/AIContextBuilder.h"
#include "core/AdvisoryLoop.h"
#include "core/CalibrationFrames.h"
#include "core/AutoStakkertRunner.h"
#include "profiles/TargetProfile.h"
#include "profiles/FocusPreset.h"     // 2026-12-12: autofocus exposure presets
#include "profiles/ProfileManager.h"
#include "core/AutofocusRoutine.h"
#include "core/FadeWatch.h"
#include "core/ADCAssistant.h"
#include "core/DerotationLimit.h"
#include "core/AutorunRunner.h"
#include "core/PointingRecord.h"
#include "core/Precession.h"
#include "core/SkyMath.h"
#include "core/HandBackWatch.h"
#include "core/FlushStatus.h"
#include "core/RunsBaseline.h"
#include "core/TelemetryRecords.h"   // phase 196.0: telemetry.db rows
#include "core/SerRecord.h"          // phase 203 A.1: the SER record at the end of a run
#include "core/PixelSamples.h"       // phase 196.2: pixel samples at the end of a run
#include "core/TelemetrySqlite.h"    // phase 196.0: the store, sqlite3.dll
#include "core/ObjectFacts.h"        // phase 214.0: the object panel's rotating facts
#include "core/FactWorker.h"
#include "core/OllamaTransport.h"
#include "core/UsbScanWin.h"         // phase 197.0: USB telemetry under CAMERA
#include "core/ThreadName.h"         // phase 196.0: the backup thread names itself
#include "core/RecordingCap.h"
#include "core/SerDelete.h"           // phase 203.5: the Recycle Bin and the delete
#include "app/SerDeleteView.h"        // phase 203.6: the SER delete screen
#include "app/DatabasesView.h"        // phase 206.0: the DB button's window
#include "core/DatabaseVaultWin.h"    // phase 206.0: checked backups of telemetry.db
#include <shlobj.h>                   // phase 206.0: the backup destination's folder picker
#include "app/CollimationView.h"      // phase 187.1: the COLLIMATE tool
#include "app/RigModelView.h"         // phase 205.0: TOOLS > RIG MODEL
#include "core/SeeingMonitor.h"
#include "core/SeeingTally.h"     // phase 138: forecast against the measured sky
#include "core/AutoExposureAssistant.h"
#include "app/AppCore.h"            // phase 153.0: the core, apart from the window
#include "core/TargetNaming.h"     // 2026-11-08: one name for the target, files included

using namespace raduk::core;
using namespace raduk::gui;
using namespace raduk::net;
using namespace raduk::profiles;

// ── Crash-safe logging ─────────────────────────────────────────
static FILE* g_log = nullptr;

// Phase 125: set when the emulator was started with --scenario. Every
// Log line is shown to it, along with the probes (TestProbe.h).
static raduk::core::ScenarioRunner* g_scenario = nullptr;
static std::string g_scenarioDir;      // the sandbox
static std::string g_scenarioReport;   // where the report goes
static double ScenarioNow() {
    return std::chrono::duration<double>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}

static void LogInit() {
    // 2026-11-09: keep the last run's log as raduk_log.prev.txt, so a
    // crash is still on disk after the next launch.
    // 2026-11-23: and every run's log in <logs>\history, by date (the
    // newest 30), so a night survives more than one restart.
    raduk::core::crash::RotateLog(raduk::core::Paths::LogFile(),
                                  raduk::core::Paths::Logs() + "\\history");
    g_log = fopen(raduk::core::Paths::LogFile().c_str(), "w");
    if (!g_log) { raduk::core::crash::RotateLog("raduk_log.txt"); g_log = fopen("raduk_log.txt", "w"); }
    AllocConsole();
    freopen("CONOUT$", "w", stdout);
}

// Phase 174.0: the mount's altitude, for the focus history (NaN unknown).
static std::atomic<float> g_focusAltDeg{NAN};
// Phase 174.6: the optical train an autofocus run is recorded against, so
// another telescope's runs never join this one's history or model.
static std::string FocusTrainNow() {
    const auto t = raduk::core::RigConfig::Get().Train();
    char b[48];
    // 2026-12-14: the nominal focal length, so setting the measured one
    // (FocalLengthCalibration.h) does not start a new history.
    snprintf(b, sizeof(b), " @ %.0f mm", t.NominalFocalMm());
    std::string s = t.telescope;
    if (!t.camera.empty()) s += (s.empty() ? "" : " + ") + t.camera;
    return s + b;
}
// Phase 184.0: a solar session, confirmed by the person at the GoTo panel
// (a full-aperture solar filter fitted, the finder capped). Lifts the Sun
// guard; never saved, never offered to a scenario. Debt S4: it ends at
// sunset, after 12 hours with no site, or on Ctrl+Shift+S (SunGuard.h),
// and the status bar shows SOLAR SESSION in red while it runs.
static raduk::core::SolarSession solarSession;
// Phase 186.1: retro-record. The capture thread pushes every frame while it
// is on; the window thread sizes it and saves it (Ctrl+Shift+K).
static raduk::core::RetroRing g_retro;
static std::atomic<bool> g_retroOn{false};
// Phase 186.1b: what the ring was sized to hold, for the status window.
static std::atomic<float> g_retroCapSec{0.0f};
static std::atomic<bool>  g_retroRamLimited{false};
// Phase 200.0: every frame the camera delivers, for RIG CHECK's "frames arrived" checks.
static std::atomic<uint64_t> g_rigFramesSeen{0};
static std::atomic<bool> g_retroSaving{false};
// Phase 190.1: an armed transit asks the ring for at least this many
// seconds while it runs, without touching rig.ini's RetroSeconds.
static std::atomic<float> g_retroMinSec{0.0f};
// Phase 184.1: true while a GoTo from the dashboard runs, so the Sun guard
// refuses without a dialog on a PC nobody may be sitting at.
static bool g_remoteGoTo = false;

static void Log(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    const int n = vsnprintf(nullptr, 0, fmt, args);
    va_end(args);
    std::string text(n > 0 ? (size_t)n : 0, '\0');
    if (n > 0) { va_start(args, fmt); vsnprintf(text.data(), (size_t)n + 1, fmt, args); va_end(args); }
    // 2026-11-22: [SHARP], [MOTION], [ADC], [PHEMU] and every other line
    // written here had no time, while CoreLog's lines did, so a night could
    // not be lined up against its events. A line that starts with a [TAG]
    // gets the same HH:MM:SS.mmm prefix; CoreLog's lines arrive already
    // stamped (they start with a digit) and are left alone.
    std::string out = text;
    if (!text.empty() && text[0] == '[') {
        const auto now = std::chrono::system_clock::now();
        const std::time_t tt = std::chrono::system_clock::to_time_t(now);
        const int ms = (int)(std::chrono::duration_cast<std::chrono::milliseconds>(
                                 now.time_since_epoch()).count() % 1000);
        std::tm lt{};
        localtime_s(&lt, &tt);
        char stamp[16];
        snprintf(stamp, sizeof(stamp), "%02d:%02d:%02d.%03d ", lt.tm_hour, lt.tm_min, lt.tm_sec, ms);
        out = stamp + text;
    }
    if (g_log) { fputs(out.c_str(), g_log); fflush(g_log); }
    fputs(out.c_str(), stdout); fflush(stdout);
    if (g_scenario) {
        // The twice-a-second readouts would bury a failure report.
        if (strncmp(text.c_str(), "[SHARP]", 7) != 0 && strncmp(text.c_str(), "[MOTION]", 8) != 0)
            g_scenario->Observe(text.c_str(), ScenarioNow());
    }
}

// ── Global mount pointer for crash/exit emergency stop ────────
// Set after mount connects, cleared on disconnect.
// Used by CrashHandler and atexit to stop mount on fatal exit.
// Debt S2: any backend (EmergencyStopFromCrash is on IMount), so the
// CPWI/ASCOM path is stopped at a crash too.
static raduk::core::IMount* g_mountForCrash = nullptr;

// ── What the telescope is on (2026-11-08) ─────────────────────
// The info panel and the share caption each named the target their own
// way, and both fell back to the active profile, which at startup is
// always the first in the list -- Jupiter -- whatever the scope was on.
// One answer for both: the most recent deliberate choice, a GoTo target
// or picking an object's profile (not a generic one), remembered across
// restarts in rig.ini [Session] LastTarget. The planet the mount points
// at is used only when nothing has been chosen, because the mount's
// pointing model can be degrees off (it was ~8 deg that night).
// True once this session has made a choice of its own (a GoTo, an
// object's profile, or the planet at the mount), rather than only
// carrying rig.ini's LastTarget over from an earlier one. The panels
// show a carried-over name; the files do not take it (see targetNow).
static bool g_targetChosenThisSession = false;

static std::string CurrentTargetName(const std::string& gotoTarget,
                                     const std::string& profileName,
                                     const std::string& planetAtMount) {
    static bool        loaded = false;
    static std::string target, lastGoto, lastProfile;
    const std::string ini = raduk::core::RigConfig::PublicIniPath();
    if (!loaded) {
        loaded = true;
        char b[64] = {};
        GetPrivateProfileStringA("Session", "LastTarget", "", b, sizeof(b), ini.c_str());
        target = b;
        lastGoto = gotoTarget;          // what was already there is not news
        lastProfile = profileName;
    }
    auto isGeneric = [](const std::string& n) { return raduk::core::IsGenericProfileName(n); };
    std::string chosen;
    if (gotoTarget != lastGoto)       { lastGoto = gotoTarget;   if (!gotoTarget.empty()) chosen = gotoTarget; }
    if (profileName != lastProfile)   { lastProfile = profileName; if (!isGeneric(profileName)) chosen = profileName; }
    if (chosen.empty() && target.empty() && !planetAtMount.empty()) chosen = planetAtMount;
    if (!chosen.empty()) g_targetChosenThisSession = true;
    if (!chosen.empty() && chosen != target) {
        target = chosen;
        WritePrivateProfileStringA("Session", "LastTarget", target.c_str(), ini.c_str());
    }
    if (!target.empty()) return target;
    return profileName;
}

static void EmergencyStopOnExit() {
    if (g_mountForCrash && g_mountForCrash->IsConnected()) {
        printf("[SAFETY] atexit: sending emergency mount stop\n");
        g_mountForCrash->EmergencyStopFromCrash();   // debt S5: never waits for ever on a lock
    }
}

// Once per process, not once per connect. atexit handlers accumulate,
// and a mount can connect several times a session -- the standard only
// guarantees 32 slots, and registering the same stop thirty times would
// also run it thirty times. Debt S2: shared by the NexStar and ASCOM paths.
static void ArmExitStop() {
    static bool s_exitStopArmed = false;
    if (!s_exitStopArmed) {
        std::atexit(EmergencyStopOnExit);
        s_exitStopArmed = true;
    }
}

static LONG WINAPI CrashHandler(EXCEPTION_POINTERS* ep) {
    Log("\n[CRASH] Exception 0x%08lX at %p\n",
        ep->ExceptionRecord->ExceptionCode,
        ep->ExceptionRecord->ExceptionAddress);
    // 2026-11-09: what it was, and where. 0xE06D7363 is an uncaught C++
    // exception and its address is always RaiseException, so the type,
    // the message and the stack are the only useful facts.
    {
        const std::string what = raduk::core::crash::CxxException(ep->ExceptionRecord);
        if (!what.empty()) Log("[CRASH] Uncaught C++ exception: %s\n", what.c_str());
        Log("[CRASH] Built %s %s. Stack at the throw:\n", __DATE__, __TIME__);
        for (const std::string& f : raduk::core::crash::StackLines())
            Log("[CRASH]   %s\n", f.c_str());
    }
    // Emergency stop mount before crash dump — runaway mount is dangerous
    if (g_mountForCrash && g_mountForCrash->IsConnected()) {
        Log("[CRASH] Sending emergency mount stop...\n");
        g_mountForCrash->EmergencyStopFromCrash();   // debt S5: never waits for ever on a lock
        Log("[CRASH] Mount stopped\n");
    }
    if (g_log) fclose(g_log);
    return EXCEPTION_CONTINUE_SEARCH;
}

// ── Hardware detection ─────────────────────────────────────────
#ifndef RADUK_EMULATOR
// ── Hardware detection ─────────────────────────────────────────
struct HardwareStatus {
    bool cameraFound = false;
    bool eafFound    = false;
    bool mountFound  = false;
    // Where the mount was actually found. A USB-serial adapter's COM
    // number is assigned by Windows and moves between reboots and USB
    // ports, so it is discovered at scan time rather than assumed.
    std::string mountPort;
    bool        mountBusy = false;  // port held by CPWI
    bool AllPresent() const { return cameraFound && eafFound && mountFound; }
};

static HardwareStatus CheckHardware() {
    HardwareStatus s;
    Log("[CHECK] Scanning for hardware...\n");
    int camCount = ASIGetNumOfConnectedCameras();
    s.cameraFound = (camCount > 0);
    Log("[CHECK]   Camera: %s (%d)\n", s.cameraFound ? "OK" : "NOT FOUND", camCount);
    int eafCount = EAFFocuser::GetCount();
    s.eafFound = (eafCount > 0);
    Log("[CHECK]   EAF:    %s (%d)\n", s.eafFound ? "OK" : "NOT FOUND", eafCount);
    // Mount: probe every serial port Windows reports as present and
    // keep the one that answers the NexStar echo. rig.ini's MountPort,
    // when set, is tried first. A port that exists but cannot be
    // opened is CPWI holding the mount, which still counts as found.
    auto scan = raduk::core::FindNexStarPort(raduk::core::RigConfig::Get().mountPort);
    if (scan.found) {
        s.mountFound = true;
        s.mountPort  = scan.port;
        Log("[CHECK]   Mount:  OK (%s responded)\n", scan.port.c_str());
    } else if (scan.busy) {
        s.mountFound = true;
        s.mountPort  = scan.busyPort;
        s.mountBusy  = true;
        Log("[CHECK]   Mount:  OK (%s owned by CPWI)\n", scan.busyPort.c_str());
    } else {
        s.mountFound = false;
        Log("[CHECK]   Mount:  NOT FOUND (probed: %s)\n",
            raduk::core::DescribeProbedPorts(scan).c_str());
    }
    return s;
}

// ── Startup Device Dialog ───────────────────────────────────────
// Shown when hardware scan fails. Lets user choose emulator mode
// or retry after plugging devices in.

struct StartupDlgState {
    HardwareStatus  hw;
    bool            launchEmulator = false;
    bool            launchHardware = false;
    bool            quit           = false;
    HWND            hDlg           = nullptr;
    // Labels for each device
    HWND lblCamera = nullptr, lblEAF = nullptr, lblMount = nullptr;
    HWND lblHint   = nullptr;
};

static void UpdateStartupDeviceLabels(StartupDlgState& s) {
    auto setLbl = [](HWND h, bool ok, const wchar_t* name) {
        if (!h) return;
        wchar_t buf[64];
        swprintf(buf, 64, L"%s  %s", ok ? L"\u2705" : L"\u274C", name);
        SetWindowTextW(h, buf);
    };
    {   // Phase 149.0: the camera's own name, last seen in rig.ini.
        const std::string cn = raduk::core::RigConfig::Get().cameraName;
        const std::wstring wcn(cn.begin(), cn.end());
        setLbl(s.lblCamera, s.hw.cameraFound, (wcn + L" camera").c_str());
    }
    setLbl(s.lblEAF,    s.hw.eafFound,    L"ZWO EAF Focuser");
    {
        wchar_t mountName[64];
        if (s.hw.mountPort.empty()) {
            wcscpy_s(mountName, L"NexStar Mount");
        } else {
            swprintf(mountName, 64, L"NexStar Mount (%hs)", s.hw.mountPort.c_str());
        }
        setLbl(s.lblMount, s.hw.mountFound, mountName);
    }
    if (s.lblHint) {
        if (s.hw.AllPresent())
            SetWindowTextW(s.lblHint, L"All devices found — ready for hardware mode.");
        else
            SetWindowTextW(s.lblHint, L"One or more devices missing. Plug in and retry, or launch in emulator mode.");
    }
    // Enable [Launch Hardware] only when all present
    HWND hHW = GetDlgItem(s.hDlg, 1003);
    if (hHW) EnableWindow(hHW, s.hw.AllPresent() ? TRUE : FALSE);
}

static LRESULT CALLBACK StartupDlgProc(HWND hDlg, UINT msg,
                                        WPARAM wp, LPARAM lp) {
    StartupDlgState* s = nullptr;
    if (msg == WM_NCCREATE) {
        s = reinterpret_cast<StartupDlgState*>(
            reinterpret_cast<CREATESTRUCT*>(lp)->lpCreateParams);
        SetWindowLongPtrW(hDlg, GWLP_USERDATA, (LONG_PTR)s);
        s->hDlg = hDlg;
    } else {
        s = reinterpret_cast<StartupDlgState*>(
            GetWindowLongPtrW(hDlg, GWLP_USERDATA));
    }
    if (!s) return DefWindowProcW(hDlg, msg, wp, lp);
    {   // phase 178.3b: flat button faces and fields
        LRESULT fr = 0;
        if (raduk::gui::flat::HandleButtonsAndFields(msg, wp, lp, fr)) return fr;
    }

    switch (msg) {
        case WM_COMMAND: {
            int id = LOWORD(wp);
            if (id == 1001) { // Retry
                s->hw = CheckHardware();
                UpdateStartupDeviceLabels(*s);
            } else if (id == 1002) { // Start Emulators
                // Always launch build_emu\Release\RadukCapture.exe — that's
                // the only path that has CameraEmulator, EAFEmulator, MountEmulator.
                // If it doesn't exist yet, run build_emulator.bat first.
                wchar_t exePath[MAX_PATH] = {};
                GetModuleFileNameW(nullptr, exePath, MAX_PATH);
                std::wstring dir(exePath);
                auto slash = dir.rfind(L'\\');
                std::wstring repoRoot;
                if (slash != std::wstring::npos) {
                    std::wstring exeDir = dir.substr(0, slash);
                    // exe lives in build\Release\ — go up two levels
                    auto s2 = exeDir.rfind(L'\\');
                    if (s2 != std::wstring::npos) {
                        auto s3 = exeDir.substr(0, s2).rfind(L'\\');
                        repoRoot = (s3 != std::wstring::npos)
                            ? exeDir.substr(0, s2) // build\Release -> build -> repo
                            : exeDir.substr(0, s2);
                        // Try one more level up
                        auto s4 = repoRoot.rfind(L'\\');
                        if (s4 != std::wstring::npos)
                            repoRoot = repoRoot.substr(0, s4);
                    }
                }
                std::wstring emuExe = repoRoot + L"\\build_emu\\Release\\RadukCapture.exe";
                std::wstring buildBat = repoRoot + L"\\build_emulator.bat";

                // Check if emulator exe exists; if not, build it
                if (GetFileAttributesW(emuExe.c_str()) == INVALID_FILE_ATTRIBUTES) {
                    // Show building message
                    if (s->lblHint)
                        SetWindowTextW(s->lblHint,
                            L"Building emulator... this takes ~30 seconds.");
                    // Run build_emulator.bat synchronously
                    SHELLEXECUTEINFOW sei = {}; sei.cbSize = sizeof(sei);
                    sei.fMask = SEE_MASK_NOCLOSEPROCESS;
                    sei.lpVerb = L"open";
                    sei.lpFile = L"cmd.exe";
                    std::wstring args = L"/c \"" + buildBat + L"\"";
                    sei.lpParameters = args.c_str();
                    sei.lpDirectory  = repoRoot.c_str();
                    sei.nShow = SW_SHOW;
                    if (ShellExecuteExW(&sei) && sei.hProcess) {
                        WaitForSingleObject(sei.hProcess, 120000); // 2 min max
                        CloseHandle(sei.hProcess);
                    }
                }

                // Now launch the emulator exe
                if (GetFileAttributesW(emuExe.c_str()) != INVALID_FILE_ATTRIBUTES) {
                    STARTUPINFOW si = {}; si.cb = sizeof(si);
                    PROCESS_INFORMATION pi = {};
                    if (CreateProcessW(emuExe.c_str(), nullptr, nullptr, nullptr,
                            FALSE, 0, nullptr, nullptr, &si, &pi)) {
                        CloseHandle(pi.hProcess); CloseHandle(pi.hThread);
                        s->quit = true; // exit hardware exe cleanly
                    } else {
                        if (s->lblHint)
                            SetWindowTextW(s->lblHint,
                                L"Failed to launch emulator exe. Check build_emu\\Release\\.");
                        return 0; // stay in dialog
                    }
                } else {
                    if (s->lblHint)
                        SetWindowTextW(s->lblHint,
                            L"Build failed. Check build_emulator.bat in the source tree.");
                    return 0;
                }
                DestroyWindow(hDlg);
            } else if (id == 1003) { // Launch Hardware
                s->launchHardware = true;
                DestroyWindow(hDlg);
            } else if (id == 1004) { // Exit
                s->quit = true;
                DestroyWindow(hDlg);
            }
            return 0;
        }
        case WM_CLOSE:
            s->quit = true;
            DestroyWindow(hDlg);
            return 0;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
        case WM_CTLCOLORSTATIC: {
            HDC hdc = (HDC)wp;
            HWND hCtrl = (HWND)lp;
            // Phase 132.3c: tokens, through NV. This dialog is the first
            // window at the telescope, and it painted fixed blue and
            // green whatever night vision was set to.
            SetBkColor(hdc, Theme::NV(Theme::Rgb::DEEP));
            // Colour the device labels: found is Live, missing is Fault
            const COLORREF found   = Theme::NV(Theme::Rgb::GREEN);
            const COLORREF missing = Theme::NV(Theme::Rgb::RED);
            if (hCtrl == s->lblCamera)
                SetTextColor(hdc, s->hw.cameraFound ? found : missing);
            else if (hCtrl == s->lblEAF)
                SetTextColor(hdc, s->hw.eafFound    ? found : missing);
            else if (hCtrl == s->lblMount)
                SetTextColor(hdc, s->hw.mountFound  ? found : missing);
            else
                SetTextColor(hdc, Theme::NV(Theme::Rgb::TEXT));
            return (LRESULT)Theme::Brush(Theme::Rgb::DEEP);
        }
        case WM_CTLCOLORBTN: {
            HDC hdc = (HDC)wp;
            SetBkColor(hdc, Theme::NV(Theme::Rgb::PANEL));
            SetTextColor(hdc, Theme::NV(Theme::Rgb::TEXT));
            return (LRESULT)Theme::Brush(Theme::Rgb::PANEL);
        }
    }
    return DefWindowProcW(hDlg, msg, wp, lp);
}

static bool ShowStartupDialog(HardwareStatus& hwOut) {
    // Phase 132.3c: this runs before the main window restores night
    // vision from rig.ini, so it applies the saved mode itself.
    // Otherwise the first thing on screen at the eyepiece is in day
    // colours.
    Theme::SetNightVision(raduk::core::RigConfig::Get().nightVision);

    // Register window class
    WNDCLASSEXW wc = {};
    wc.cbSize        = sizeof(wc);
    wc.lpfnWndProc   = StartupDlgProc;
    wc.hInstance     = GetModuleHandle(nullptr);
    wc.hCursor       = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = CreateSolidBrush(Theme::NV(Theme::Rgb::DEEP));
    wc.lpszClassName = L"RadukStartupDlg";
    RegisterClassExW(&wc);

    const int DW = 420, DH = 260;
    int sx = GetSystemMetrics(SM_CXSCREEN);
    int sy = GetSystemMetrics(SM_CYSCREEN);

    StartupDlgState state;
    state.hw = hwOut;

    HWND hDlg = CreateWindowExW(
        WS_EX_APPWINDOW,
        L"RadukStartupDlg", L"RadukCapture — Device Check",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU,
        (sx - DW) / 2, (sy - DH) / 2, DW, DH,
        nullptr, nullptr, GetModuleHandle(nullptr), &state);
    if (!hDlg) return false;

    // Fonts
    HFONT fTitle = CreateFontW(-15, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    HFONT fBody  = CreateFontW(-12, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    HFONT fMono  = CreateFontW(-13, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_MODERN, L"Consolas");

    // Title
    HWND hTitle = CreateWindowExW(0, L"STATIC",
        L"RadukCapture  \u00B7  Device Check",
        WS_CHILD | WS_VISIBLE | SS_LEFT,
        16, 12, DW-32, 22, hDlg, nullptr, GetModuleHandle(nullptr), nullptr);
    SendMessage(hTitle, WM_SETFONT, (WPARAM)fTitle, TRUE);

    // Device status labels
    state.lblCamera = CreateWindowExW(0, L"STATIC", L"",
        WS_CHILD | WS_VISIBLE | SS_LEFT,
        28, 46, DW-44, 18, hDlg, nullptr, GetModuleHandle(nullptr), nullptr);
    state.lblEAF = CreateWindowExW(0, L"STATIC", L"",
        WS_CHILD | WS_VISIBLE | SS_LEFT,
        28, 68, DW-44, 18, hDlg, nullptr, GetModuleHandle(nullptr), nullptr);
    state.lblMount = CreateWindowExW(0, L"STATIC", L"",
        WS_CHILD | WS_VISIBLE | SS_LEFT,
        28, 90, DW-44, 18, hDlg, nullptr, GetModuleHandle(nullptr), nullptr);
    // Hint text
    state.lblHint = CreateWindowExW(0, L"STATIC", L"",
        WS_CHILD | WS_VISIBLE | SS_LEFT,
        16, 120, DW-32, 36, hDlg, nullptr, GetModuleHandle(nullptr), nullptr);

    SendMessage(state.lblCamera, WM_SETFONT, (WPARAM)fMono, TRUE);
    SendMessage(state.lblEAF,    WM_SETFONT, (WPARAM)fMono, TRUE);
    SendMessage(state.lblMount,  WM_SETFONT, (WPARAM)fMono, TRUE);
    SendMessage(state.lblHint,   WM_SETFONT, (WPARAM)fBody, TRUE);

    // Buttons
    const int BH = 30, BY = DH - 70, BW = 120;
    HWND hRetry = CreateWindowExW(0, L"BUTTON", L"\u21BA  Retry",
        WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
        16, BY, BW, BH, hDlg, (HMENU)1001, GetModuleHandle(nullptr), nullptr);
    HWND hEmu = CreateWindowExW(0, L"BUTTON", L"\u25B6  Start Emulators",
        WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
        144, BY, 140, BH, hDlg, (HMENU)1002, GetModuleHandle(nullptr), nullptr);
    HWND hHW = CreateWindowExW(0, L"BUTTON", L"\u2705  Launch Hardware",
        WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
        292, BY, 112, BH, hDlg, (HMENU)1003, GetModuleHandle(nullptr), nullptr);
    HWND hExit = CreateWindowExW(0, L"BUTTON", L"\u2716  Exit",
        WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
        DW - 80, BY + 36, 64, 22, hDlg, (HMENU)1004, GetModuleHandle(nullptr), nullptr);

    SendMessage(hRetry, WM_SETFONT, (WPARAM)fBody, TRUE);
    SendMessage(hEmu,   WM_SETFONT, (WPARAM)fBody, TRUE);
    SendMessage(hHW,    WM_SETFONT, (WPARAM)fBody, TRUE);
    SendMessage(hExit,  WM_SETFONT, (WPARAM)fBody, TRUE);

    // Populate initial device status
    UpdateStartupDeviceLabels(state);
    ShowWindow(hDlg, SW_SHOW);

    // Run message loop until dialog is dismissed
    MSG msg = {};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    hwOut = state.hw;
    if (state.launchEmulator) return true;  // true = use emulator
    if (state.launchHardware) return false; // false = use hardware
    return false; // default if quit
}
#endif // !RADUK_EMULATOR

// ── Apply profile ──────────────────────────────────────────────
// Phase 85: what SAVE records and what LOAD applied had drifted apart.
// SAVE captured gain, exposure, gamma, white balance, USB bandwidth,
// high-speed, ROI, binning, bit depth and focus position; LOAD applied
// everything except the last four, so a profile's resolution and bit
// depth were written to disk every time and read back from it never.
// And nothing told the control panel anything, so after a load the
// sliders still showed the previous values -- then nudging one wrote
// that stale value back to the camera and undid the profile.
//
// These hooks close both gaps. They are passed in rather than called
// directly because the format path and the panel both live inside
// RunApp, while this is a free function above it.
struct ProfileApplyHooks {
    // Null leaves the capture format alone. Supplied only for an
    // explicit target selection -- startup must stay at full frame.
    std::function<void(int w, int h, int bits)> setFormat;
    // Null leaves the panel showing whatever it showed before.
    std::function<void(const TargetProfile&)>   syncUi;
    // Phase 95. Null leaves star mode as it was. Told on every profile
    // apply, because whether the star metrics mean anything depends
    // entirely on what the scope is pointed at.
    std::function<void(bool)>                   setStarMode;
    // Phase 100. Null leaves the assistant's clamp where it was. Told
    // on every profile apply, because a DSO rail and a planetary rail
    // differ by four orders of magnitude and an assistant capped at a
    // planetary ceiling cannot expose a deep-sky sub at all.
    std::function<void(const TargetProfile&)>   setAERails;
    // 2026-11-12. True while the centroid tracker holds the mount's axes
    // (hand control tracking off, the app driving the rates): the
    // profile's tracking mode and rate are then left alone, because
    // writing them would switch the hand control's tracking back on
    // underneath the guider. Null means never busy.
    std::function<bool()>                       mountBusy;
};

// ── Phase 95: is this target a star? ─────────────────────────
//
// Decided from the name against the bright-star catalogue the app
// already ships, rather than a new field on TargetProfile. That keeps
// it out of rig.ini and the saved profiles, works identically in the
// emulator and the hardware build, and needs no migration -- and the
// catalogue is exactly the list of things anyone would name a profile
// after when they mean a star.
//
// Leading-substring and case-insensitive, matching how the emulator
// resolves its own targets, so "Vega focus test" is Vega.
static bool TargetIsStar(const std::string& name) {
    if (name.empty()) return false;
    for (int i = 0; i < raduk::sky::kBrightStarCount; ++i) {
        const char* n = raduk::sky::kBrightStars[i].name;
        const size_t len = strlen(n);
        if (name.size() >= len && _strnicmp(name.c_str(), n, len) == 0)
            return true;
    }
    return false;
}

#ifdef RADUK_EMULATOR
// ── Phase 94.2: tell the emulator how big the target really is ──
//
// EMU_TARGETS' radii are constants "at a representative opposition",
// and apparent size is the one property of a planet that is never
// constant: Mars runs 3.5" to 25" across its synodic cycle. The
// ephemeris already computes it from the Earth-planet distance it was
// working out anyway, and tests/planet_apparent_size.cpp already gates
// that the number MOVES correctly over years rather than merely being
// plausible. So there is nothing to build here, only to connect.
//
// Called AFTER SetTargetName, and it reads the name back from the
// camera rather than using the profile's. SetTargetName matches on a
// leading substring, so a profile called "Jupiter - GRS transit"
// resolves to "Jupiter"; the ephemeris needs the exact name, and
// re-implementing that matching here would be a second place for it to
// drift.
//
// The disc radius, not the framing radius. Saturn's rings are drawn as
// a multiple of the globe, so feeding the ring span in would inflate
// the globe to the size of its own rings.
static void EmuApplyApparentSize(raduk::core::ASICamera* cam) {
    if (!cam) return;
    const std::string resolved = cam->TargetName();
    const double jd = raduk::sky::CurrentJD();
    const auto sz = raduk::sky::PlanetApparentSizeAt(resolved, jd);
    // Phase 97.4: this comment used to say "not a planet (a star, the
    // Moon) leaves the table in charge", and for the Moon that was the
    // defect. PlanetApparentSizeAt now covers the Moon and the Sun as
    // well, so the emulator renders them at TONIGHT'S size instead of
    // the 900-arcsec mean radius in the target table -- a figure that
    // cannot follow the 14% swing over an anomalistic month, which is
    // exactly the swing that decides whether a mosaic needs fifteen
    // panels or eighteen.
    //
    // Indoor practice at the wrong apparent size teaches the wrong
    // framing, which is the whole reason the emulator exists.
    //
    // A star still falls through to the table, correctly: it has no
    // disc, and 94.1 renders it as an Airy pattern instead.
    cam->SetTargetAngularRadiusArcsec(
        sz.valid ? (float)(sz.discArcsec * 0.5) : 0.0f);

    // Phase 94.3: the Moon needs which way the sunlight is coming
    // from, which is the one thing that decides where the terminator
    // falls -- and the terminator is the whole reason the Moon is
    // worth rendering as something other than a bright rectangle.
    //
    // MoonRADec reports the phase in the field it reuses for
    // magnitude, 0 new through 0.5 full. Only asked for when the
    // target IS the Moon, because it is a Meeus series and the
    // emulator switches targets on every profile load.
    // 2026-11-15: Mercury, Venus and Mars at tonight's phase, so Venus
    // is a crescent when it is one. The others are drawn full.
    if (resolved == std::string("Mercury") || resolved == std::string("Venus") ||
        resolved == std::string("Mars")) {
        const auto ph = raduk::sky::PlanetPhaseAt(resolved, jd);
        if (ph.valid) {
            cam->SetPlanetPhase((float)ph.phaseAngleDeg, (float)ph.brightLimbPADeg);
            Log("[EMU] %s phase angle %.1f deg, %.0f%% lit, bright limb at PA %.0f deg\n",
                resolved.c_str(), ph.phaseAngleDeg, ph.illuminated * 100.0, ph.brightLimbPADeg);
        }
    } else {
        cam->SetPlanetPhase(0.0f, 90.0f);
    }
    if (resolved == std::string("Moon")) {
        double mra = 0.0, mdec = 0.0, phase = 0.0;
        raduk::sky::MoonRADec(jd, mra, mdec, phase);
        // Phase 125: a scenario needs the same Moon on any date. Near new,
        // the middle of the frame is unlit and nothing can be acquired.
        char ph[16] = {};
        if (GetEnvironmentVariableA("RADUK_EMU_LUNAR_PHASE", ph, 16) > 0) phase = atof(ph);
        cam->SetLunarPhase((float)phase);
        Log("[EMU] Moon phase %.3f (0 new, 0.5 full)\n", phase);
    }
}
#endif

static void ApplyProfile(const TargetProfile& p,
                          ASICamera* cam, EAFFocuser* focuser,
                          IMount* mount, SessionLog& slog,
                          const ProfileApplyHooks& hooks = {}) {
    Log("[PROFILE] Applying: %s\n", p.name.c_str());
    slog.Profile("Applied: %s", p.name.c_str());

    // ── Phase 100: the exposure rails, enforced at last ────────
    //
    // Phase 99 found all four practical limits read by nothing, so a
    // planetary profile could carry 500 ms and the application would
    // not say a word. Said once, here, where every profile change
    // already funnels -- and said rather than refused, because these
    // are practical limits with physical reasons and not hardware
    // bounds. A 500 ms planetary exposure is almost certainly a
    // mistake and just possibly deliberate on a very dim target.
    //
    // The assistant gets the same rail as a hard clamp below. It has
    // no judgement to respect.
    {
        const std::string warn = p.ExposureWarning();
        if (!warn.empty()) {
            Log("[PROFILE] %s\n", warn.c_str());
            slog.Profile("%s", warn.c_str());
        }
    }
    if (hooks.setAERails) hooks.setAERails(p);
    // Phase 95: the star metrics are only meaningful on a star.
    if (hooks.setStarMode) {
        const bool isStar = TargetIsStar(p.name);
        hooks.setStarMode(isStar);
        Log("[PROFILE] Star focus metrics %s\n", isStar ? "ON" : "off");
    }
#ifdef RADUK_EMULATOR
    // Render what the profile actually names. Every profile change
    // funnels through here, so this covers the startup load and every
    // later switch without a second wiring point to forget.
    // RADUK_EMU_TARGET, the bench override, holds through profile
    // changes too: a scenario can then point at a star that is up at
    // any hour and still be shown, say, Saturn.
    if (cam) {
        char ov[32];
        if (GetEnvironmentVariableA("RADUK_EMU_TARGET", ov, 32) > 0)
            cam->SetTargetName(ov, TargetIsStar(ov));
        else
            cam->SetTargetName(p.name, TargetIsStar(p.name));
        EmuApplyApparentSize(cam);
    }
#endif
    if (cam && cam->IsOpen()) {
        cam->SetGain(p.gain); cam->SetExposure(p.exposureMs);
        cam->SetGamma(p.gamma); cam->SetWhiteBalance(p.wbRed, p.wbBlue);
        cam->SetUSBBandwidth(p.usbBandwidth); cam->SetHighSpeedMode(p.highSpeed);
    }
    if (focuser && focuser->IsOpen()) {
        // Phase 161.0a: a profile's saved position is a number from
        // another night. It is applied only when the focuser accepts it
        // (position read, in range, within FocuserMaxTravelSteps).
        if (focuser->MoveTo(p.focusPosition)) {
            slog.Focuser("GoTo %d", p.focusPosition);
        } else {
            Log("[PROFILE] Focus position %d not applied: %s\n", p.focusPosition,
                focuser->LastRefusal().c_str());
            slog.Focuser("Profile's focus position %d not applied: %s", p.focusPosition,
                         focuser->LastRefusal().c_str());
        }
    }
    if (mount && mount->IsConnected() && hooks.mountBusy && hooks.mountBusy()) {
        Log("[PROFILE] Tracking mode and rate left alone: guiding holds the mount\n");
    } else if (mount && mount->IsConnected()) {
        IMount::TrackingMode mode = IMount::ALT_AZ;
        if (p.trackingMode == "off")      mode = IMount::OFF;
        if (p.trackingMode == "eq_north") mode = IMount::EQ_NORTH;
        if (p.trackingMode == "eq_south") mode = IMount::EQ_SOUTH;
        mount->SetTrackingMode(mode);

        // ── Phase 97: the rate, which is not the mode ──────────
        //
        // AFTER SetTrackingMode, not before: that call writes the
        // Tracking property, and a driver may ignore a rate written
        // while tracking is off.
        //
        // Why it is here. ASCOMMount wrote the literal 0 -- sidereal
        // -- at two sites, including on every GoTo, with the comment
        // "DriveRates: 0=Sidereal, 1=Lunar, 2=Solar" beside it. The
        // Moon moves 13.176 deg/day east against the stars, so a
        // sidereal mount loses it at 0.55 arcsec/s, which on this
        // rig is 2.7 px/s.
        //
        // That is NOT a smear problem: 20 ms of exposure is 0.05 px,
        // and a 60-second run drifts 4% of the frame, which the
        // stacker aligns out. It is a MOSAIC problem. The Moon is
        // 2.4 frames wide and 4.2 tall here, so it needs eighteen
        // panels, which is about eight minutes, which is 277 arcsec
        // of drift against a 156-arcsec overlap at 20%. The drift
        // exceeds the whole overlap by 1.8x and the mosaic does not
        // close. See src/sky/MosaicPlan.h.
        if (mode != IMount::OFF) {
            const IMount::TrackingRate want =
                IMount::RateForTarget(p.name.c_str());
            if (want != IMount::RATE_SIDEREAL) {
                // Reported either way. A caller that believes it has
                // lunar rate will plan a mosaic that cannot close, so
                // a refusal has to be visible rather than swallowed.
                const bool got = mount->SetTrackingRate(want);
                Log("[PROFILE] %s rate: %s\n",
                    want == IMount::RATE_LUNAR ? "lunar" : "solar",
                    got ? "set" : "REFUSED by backend, still sidereal");
                if (got) slog.Mount("Tracking rate: %s",
                                    want == IMount::RATE_LUNAR ? "lunar"
                                                               : "solar");
            } else {
                // Back to sidereal when leaving the Moon or the Sun.
                // Without this, selecting Jupiter after the Moon would
                // keep lunar rate and drift the planet out at
                // 0.55 arcsec/s -- a bug introduced by the fix.
                mount->SetTrackingRate(IMount::RATE_SIDEREAL);
            }
        }
    }
    // Format after the control writes: it stops and restarts the capture
    // thread, and the gain/exposure values set above survive that.
    // Phase 149.0: a size of 0 is "the full sensor", whatever camera it is.
    if (hooks.setFormat) {
        const auto& rgc = raduk::core::RigConfig::Get();
        const int w = p.roiWidth  > 0 ? p.roiWidth  : rgc.cameraWidth;
        const int h = p.roiHeight > 0 ? p.roiHeight : rgc.cameraHeight;
        hooks.setFormat(w, h, raduk::core::BitDepthOf(p.imgType));
    }
    // Last, so the panel describes the state everything above left.
    if (hooks.syncUi) hooks.syncUi(p);
}

// ── Application core ───────────────────────────────────────────
static int RunApp(bool useEmulator) {
    // Debt C4 (core/WorkerSet.h): every side job of the window runs here
    // and is joined in Cleanup before any device closes. Declared first,
    // so its destructor (a backstop) runs last.
    raduk::core::WorkerSet workers;

    // Window covers the full screen. The control panel is a WS_CHILD
    // positioned at the right edge (clientW - PANEL_WIDTH).
    // Preview renders to (0, 0, clientW - PANEL_WIDTH, clientH).
    const int screenW  = GetSystemMetrics(SM_CXSCREEN);
    const int screenH  = GetSystemMetrics(SM_CYSCREEN);

    Log("==============================================\n");
    Log("  RADUKCAPTURE v%s%s %s  (commit %s, built %s %s) %s\n",
        RADUK_VERSION_A, RADUK_BUILD_A, RADUK_STAGE, RADUK_COMMIT_A, __DATE__, __TIME__,
        useEmulator ? "[EMULATOR]" : "");
    Log("==============================================\n\n");

    // 2026-12-12: an exe older than its checkout says so (core/BuildFreshness.h).
    // The owner saw "newer panels in the emulator": both builds compile the same
    // panels, but nothing rebuilt the hardware exe after a pull.
    raduk::core::freshness::Result buildFresh;
    bool buildFreshEmuDir = false;
    {
        wchar_t exePath[MAX_PATH] = {};
        GetModuleFileNameW(nullptr, exePath, MAX_PATH);
        std::wstring exeDir(exePath);
        const auto slash = exeDir.find_last_of(L"\\/");
        if (slash != std::wstring::npos) exeDir = exeDir.substr(0, slash);
        buildFreshEmuDir = exeDir.find(L"build_emu") != std::wstring::npos;
        buildFresh = raduk::core::freshness::CheckExeDir(RADUK_COMMIT_A, std::filesystem::path(exeDir));
        Log("[BUILD] %s: %s\n",
            buildFresh.state == raduk::core::freshness::State::Stale   ? "OUT OF DATE" :
            buildFresh.state == raduk::core::freshness::State::Current ? "current" : "not checked",
            buildFresh.why.c_str());
    }

    // 2026-12-15: the temperature unit chosen in Settings, before any window
    // shows a temperature. Fahrenheit unless rig.ini [Rig] TempUnit says C.
    {
        char tu[8] = {};
        GetPrivateProfileStringA("Rig", "TempUnit", "F", tu, sizeof(tu),
                                 raduk::core::RigConfig::PublicIniPath().c_str());
        raduk::core::SetTempUnit(raduk::core::ParseTempUnit(tu));
        Log("[SETTINGS] temperature unit: %s\n",
            raduk::core::TempUnitKey(raduk::core::CurrentTempUnit()));
    }
    // Phase 217.0: the frame after a slew to a planet. Full unless rig.ini
    // [Rig] SlewFrame says ProfileROI (core/SlewFrame.h).
    raduk::core::SlewFrameMode slewFrameMode = raduk::core::SlewFrameMode::Full;
    {
        char sf[32] = {};
        GetPrivateProfileStringA("Rig", "SlewFrame", "Full", sf, sizeof(sf),
                                 raduk::core::RigConfig::PublicIniPath().c_str());
        slewFrameMode = raduk::core::ParseSlewFrame(sf);
        Log("[SETTINGS] frame after a slew to a planet: %s\n",
            raduk::core::SlewFrameKey(slewFrameMode));
    }
    raduk::core::SlewFrameHold slewHold;

    SessionLog slog;
    slog.Open();
    slog.System("Started -- %s", useEmulator ? "EMULATOR" : "HARDWARE");

    // ── Phase 196.0: the telemetry database ───────────────────
    // One SQLite file every feature writes to with the same session, run
    // and time keys, kept forever in TelemetryDir (core/Telemetry.h), so
    // tuning data outlives the SERs. THE EMULATOR NEVER WRITES IT (the
    // owner, 2026-12-05): nothing is opened and no sink installed, so every
    // Emit in core code is a no-op. A missing drive spools to the data root.
    namespace tel = raduk::core::telemetry;
    std::unique_ptr<tel::Store> telemetryStore;
    std::atomic<bool> telemetryQuit{false};
    std::thread telemetryBackup;
    if (!useEmulator) {
        const long long sid = tel::UtcMsNow();
        tel::SessionIdRef() = sid;
        const std::string telDb = raduk::core::Paths::TelemetryDir() + "\\telemetry.db";
        telemetryStore = std::make_unique<tel::Store>(std::make_unique<tel::SqliteBackend>(telDb),
                                                      raduk::core::Paths::TelemetrySpool(), sid);
        telemetryStore->Start();
        tel::InstallSink([st = telemetryStore.get()](tel::Record&& r) { st->Post(std::move(r)); });
        // Phase 196.2: each run's pixel samples go beside the database.
        tel::SamplesRootRef() = raduk::core::Paths::TelemetryDir() + "\\samples";
        tel::Emit(tel::SessionStart(sid, RADUK_VERSION_A, "sky"));
        Log("[TELEMETRY] %s, session %lld\n", telDb.c_str(), sid);
        // The second copy (owner-approved): at most once a day, a minute
        // after launch, in the background so neither start nor exit waits
        // on copying a large file to the other drive.
        telemetryBackup = std::thread([telDb, &telemetryQuit] {
            raduk::core::NameThisThread(L"TelemetryBackup");
            for (int k = 0; k < 60 && !telemetryQuit; ++k) std::this_thread::sleep_for(std::chrono::seconds(1));
            if (telemetryQuit) return;
            namespace fs = std::filesystem;
            std::error_code ec;
            const fs::path b1 = fs::path(raduk::core::Paths::TelemetryBackup()) / "telemetry_backup_1.db";
            if (fs::exists(b1, ec)) {
                const auto age = fs::file_time_type::clock::now() - fs::last_write_time(b1, ec);
                if (!ec && age < std::chrono::hours(20)) return;
            }
            std::string why;
            if (tel::BackupDatabase(telDb, raduk::core::Paths::TelemetryBackup(), why))
                Log("[TELEMETRY] backed up to %s\n", b1.string().c_str());
            else
                Log("[TELEMETRY] backup not made: %s\n", why.c_str());
        });
    } else {
        Log("[TELEMETRY] off: the emulator never writes telemetry\n");
    }

    // ── Profiles ───────────────────────────────────────────────
    ProfileManager profiles;
    profiles.Init();
    Log("[INIT] %d profiles loaded\n", (int)profiles.Profiles().size());

    // ── Camera ─────────────────────────────────────────────────
    // DeviceFactory.h swaps ASICamera↔CameraEmulator at compile time.
    // Emulator build: Open() always succeeds, no SDK needed.
    // Hardware build running as emulator (useEmulator=true): also skip SDK check.
#ifndef RADUK_EMULATOR
    if (!useEmulator) {
        auto cameras = EnumerateCameras();
        if (cameras.empty()) {
            MessageBoxA(nullptr, "No cameras detected.", "RadukCapture", MB_ICONERROR);
            return 1;
        }
    }
#endif // RADUK_EMULATOR
    // Phase 66: resolve the observing site before anything consumes it.
    // Order matters -- an explicit rig.ini entry always wins, and only
    // a genuinely unknown site reaches out to Windows. The mount is
    // asked later, on connect, because it is not open yet here.
    {
        auto& rig = raduk::core::RigConfig::Get();
        if (rig.SiteIsSet()) {
            Log("[INIT] Site: %.1f%c %.1f%c (%s)\n",
                rig.siteLatDeg < 0 ? -rig.siteLatDeg : rig.siteLatDeg,
                rig.siteLatDeg < 0 ? 'S' : 'N',
                rig.siteLonDeg < 0 ? -rig.siteLonDeg : rig.siteLonDeg,
                rig.siteLonDeg < 0 ? 'W' : 'E',
                rig.siteSource.empty() ? "manual" : rig.siteSource.c_str());
        } else {
            Log("[INIT] Site unknown - asking Windows Location\n");
            auto fix = raduk::core::QueryWindowsLocation();
            if (fix.valid) {
                rig.AdoptSite(fix.latDeg, fix.lonDeg,
                              fix.hasElev ? fix.elevM
                                          : raduk::core::RigConfig::UNKNOWN_ELEV,
                              "windows");
                Log("[INIT] Site from Windows Location (+/-%.0f m)\n",
                    fix.accuracyM);
            } else {
                Log("[INIT] Windows Location: %s\n", fix.status.c_str());
                // Opportunistic: a USB GPS dongle is just another serial
                // port, and the scanner already enumerates them. Passive
                // listen only -- nothing is written to a port that might
                // belong to someone else's device.
                raduk::core::GpsFix g;
                if (raduk::core::FindGpsFix(g)) {
                    rig.AdoptSite(g.latDeg, g.lonDeg,
                                  g.hasElev ? g.elevM
                                            : raduk::core::RigConfig::UNKNOWN_ELEV,
                                  "gps");
                } else {
                    // Still not fatal: the mount is asked on connect.
                    Log("[INIT] No GPS receiver found either\n");
                }
            }
        }
    }

    // Phase 153.0: the devices and the frame pipeline live in AppCore, the
    // composition root a headless test also builds. The references below
    // keep their old names, so the rest of RunApp is unchanged.
    raduk::app::AppCore core;
    // What the core says goes to the log; status and toasts follow once
    // the panel and the notification bar exist.
    struct MainUiSink final : raduk::app::IUiSink {
        std::function<void(const std::string&, const std::string&)> status;
        std::function<void(raduk::app::ToastLevel, const std::string&)> toast;
        void Status(const std::string& a, const std::string& t) override { if (status) status(a, t); }
        void Toast(raduk::app::ToastLevel l, const std::string& t) override { if (toast) toast(l, t); }
        void Line(const std::string& t) override { Log("%s", t.c_str()); }
    };
    static MainUiSink mainUi;
    core.SetUi(&mainUi);

    // Phase 162: the Moon map. Declared this early because RECORD and the
    // GoTo panel's callbacks have to know about it, as RECORD knows about
    // a sequence; its hooks are set where the lock, autofocus and RECORD
    // it drives all exist.
    raduk::app::MoonMapController moonMap(mainUi);
    // Phase 163: the Tonight tab's night plan for planets and stars. Its
    // hooks are set beside the Moon map's, for the same reason.
    raduk::app::NightPlanController nightPlan(mainUi);
    // A recording made for a section is filed under the section: by a
    // run, or by a person who went to one with the map's GOTO.
    struct MoonRec {
        bool        on = false;       // the next recording is a section's
        std::string prefix, dir;
        std::string armed;            // GOTO went here; RECORD files it
        std::string manual;           // the section a hand recording is of
        bool        donePending = false, doneNormal = false;
        std::string donePath;
    } moonRec;
    // Phase 162h: where on the Moon the recording in hand was pointed,
    // worked out as it starts (the observation record carries it), and
    // handed to the map when the writer says it is done. The completion
    // arrives on the writer's thread, hence the lock.
    struct MoonFp {
        std::mutex  mx;
        bool        have = false;
        raduk::sky::LunarFootprint fp;
        bool        donePending = false, doneNormal = false;
        std::string donePath;
    } moonFp;
    // A frame of w x h at this binning, pointed at ra/dec (J2000) now.
    // Set beside the Moon map's hooks, which own the Moon's geometry.
    std::function<raduk::sky::LunarFootprint(double, double, int, int, int)> moonFootprintNow;
    // Phase 216: frames matched against the WAC map every MoonAnchorEverySec,
    // for measured footprints and a hold on a place (app/MoonAnchor.h).
    raduk::app::MoonAnchor moonAnchor;
    const bool moonAnchorOn = GetPrivateProfileIntA("Rig", "MoonAnchor", 1,
                                  raduk::core::RigConfig::PublicIniPath().c_str()) != 0;
    {
        auto iniD = [](const char* key, double def) {
            char b[32] = {};
            GetPrivateProfileStringA("Rig", key, "", b, sizeof(b),
                                     raduk::core::RigConfig::PublicIniPath().c_str());
            return b[0] ? atof(b) : def;
        };
        raduk::app::MoonAnchor::Config mc;
        mc.everySec     = (std::max)(5.0, iniD("MoonAnchorEverySec", 15.0));
        mc.agreeArcsec  = (std::max)(5.0, iniD("MoonAnchorAgreeArcsec", 30.0));
        mc.holdTolPx    = (std::max)(5.0, iniD("MoonHoldTolPx", 25.0));
        mc.rampPxPerSec = (std::max)(2.0, iniD("MoonHoldRampPxPerSec", 25.0));
        moonAnchor.SetConfig(mc);
    }

    // Phase 157.3: each device's model, firmware, SDK and serial, in the
    // session log a night is read from (docs/QUALIFICATION.md).
    auto logIdentity = [&](char kind, const raduk::core::DeviceIdentity& id) {
        const std::string d = raduk::core::DescribeIdentity(id);
        Log("[INIT] Identity (%c): %s\n", kind, d.c_str());
        if (kind == 'C')      slog.Camera("Identity: %s", d.c_str());
        else if (kind == 'F') slog.Focuser("Identity: %s", d.c_str());
        else                  slog.Mount("Identity: %s", d.c_str());
    };

    auto& cam = core.cam;
    if (!cam.Open(0)) {
        if (!useEmulator)
            MessageBoxA(nullptr, "Failed to open camera.", "RadukCapture", MB_ICONERROR);
        if (!useEmulator) return 1;
        Log("[INIT] Camera open skipped (emulator mode)\n");
    } else {
        Log("[INIT] Camera: %s\n", cam.Name().c_str());
        slog.Camera("Opened: %s", cam.Name().c_str());
        logIdentity('C', cam.Identity());
        // Phase 149.0: the camera describes itself; remember it, so the
        // plate scale, the full-sensor size and every label follow it.
        const CameraInfo ci = cam.Describe();
        raduk::core::RigConfig::Get().NoteCamera(ci.name, ci.maxWidth, ci.maxHeight,
                                                 ci.pixelSizeUm, ci.isColor);
    }
    Log("[INIT] Imaging train: %s\n", raduk::core::RigConfig::Get().Train().Describe().c_str());

    // Full sensor at startup: the widest field, and the one to come back
    // to. roiBits tracks what the camera actually gave us -- before this
    // was tracked, every call site simply asserted RAW8, and the 16-bit
    // the DSO profile asks for was silently discarded.
    // Phase 88: come back where we left off. Full frame 8-bit remains
    // the fallback for a first run or an upgrade, so nothing changes for
    // a rig that has never stored a session.
    int roiWidth  = raduk::core::RigConfig::Get().cameraWidth;    // phase 149.0: the camera's
    int roiHeight = raduk::core::RigConfig::Get().cameraHeight;   // full sensor
    int roiBits = 8;
    {
        const auto& rgs = raduk::core::RigConfig::Get();
        if (rgs.HasLastFormat()) {
            roiWidth  = rgs.lastRoiWidth;
            roiHeight = rgs.lastRoiHeight;
            roiBits   = (rgs.lastBitDepth == 16) ? 16 : 8;
        }
    }
    const int reqW = roiWidth, reqH = roiHeight, reqBits = roiBits;
    cam.SetRegion(roiWidth, roiHeight, 1,
                  roiBits == 16 ? ImageType::Raw16 : ImageType::Raw8);
    // Read back what the camera accepted rather than trusting the request.
    {
        int aW=roiWidth,aH=roiHeight,aB=1; ImageType aT=ImageType::Raw8;
        cam.GetRegion(aW,aH,aB,aT);
        roiWidth=aW; roiHeight=aH;
        roiBits = (aT == ImageType::Raw16) ? 16 : 8;
    }
    Log("[FORMAT] startup -> %dx%d %d-bit (requested %dx%d %d-bit, %s)\n",
        roiWidth, roiHeight, roiBits, reqW, reqH, reqBits,
        raduk::core::RigConfig::Get().HasLastFormat()
            ? "restored from last session" : "first run default");
    // Sensor-absolute origin of the current ROI. Centroids and rubber-band
    // selections are ROI-relative, so every crop must add this offset —
    // without it, a second acquisition cycle (ROI still cropped from the
    // first) placed the new crop at the wrong sensor position.
    // The ASI SDK centres a ROI when no start position is set; seed to match.
    bool followGaveUp = false;   // Phase 107: until the button is pressed again
    // 2026-12-12: where the target sits inside a box waiting to be
    // applied (frame pixels), and which sensor edges have been said.
    struct { bool valid = false; float x = 0.f, y = 0.f; } boxCentre;
    raduk::core::RoiEdgeWatch followEdge;
    raduk::core::FollowHandoff followHandoff;   // 2026-12-12: the warm handoff
    raduk::core::RoiFollowLink::Mode followMode =
        raduk::core::RoiFollowLink::Mode::Unknown;   // Phase 109: what was last logged
    raduk::core::RelockState relock;                                     // Phase 202.2: lock again after a hand-back
    std::atomic<double> relockGoToStart{0.0}, relockGoToArrive{0.0};     // Phase 202.2: no relock mid-GoTo
    int roiStartX = ((cam.MaxWidth()  - roiWidth)  / 2 / 8) * 8;
    int roiStartY = ((cam.MaxHeight() - roiHeight) / 2 / 2) * 2;
    // Phase 88: last session's values, falling back to the old
    // hardcoded defaults when nothing has been stored yet. These used to
    // overwrite the rig unconditionally, so a night of tuning was lost on
    // every relaunch unless it had been saved into a profile first.
    {
        const auto& rgs = raduk::core::RigConfig::Get();
        // Per field, not one flag. RigConfig rejects each stored value
        // on its own merits, so a session can come back with a good gain
        // and no usable USB figure -- which is exactly what a session
        // saved on the emulator does, since it discards that control.
        const int   g  = rgs.lastGain       >= 0    ? rgs.lastGain  : 100;
        const double e = rgs.lastExposureMs >  0.0f ? (double)rgs.lastExposureMs : 8.0;
        const int   gm = rgs.lastGamma      >= 0    ? rgs.lastGamma : 50;
        const int   wr = rgs.lastWbRed      >= 0    ? rgs.lastWbRed : 52;
        const int   wb = rgs.lastWbBlue     >= 0    ? rgs.lastWbBlue: 47;
        const int   ub = rgs.lastUsb        >= 0    ? rgs.lastUsb   : 80;
        cam.SetGain(g); cam.SetExposure(e); cam.SetGamma(gm);
        cam.SetWhiteBalance(wr, wb);
        cam.SetUSBBandwidth(ub);
        cam.SetHighSpeedMode(true);
        Log("[CAMERA] startup -> gain=%d exp=%.2fms gamma=%d wb=%d/%d usb=%d (%s)\n",
            g, e, gm, wr, wb, ub,
            rgs.HasLastCamera() ? "restored" : "first run default");
    }

    // ── EAF ────────────────────────────────────────────────────
    auto& focuser   = core.focuser;     // phase 153.0: owned by AppCore
    // Phase 157.0e: the last position, saved after every completed move
    // and checked on every open (FocuserTrust.h). Set before any Open.
    focuser.SetPositionMemory(raduk::core::Paths::Data() + "\\focuser_position.ini");
    raduk::core::FocuserRecovery focuserRecovery;   // when to re-open after an unplug
    bool focuserLost = false;                        // reads failed; re-opening
    auto& autofocus = core.autofocus;
    // Up here because the observation record states its mode.
    auto& ae        = core.ae;
    // Phase 112's wait for AE before the sweep is in AppCore's
    // AutofocusController (phase 153.1): core.afCtl.
    // Phase 139: after every connect. Which backlash figure, and where it
    // came from; the EAF's own compensation set to 0 so it is not applied
    // on top of ours (EAFFocuser::Close puts it back); one-sided moves.
    auto configureFocuser = [&]() {
        if (!focuser.IsOpen()) return;
        const auto& rig = raduk::core::RigConfig::Get();
        const int fw = focuser.GetBacklash();
        const char* src = "";
        const int b = raduk::core::ResolveBacklash(rig.focuserBacklashSteps, fw, &src);
        if (fw > 0) focuser.SetBacklash(0);
        // Phase 161.2: one-sided moves go past by the overshoot, which has
        // only to exceed the slack; the backlash figure keeps its one job,
        // the coarse result's half-backlash shift.
        const char* ovSrc = "";
        const int ov = raduk::core::ResolveOvershoot(rig.focuserOvershootSteps, b, &ovSrc);
        focuser.SetApproachBacklash(rig.focuserOneSidedMoves ? ov : 0);
        const int finalDir = rig.focuserFinalDirection == "in" ? -1 : 1;
        focuser.SetApproachDirection(finalDir);
        focuser.SetMaxTravel(rig.focuserMaxTravelSteps);   // phase 161.0a
        Log("[FOCUS] one command may travel %d steps (FocuserMaxTravelSteps%s)\n",
            rig.focuserMaxTravelSteps, rig.focuserMaxTravelSteps > 0 ? "" : ": guard off");
        raduk::core::AutofocusParams ap;
        ap.backlash = b;
        ap.overshoot = ov;
        ap.finalDir = finalDir;
        ap.fineStage = rig.autofocusFineStage;
        ap.fineBatches = rig.autofocusFineBatches;          // 2026-12-13
        ap.fineBatchGapMs = rig.autofocusFineBatchGapMs;
        ap.verifyAlways = rig.autofocusVerifyAlways;
        ap.refineAsymFit = rig.autofocusRefineFit == "asymmetric";
        ap.refineWalkSteps = rig.autofocusWalkSteps;   // phase 198.6
        Log("[FOCUS] REFINE walks toward focus when its probes slope with no peak: %s (AutofocusWalkSteps)\n",
            rig.autofocusWalkSteps > 0 ? (std::to_string(rig.autofocusWalkSteps) + " steps at most").c_str() : "off");
        ap.mechRepeatSteps = rig.focuserRepeatSteps;
        Log("[FOCUS] fine pass frames in %d batch(es) %d ms apart (AutofocusFineBatches); REFINE fit %s "
            "(AutofocusRefineFit); verify after every sweep %s (AutofocusVerifyAlways); focuser repeatability %s\n",
            ap.fineBatches, ap.fineBatchGapMs, rig.autofocusRefineFit.c_str(), ap.verifyAlways ? "ON" : "OFF",
            rig.focuserRepeatSteps >= 0 ? (std::to_string(rig.focuserRepeatSteps) + " steps (FocuserRepeatSteps)").c_str()
                                        : "not measured (FocuserRepeatSteps)");
        ap.exposureWindowMs = raduk::core::AF_EXPOSURE_WINDOW_MS;   // phase 161
        // Phase 161.5b: the fine pass's channel, from rig.ini and the camera.
        core.SetAutofocusChannel(rig.autofocusChannel == "green",
                                 cam.IsOpen() ? cam.Describe().bayer : raduk::core::BayerPattern::None);
        Log("[FOCUS] fine pass scores %s (AutofocusChannel)\n",
            core.AutofocusChannel() == raduk::core::EdgeChannel::Luminance ? "luminance, all four sites" : "the green sites");
        // Phase 198.1: REFINE's critical focus zone, and which AUTO FOCUS runs.
        {
            const double fRatio = rig.Train().FocalRatio(rig.apertureMm);
            Log("[FOCAL] REFINE's focus zone uses f/%.2f: %s\n", fRatio, rig.Train().FocalLine().c_str());
            double calZone = 0.0;
            const std::string cpath = raduk::core::Paths::Root() + "\\focus_calibration.ini";
            FILE* cf = nullptr;
            if (fopen_s(&cf, cpath.c_str(), "rb") == 0 && cf) {
                std::string text;
                char buf[4096];
                size_t got = 0;
                while ((got = fread(buf, 1, sizeof buf, cf)) > 0 && text.size() < (1u << 20)) text.append(buf, got);
                fclose(cf);
                calZone = raduk::core::refine::NewestCalibratedZone(text);
            }
            const raduk::core::refine::Zone zone = raduk::core::refine::ResolveZone(fRatio, calZone, rig.focusZoneSteps);
            ap.refineZoneSteps = zone.steps;
            ap.refineZoneSource = zone.source;
            // 2026-12-13: what a step is, for the three-part error: the
            // calibrated zone when there is one, else the mechanical estimate.
            if (calZone >= 4) {
                ap.umPerStep = zone.fullUm / calZone;
                ap.umPerStepRel = -1.0;   // the calibration records no uncertainty
                ap.umPerStepSource = "CALIBRATE FOCUS";
            }
            core.afCtl.SetRefineMode(rig.autofocusMode != "sweep");
            Log("[FOCUS] AUTO FOCUS runs %s (AutofocusMode); critical focus zone %d steps at f/%.1f (%.0f um, %s)\n",
                rig.autofocusMode != "sweep" ? "REFINE, for a planet already in focus" : "the wide sweep",
                zone.steps, fRatio, zone.fullUm, zone.source.c_str());
        }
        autofocus.SetParams(ap);
        Log("[FOCUS] every move ends %s (FocuserFinalDirection); fine pass %s (AutofocusFineStage)\n",
            finalDir > 0 ? "outward, rising numbers" : "inward, falling numbers",
            rig.autofocusFineStage ? "ON" : "OFF");
        Log("[FOCUS] overshoot %d steps, from %s\n", ov, ovSrc);
        Log("[FOCUS] backlash %d steps, from %s; EAF firmware had %d%s; one-sided moves %s\n",
            b, src, fw, fw > 0 ? " (set to 0 while connected)" : "",
            rig.focuserOneSidedMoves ? "ON" : "OFF");
    };
#ifdef RADUK_EMULATOR
    focuser.Open(0);
    Log("[INIT] EAF emulated — pos=%d\n", focuser.GetPosition());
    logIdentity('F', focuser.Identity());
    {
        // RADUK_EMU_FOCUS_SLACK=N: N steps of knob slack, so the same step
        // number reached from opposite sides is two focus positions, as
        // the owner saw on the rig (phase 139). 0 by default.
        char fs[32];
        if (GetEnvironmentVariableA("RADUK_EMU_FOCUS_SLACK", fs, 32)) {
            focuser.SetSimulatedSlack(atoi(fs));
            Log("[INIT] EAF emulated slack: %d steps\n", atoi(fs));
        }
    }
#else
    if (useEmulator) {
        // Runtime emulator mode in hardware build — EAFEmulator not available,
        // just skip; focuser stays closed and all focuser calls are guarded by IsOpen()
        Log("[INIT] EAF: skipped (emulator mode)\n");
    } else if (EAFFocuser::GetCount() > 0) {
        if (focuser.Open(0)) {
            Log("[INIT] EAF OK pos=%d\n", focuser.GetPosition());
            logIdentity('F', focuser.Identity());
        } else Log("WARNING: EAF open failed.\n");
    }
#endif // RADUK_EMULATOR

    // Phase 9: wire autofocus routine to focuser
    autofocus.SetFocuser(&focuser);
    configureFocuser();
    // Send the V-curve to raduk_log.txt as well as the console, so a focus
    // run can be judged after the fact instead of only while watching it.
    autofocus.SetLogger([](const char* s) { Log("%s", s); });
    // ── Phase 46: choosing a mount, more than once ─────────────
    //
    // This used to run straight-line at startup and never again, which
    // is why it reads as a script rather than a function. It has to be
    // callable twice now: a reconnect is not Connect() on the same
    // object, because the right answer may have changed since launch --
    // CPWI started, so ASCOM is now correct where NexStar direct was,
    // or the hand control came up on a different COM port, since
    // Windows assigns those by which socket the cable landed in.
    //
    // So it picks again, and returns a NEW backend. The proxy below is
    // what everything else holds, so a new backend does not strand the
    // tracker, the GoTo panel, the sky maps or the mount controller.
    auto& mountProxy = core.mountProxy;   // phase 153.0: owned by AppCore
    bool startInRCControl = false;
    // Phase P5.3: set when a simulator is standing in for a real
    // mount on the HARDWARE path, which is the case worth warning
    // about -- an emulator build says what it is everywhere else, so
    // it leaves this false on purpose.
    //
    // Lives out here because connectMountBackend runs once before the
    // notification bar exists and again on every reconnect, long
    // after it does.
    bool mountIsSimulated = false;

    auto connectMountBackend = [&]() -> std::unique_ptr<IMount> {
        std::unique_ptr<IMount> mountPtr;
        // Cleared on every fresh choice, not just on the ASCOM path.
        // Set only where it becomes true, this stayed true after a
        // reconnect fell through from a pinned simulator to the hand
        // control, and the warning outlived the thing it warned about.
        mountIsSimulated = false;

#ifdef RADUK_EMULATOR
    {
        // 2026-11-12: the emulated mount behaves like the measured 8SE
        // unless RADUK_EMU_NEXSTAR=0. Guiding has driven the azimuth and
        // altitude motors itself since 2026-11-07, and the older model
        // moves RA and Dec, so its first calibration always failed ("an
        // axis did not follow its rate command") while the same code
        // held Saturn at 1-2" on the rig (tests/tracking_emulator.cpp).
        if (!getenv("RADUK_EMU_NEXSTAR")) _putenv("RADUK_EMU_NEXSTAR=1");
        auto* em = new raduk::core::MountEmulator();
        em->Connect("EMU");
        mountPtr.reset(em);
        startInRCControl = true;
        Log("[INIT] Mount: emulated\n");
        logIdentity('M', {"NexStar emulator", "emulated", "emulated", ""});
    }
#else
    if (useEmulator) {
        // Runtime emulator mode — use a null mount (no mount emulator in hardware build)
        // All mount calls are guarded by mount->IsConnected()
        Log("[INIT] Mount: skipped (emulator mode)\n");
        startInRCControl = false;
    } else {
        // Try ASCOM first (CPWI running)
        std::string ascomProgId = ASCOMMount::FindCPWIDriver();
        if (!ascomProgId.empty()) {
            auto* am = new ASCOMMount();
            // The simulator rejection belongs to DISCOVERY, not to a
            // driver the owner named in rig.ini; AcceptConnectedDriver
            // holds that policy and tests/ascom_driver_choice.cpp
            // gates it. Pinning a simulator is the only way to drive
            // the generic ASCOM path without a mount on the desk, and
            // this line used to refuse it.
            const bool pinned = ASCOMMount::ProgIdWasPinned();
            if (am->Connect(ascomProgId) &&
                ASCOMMount::AcceptConnectedDriver(am->IsSimulator(), pinned)) {
                mountPtr.reset(am);
                startInRCControl = false;
                if (am->IsSimulator()) {
                    // Said every time, at the loudest level the log
                    // has. Forgetting that the mount is simulated is
                    // the hazard the blanket rejection was protecting
                    // against, so relaxing it owes a replacement
                    // signal rather than silence.
                    mountIsSimulated = true;
                    Log("[INIT] Mount: ASCOM (%s) - *** SIMULATED, nothing will move ***\n",
                        ascomProgId.c_str());
                    slog.System("Mount: SIMULATED via %s (AscomProgId in rig.ini)",
                                ascomProgId.c_str());
                } else {
                    Log("[INIT] Mount: ASCOM (%s) - CPWI in control\n", ascomProgId.c_str());
                    slog.System("Mount: CPWI active via %s", ascomProgId.c_str());
                }
                // The ASCOM interface does not report the mount's
                // firmware (GetVersion here is a fixed 3.0), so only the
                // driver is named.
                logIdentity('M', {"ASCOM " + ascomProgId, "", "", ""});
                // Debt S2: the CPWI path gets the crash stop and the
                // heartbeat watchdog the NexStar path has always had.
                g_mountForCrash = am;
                ArmExitStop();
                Log("[SAFETY] Heartbeat watchdog armed on the ASCOM path (timeout=%dms)\n",
                    raduk::core::HeartbeatWatchdog::kDefaultTimeoutMs);
            } else {
                if (am->IsSimulator())
                    Log("[INIT] ASCOM → simulator discovered, not named; ignoring. "
                        "Set AscomProgId in rig.ini to use one deliberately\n");
                am->Disconnect();
                delete am;
            }
        }
        // No ASCOM — try NexStar direct
        if (!mountPtr) {
            // Find the hand control rather than assuming a port: the
            // COM number of a USB-serial cable is assigned by Windows
            // and moves when the cable lands on a different USB port.
            // Rescanned here (not reused from the startup check) so a
            // cable replugged at the device dialog is still found.
            auto scan = raduk::core::FindNexStarPort(
                            raduk::core::RigConfig::Get().mountPort);
            auto* nm = new NexStarMount();
            if (scan.found && nm->Connect(scan.port)) {
                mountPtr.reset(nm);
                startInRCControl = true;
                Log("[INIT] Mount: NexStar direct (%s) — RC in control\n",
                    scan.port.c_str());
                slog.System("Mount: RC direct via %s", scan.port.c_str());
                {
                    int ma = 0, mi = 0;
                    raduk::core::DeviceIdentity mid{"Celestron NexStar hand control", "", "", ""};
                    if (nm->GetVersion(ma, mi)) {
                        char v[32];
                        snprintf(v, sizeof(v), "%d.%d", ma, mi);
                        mid.firmware = v;
                    }
                    logIdentity('M', mid);
                }
                g_mountForCrash = nm;
                ArmExitStop();
                Log("[SAFETY] Heartbeat watchdog armed (timeout=%dms)\n",
                    raduk::core::NexStarMount::WATCHDOG_TIMEOUT_MS);
            } else {
                delete nm;
                Log("[INIT] Mount: not connected (no CPWI; no hand control on %s)\n",
                    raduk::core::DescribeProbedPorts(scan).c_str());
            }
        }
    } // end !useEmulator hardware path
#endif // RADUK_EMULATOR

        return mountPtr;
    };

    // Install the first backend. Null is a normal outcome -- no hand
    // control, no CPWI -- and the proxy answers as a disconnected mount,
    // which every caller already guards for.
    mountProxy.SetBackend(connectMountBackend());

    // The pointer handed to everything else, for the whole session. It
    // is the proxy, never a backend: backends come and go.
    IMount* mount = &mountProxy;

    // Phase 67: cord wrap. Measured as cumulative azimuth travel since
    // the cables were last dressed, not as absolute azimuth -- 350 and
    // 10 degrees are adjacent on a compass but 340 apart in travel.
    // Valid without alignment, which matters because the slewing that
    // wraps a cable usually happens while hunting for a target.
    raduk::core::CordWrapTracker cordWrap;
    cordWrap.SetLimit(raduk::core::RigConfig::Get().wrapLimitDeg);
    // Connecting is when the rig was set up, so treat it as dressed.
    cordWrap.CablesDressed();

    // Phase 199.0: HOME. core/MountHome.h keeps where home is and the
    // unwrapped turn count since; app/HomeController.h drives back to it.
    // The count is fed by the position poll, and by the drive itself while
    // it runs; homeMx guards both. The drive runs on its own thread so its
    // five-a-second position reads never stall the window.
    raduk::core::HomeKeeper homeKeeper;
    // Phase 199.1: the same readings cut into moves, each written to
    // telemetry.db's mount_move table (the owner: "log each step after
    // alignment so we know exactly where to return"). Under homeMx.
    raduk::core::MoveLog homeMoves;
    // Phase 201: where it points from north and level, and how far that has
    // drifted, against the hand control and against the sky. Under homeMx.
    raduk::core::PointingDrift pointDrift;
    // Called with homeMx held after every reading the count takes; set
    // once the logging is wired, below the mount window's callbacks.
    std::function<void()> homeAfterSample;
    std::mutex homeMx;
    // The poll thread's latest readings: motor counts and the hand control's alt/az.
    struct HomeFeed {
        std::mutex mx;
        unsigned seq = 0;
        bool eOk = false, zOk = false;
        double eAz = 0, eAlt = 0, zAlt = 0, zAz = 0;
    } homeFeed;
    // One position read in the keeper's frame. Called with homeMx held.
    auto homeRead = [&](double& az, double& alt) -> bool {
        if (!mount || !mount->IsConnected()) return false;
        if (homeKeeper.Frame() == "encoder") return mount->GetAxisPositions(az, alt);
        return mount->GetAltAz(alt, az);
    };
    raduk::app::HomeHooks homeHooks;
    homeHooks.toGo = [&](double& az, double& alt) {
        double ra = 0, rl = 0;
        if (!homeRead(ra, rl) || !homeKeeper.Sample(ra, rl)) return false;
        if (homeAfterSample) homeAfterSample();
        az = homeKeeper.AzToHomeDeg();
        alt = homeKeeper.AltToHomeDeg();
        return true;
    };
    homeHooks.drive = [&](int axis, int dir, double asps) -> bool {
        if (!mount) return false;
        if (mount->SupportsVariableRate()) return mount->SlewVariable(axis, dir, asps);
        if (asps <= 0.0) { mount->StopSlew(axis); return true; }
        int preset = 1;   // the fastest preset not above the rate asked for
        for (int p = 9; p >= 1; --p)
            if (raduk::core::JogRateArcsecPerSec(p) <= asps) { preset = p; break; }
        return mount->SlewFixed(axis, dir, preset);
    };
    homeHooks.stopAxes = [&] { if (mount) mount->StopAxesAndWait(1500); };
    homeHooks.log = [&](const std::string& line) {
        Log("%s\n", line.c_str());
        slog.Mount("%s", line.c_str());
    };
    raduk::app::HomeController homeCtl(homeHooks);
    // Joined here at the latest, before anything it uses is destroyed.
    struct HomeRunner {
        std::mutex thMx;
        std::thread th;
        std::atomic<bool> run{false};
        ~HomeRunner() { run = false; if (th.joinable()) th.join(); }
    } homeRun;
    auto homeSteadyS = [] {
        return std::chrono::duration<double>(
            std::chrono::steady_clock::now().time_since_epoch()).count();
    };
    auto homeStartRunner = [&]() {
        std::lock_guard<std::mutex> tl(homeRun.thMx);
        homeRun.run = false;
        if (homeRun.th.joinable()) homeRun.th.join();
        homeRun.run = true;
        homeRun.th = std::thread([&]() {
            while (homeRun.run.load()) {
                {
                    std::lock_guard<std::mutex> lk(homeMx);
                    homeCtl.Tick(std::chrono::duration<double>(   // homeSteadyS's clock, inline:
                        std::chrono::steady_clock::now().time_since_epoch()).count());   // it is destroyed first
                    if (!homeCtl.moving()) homeRun.run = false;
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(200));
            }
            if (mount && homeKeeper.Frame() == "altaz") mount->DriveAltAzAxes(false);
        });
    };
    // STOP, ESC, a jog, a GoTo: the person has taken over. From any thread
    // but the drive's own.
    auto homeAbort = [&](const char* why) {
        {
            std::lock_guard<std::mutex> lk(homeMx);
            if (homeCtl.moving()) homeCtl.Abort(why);
        }
        std::lock_guard<std::mutex> tl(homeRun.thMx);
        homeRun.run = false;
        if (homeRun.th.joinable() && homeRun.th.get_id() != std::this_thread::get_id())
            homeRun.th.join();
    };
    // Phase 200.0: RIG CHECK (the Sky self-test window's ARM and RIG CHECK).
    // Here, so a jog, a GoTo, STOP and Esc can halt it; its hooks are set
    // beside the sky run's. A halt leaves every device where it is.
    // rigMx: a GoTo can start from any thread, so every use takes it.
    raduk::app::RigCheckController rigCheck;
    std::mutex rigMx;
    auto rigAbort = [&](const char* why) {
        std::lock_guard<std::mutex> lk(rigMx);
        if (rigCheck.phase() == raduk::app::RigCheckController::Phase::Running)
            rigCheck.Stop(why, core.Clock().Now());
    };

#ifdef RADUK_EMULATOR
    // ── Phase 52: close the tracking loop in emulation ─────────
    // The synthetic planet's frame position follows the emulated mount's
    // pointing error, so guide pulses visibly re-centre it — and a wrong-sign
    // correction visibly runs away instead of passing silently.
    // Env knobs for adversarial runs:
    //   RADUK_EMU_ROTATION_DEG — camera orientation (default 0; set e.g. 137
    //                            to prove calibration measures the transform)
    //   RADUK_EMU_JITTER_AS    — seeing wander amplitude, arcsec (default 0.5)
    //   RADUK_EMU_DRIFT_AS     — RA tracking-error rate, arcsec/s (default 0.3)
    if (mount) {
        // The CONCRETE emulator, never the mount pointer.
        //
        // `mount` is a MountProxy since phase 46, and this line used to
        // static_cast it straight to MountEmulator -- a cast to a type
        // the object is not. It then WROTE through that pointer
        // (SetTrackingErrorRate below) while the camera's generator
        // thread read through it every frame, landing in the proxy's own
        // mutex and vector. The app reached its READY banner and died in
        // the CRT on the first frame, which is exactly the failure
        // IMount's own comments warn about twice: "a static_cast to
        // NexStarMount here previously corrupted ASCOMMount instances".
        //
        // dynamic_cast, and resolved per call rather than captured once:
        // type-checked, so a backend that is not an emulator answers "no
        // error" instead of corrupting memory, and a reconnect that
        // installs a new emulator backend is followed rather than
        // ignored. One cast per generated frame costs nothing against
        // generating the frame.
        cam.SetPointingErrorProvider([&mountProxy](float& eRA, float& eDec) {
            auto* em = dynamic_cast<raduk::core::MountEmulator*>(
                           mountProxy.Backend());
            return em ? em->GetPointingErrorArcsec(eRA, eDec) : false;
        });
        auto* emuMount = dynamic_cast<raduk::core::MountEmulator*>(
                             mountProxy.Backend());
        float rotDeg = 0.0f, jitAs = 0.5f, driftAs = 0.3f;
        char envBuf[32];
        if (GetEnvironmentVariableA("RADUK_EMU_ROTATION_DEG", envBuf, 32))
            rotDeg = (float)atof(envBuf);
        if (GetEnvironmentVariableA("RADUK_EMU_JITTER_AS", envBuf, 32))
            jitAs = (float)atof(envBuf);
        if (GetEnvironmentVariableA("RADUK_EMU_DRIFT_AS", envBuf, 32))
            driftAs = (float)atof(envBuf);
        cam.SetCameraRotationDeg(rotDeg);
        cam.SetSeeingJitterArcsec(jitAs);
        // Phase 107: a target that walks, to try ROI following indoors.
        if (const char* d = getenv("RADUK_EMU_DRIFT_PX_S")) {
            const float rate = (float)atof(d);
            cam.SetDriftPxPerSec(rate, rate * 0.5f);
        }
        if (emuMount) emuMount->SetTrackingErrorRate(driftAs, driftAs * 0.4f);
        Log("[INIT] Closed-loop emulation: rot=%.1f deg jitter=%.2f\" drift=%.2f\"/s\n",
            rotDeg, jitAs, driftAs);
    }

    // ── Phase 73: defocus in emulation ─────────────────────────
    // Without this the synthetic planet was equally sharp at every focuser
    // position, so an autofocus sweep fitted a parabola to noise and no
    // autofocus change could be verified on the bench at all. With it the
    // correct answer is a known number, so the bench test is an assertion.
    //   RADUK_EMU_TRUE_FOCUS   — step position of perfect focus
    //                            (default 168000, matching this rig's
    //                            measured ~168187; the EAF opens at
    //                            166500, so it starts 1500 steps out,
    //                            inside the +/-3000 sweep)
    //   RADUK_EMU_BLUR_PX_STEP — blur px per step off focus. The default
    //                            is NOT a literal here: it comes from
    //                            CameraEmulator::DefaultBlurPxPerStep(),
    //                            which divides the angular blur per step
    //                            by the emulator's own plate scale. It
    //                            was a literal 0.0083 and phase 91
    //                            changed that scale without it
    //                            following, so the blur ran 2.7x too
    //                            weak. See SetBlurPxPerStep.
    {
        int   trueFocus   = 168000;
        float blurPerStep = raduk::core::ASICamera::DefaultBlurPxPerStep();
        char  fb[32];
        if (GetEnvironmentVariableA("RADUK_EMU_TRUE_FOCUS", fb, 32))
            trueFocus = atoi(fb);
        if (GetEnvironmentVariableA("RADUK_EMU_BLUR_PX_STEP", fb, 32))
            blurPerStep = (float)atof(fb);
        // RADUK_EMU_FREEZE_SURFACE=1 stops planet rotation, belt turbulence,
        // the Great Red Spot and the moons, so an autofocus sweep measures
        // defocus and nothing else. Off by default: a static planet is
        // wrong for everything except a focus test.
        bool freezeSurface = false;
        if (GetEnvironmentVariableA("RADUK_EMU_FREEZE_SURFACE", fb, 32))
            freezeSurface = (atoi(fb) != 0);
        // RADUK_EMU_NOISE=N adds +/-N DN of per-pixel sensor noise. Needed
        // to exercise anything that averages frames: with the planet
        // rendered analytically and noiseless, a perfect aligned stack can
        // at best equal a single frame, so the gain is unmeasurable.
        int noiseDn = 0;
        if (GetEnvironmentVariableA("RADUK_EMU_NOISE", fb, 32))
            noiseDn = atoi(fb);
        cam.SetNoiseAmplitude(noiseDn);
        // RADUK_EMU_HOT_PIXELS=N: N hot pixels at 255, as a high-gain
        // real sensor has. Without them a search that locks onto the
        // brightest pixel passes on the bench and fails under the sky.
        int hotPx = 0;
        if (GetEnvironmentVariableA("RADUK_EMU_HOT_PIXELS", fb, 32))
            hotPx = atoi(fb);
        cam.SetHotPixels(hotPx);
        // RADUK_EMU_FPS=N lifts the emulator's 20 fps delivery cap.
        // Planetary capture is a 100-200 fps game at a small ROI, and
        // until this existed the decoupled recording path, the
        // run-sized write buffer and the SER writer had never been run
        // above 20 -- a fifth of what they were built for. 640x480 at
        // 120 fps is 37 MB/s; at 200 it is 61.
        if (GetEnvironmentVariableA("RADUK_EMU_FPS", fb, 32)) {
            const double want = atof(fb);
            if (want > 0.0) {
                cam.SetTargetFps(want);
                Log("[EMU] delivery rate set to %.0f fps (RADUK_EMU_FPS)\n",
                    cam.TargetFps());
            }
        }
        // RADUK_EMU_SEEING_AS gives frames a per-frame atmospheric
        // blur, so frame QUALITY varies and not just position. Without
        // it every frame is equally sharp and the seeing score, the
        // capture gate and the stacker's selection have nothing to
        // choose between.
        float seeingAs = 0.0f;
        if (GetEnvironmentVariableA("RADUK_EMU_SEEING_AS", fb, 32))
            seeingAs = (float)atof(fb);
        cam.SetSeeingBlurArcsec(seeingAs);
        // RADUK_EMU_PEAK_DN exposes the disc to a given peak level.
        // Default 0 keeps the old gain/exposure behaviour; set ~200 for
        // a realistically exposed frame with headroom, which is what
        // anything measuring a noise floor needs.
        int peakDn = 0;
        if (GetEnvironmentVariableA("RADUK_EMU_PEAK_DN", fb, 32))
            peakDn = atoi(fb);
        cam.SetPeakTargetDn(peakDn);
        cam.SetFreezeSurface(freezeSurface);
        // Render what is actually selected, not always Jupiter.
        // ApplyProfile keeps this in step on every later switch; this
        // covers launch, when no profile has been applied yet but one
        // is already active (ProfileManager defaults to index 0).
        // RADUK_EMU_TARGET overrides it for bench work.
        if (GetEnvironmentVariableA("RADUK_EMU_TARGET", fb, 32))
            cam.SetTargetName(fb, TargetIsStar(fb));
        else if (const auto* ap = profiles.Active())
            cam.SetTargetName(ap->name, TargetIsStar(ap->name));
        EmuApplyApparentSize(&cam);
        cam.SetTrueFocusPosition(trueFocus);
        cam.SetBlurPxPerStep(blurPerStep);
        cam.SetFocusPositionProvider([&focuser](int& pos) {
#ifdef RADUK_EMULATOR
            pos = focuser.GetOpticalPosition();   // the mirror, slack included
#else
            pos = focuser.GetPosition();
#endif
            return true;
        });
        Log("[INIT] Defocus emulation: true focus=%d  %.4f px/step  "
            "surface=%s\n", trueFocus, blurPerStep,
            freezeSurface ? "FROZEN" : "live");
    }
#endif // RADUK_EMULATOR

    // ── Preview ring + capture thread ──────────────────────────
    // Phase 88: must follow the restored bit depth. This was hardcoded
    // ASI_IMG_RAW8, which was right while startup was always 8-bit --
    // once a session could come back 16-bit it allocated the ring at
    // half the needed size, every frame was rejected as too small, and
    // the app started with a dead preview and a readiness dialog
    // blaming the camera.
    int frameSizeBytes = FrameSizeBytes(
        roiWidth, roiHeight, roiBits == 16 ? ImageType::Raw16 : ImageType::Raw8);
    auto& ring = core.ring;               // phase 153.0: owned by AppCore
    ring.Allocate(DEFAULT_RING_SIZE, frameSizeBytes);
    auto& capture = core.capture;
    // 2026-11-24: the owner's limit while a recording runs to the
    // derotation window instead (core/RecordingCap.h); put back after.
    struct { bool active = false; bool byFrames = true; uint32_t frames = 0; double sec = 0.0; } ownLimit;
    capture.Start(cam, ring, 8.0);
    Log("[INIT] Capture thread started\n");

    // ── USB traffic manager (M7) ───────────────────────────────
    USBTrafficManager usbMgr;
    Log("[INIT] USB traffic manager ready\n");

    // ── Frame analyzer (M9) ────────────────────────────────────
    auto& analyzer = core.analyzer;       // phase 153.0: owned by AppCore
    analyzer.Start();
    Log("[INIT] Frame analyzer started\n");

    // ── Centroid tracker (Phase 5) ─────────────────────────────
    auto& tracker = core.tracker;         // phase 153.0: owned by AppCore
    tracker.SetMount(mount);
    tracker.SetLostCallback([&]() {
        Log("[TRACK] Centroid lost — planet may have drifted out of frame\n");
    });
    // 2026-11-12: every GoTo, from any panel or thread, first takes the
    // mount back from the guider, so the slew never races its rate
    // commands. The GoTo-complete callback starts a new search after.
    mountProxy.SetBeforeGoTo([&]() {
        homeAbort("a GoTo started");   // phase 199.0
        rigAbort("a GoTo started");    // phase 200.0
        { std::lock_guard<std::mutex> lk(homeMx); homeMoves.SetCause("goto"); }   // 199.1
        tracker.YieldMount("a GoTo started");
    });
    // Phase 184.0: the Sun guard, on every GoTo from every panel and
    // thread (core/SunGuard.h). A solar session, confirmed by the person
    // at the GoTo panel, lifts it until the app closes.
    auto sunGuardVerdict = [&](double raH, double decDeg) -> raduk::core::SunGuardVerdict {
        raduk::core::SunGuardInput in;
        in.targetRaH = raH; in.targetDecDeg = decDeg;
        raduk::sky::SunRADec(raduk::core::CurrentJulianDate(), in.sunRaH, in.sunDecDeg);
        in.sunKnown = true;
        if (raduk::core::RigConfig::Get().SiteIsSet()) {
            in.horizKnown = true;
            raduk::core::RADecToAltAzNow(in.sunRaH, in.sunDecDeg, in.sunAltDeg, in.sunAzDeg);
            raduk::core::RADecToAltAzNow(raH, decDeg, in.targetAltDeg, in.targetAzDeg);
            double fr = 0.0, fd = 0.0;
            if (mountProxy.GetRADec(fr, fd)) {
                in.fromKnown = true;
                raduk::core::RADecToAltAzNow(fr, fd, in.fromAltDeg, in.fromAzDeg);
            }
        }
        return raduk::core::CheckSunGuard(in);
    };
#ifdef RADUK_EMULATOR
    // The emulated mount points at nothing real, so daytime bench work may
    // turn the guard off: RADUK_EMU_SUNGUARD=0. Emulator builds only; on
    // by default so the guard itself is exercised.
    bool emuSunGuardOff = false;
    {
        char sg[8] = {};
        if (GetEnvironmentVariableA("RADUK_EMU_SUNGUARD", sg, sizeof(sg)) && sg[0] == '0') {
            emuSunGuardOff = true;
            Log("[SUNGUARD] Off for this emulator run (RADUK_EMU_SUNGUARD=0)\n");
        }
    }
#endif
    mountProxy.SetGoToGuard([&](double raH, double decDeg, std::string& why) -> bool {
#ifdef RADUK_EMULATOR
        if (emuSunGuardOff) return true;
#endif
        const raduk::core::SunGuardVerdict v = sunGuardVerdict(raH, decDeg);
        if (v.allowed) return true;
        if (solarSession.Active()) {
            Log("[SUNGUARD] Solar session: allowed a slew the guard would refuse (%s)\n", v.why.c_str());
            return true;
        }
        why = v.why;
        return false;
    });
    Log("[INIT] Centroid tracker ready\n");

    // ── WebSocket telemetry server (M12) ───────────────────────
    WebSocketServer wsServer;
    APEXTelemetry   telemetry;
    std::vector<SessionEvent> pendingEvents; // accumulates between broadcasts
    std::mutex eventsMutex;

    // Phase 57 (review S1): loopback-only by default. Set RADUK_WS_LAN=1 to
    // expose it on the LAN for the APEX dashboard machine (trusted WiFi only).
    //
    // P5.6: and a token either way. Loopback did not keep out a hostile
    // web page in the observer's own browser -- browsers let any page open
    // a WebSocket to localhost. The token lives in rig.ini (untracked) and
    // is NEVER logged: this log feeds the AI assistant's corpus. Only its
    // location is.
    {
        auto& rc = RigConfig::Get();
        if (rc.wsToken.empty()) {
            rc.wsToken = GenerateWsToken();
            if (!rc.wsToken.empty()) {
                rc.SaveWsToken();
                Log("[INIT] WebSocket: generated a new access token (rig.ini, [Rig] WsToken)\n");
            }
        }
        if (raduk::net::ws::TokenLooksStrong(rc.wsToken)) {
            wsServer.SetRequiredToken(rc.wsToken);
        } else {
            // Not replaced: overwriting a value somebody typed would hide
            // the mistake. Refusing everyone makes it visible instead.
            Log("[INIT] WebSocket: WsToken in rig.ini is not at least %zu hex characters - "
                "refusing ALL dashboard connections. Delete the line to have a new one generated.\n",
                raduk::net::ws::kMinTokenHex);
        }
    }
    {
        char wsEnv[8] = {};
        const auto& rc = RigConfig::Get();
        bool wsLan = (GetEnvironmentVariableA("RADUK_WS_LAN", wsEnv, 8) > 0
                      && wsEnv[0] == '1') || rc.wsLan;
        // WsLanOpen means nothing while the server only listens on this PC.
        const bool lanOpen = wsLan && rc.wsLanOpen;
        wsServer.SetLanOpen(lanOpen);
        // Phase 125: a scenario must never take the port from a copy the
        // owner has open, and nothing remote belongs in a test.
        if (g_scenario) Log("[INIT] WebSocket server off: scenario run\n");
        else wsServer.Start(8765, wsLan);
        Log("[INIT] WebSocket server on %s:8765%s%s\n",
            wsLan ? "0.0.0.0" : "127.0.0.1",
            wsLan ? " (home network: WsLan / RADUK_WS_LAN)" : "",
            lanOpen ? " - private-network clients need no token (WsLanOpen)" : "");
    }

    // Phase 165.2: the weather. rig.ini WeatherSource= picks RadukCapture's
    // own fetch (core/SkyWeatherClient.h), Leoben (LeobenUrl / LeobenToken),
    // both, or neither (core/SiteWeather.h). Each client has its own
    // thread; everything below reads one SiteWeather from weatherNow().
    namespace wx = raduk::core::sky;
    bool wxModeKnown = true;
    const wx::WeatherMode wxMode = wx::ParseWeatherSource(
        RigConfig::Get().weatherSource, !RigConfig::Get().leobenUrl.empty(), &wxModeKnown);
    Log("[WX] Weather source: %s%s\n", wx::WeatherModeText(wxMode),
        wxModeKnown ? "" : " (WeatherSource in rig.ini not understood; using the default)");
    raduk::net::LeobenClient leoben;
    if (wx::ModeUsesLeoben(wxMode))
        leoben.Start(RigConfig::Get().leobenUrl, RigConfig::Get().leobenToken,
                     [](const std::string& s) { Log("%s\n", s.c_str()); });
    wx::SkyWeatherClient skyWx;
    if (wx::ModeUsesInternal(wxMode)) {
        wx::SkyWeatherClient::Options o;
        o.siteSet   = RigConfig::Get().SiteIsSet();
        o.latDeg    = RigConfig::Get().siteLatDeg;
        o.lonDeg    = RigConfig::Get().siteLonDeg;
        o.cachePath = raduk::core::Paths::Root() + "\\weather_cache.txt";
        // Every request goes through SatDesk::HttpGet, where the offline
        // rule is kept (phase 151): Offline=1 asks nothing of the internet.
        skyWx.Start(o, [](const std::string& host, const std::string& path, std::string& body) {
                const std::wstring h(host.begin(), host.end()), q(path.begin(), path.end());
                if (raduk::core::SatDesk::HttpGet(h.c_str(), q.c_str(), body))
                    return wx::FetchResult::Ok;
                return raduk::core::SatDesk::LastSkippedOffline() ? wx::FetchResult::Offline
                                                                  : wx::FetchResult::Failed;
            },
            [](const std::string& s) { Log("%s\n", s.c_str()); });
    }
    // Phase 204.0: live aircraft near the site, straight from this PC
    // (the owner, 2026-12-19: "never from Elminster"). Red / green FLIGHTS
    // on the status strip; nothing else waits on it.
    raduk::net::FlightClient flights;
    {
        bool known = true;
        raduk::net::FlightClient::Options o;
        o.source      = raduk::net::ParseFlightSource(RigConfig::Get().flightSource, &known);
        o.receiverUrl = RigConfig::Get().flightReceiverUrl;
        o.siteSet     = RigConfig::Get().SiteIsSet();
        o.latDeg      = RigConfig::Get().siteLatDeg;
        o.lonDeg      = RigConfig::Get().siteLonDeg;
        o.radiusKm    = RigConfig::Get().flightRadiusKm;
        Log("[FLIGHTS] Source: %s%s, %.0f km round the site\n", raduk::net::FlightSourceText(o.source),
            known ? "" : " (FlightSource in rig.ini not understood; using adsb.fi)", o.radiusKm);
        using NR = raduk::net::FlightClient::NetResult;
        // Through SatDesk::HttpGet, where the offline rule is kept (phase 151).
        flights.Start(o, [](const std::string& host, const std::string& path, std::string& body) {
                const std::wstring h(host.begin(), host.end()), q(path.begin(), path.end());
                if (raduk::core::SatDesk::HttpGet(h.c_str(), q.c_str(), body)) return NR::Ok;
                return raduk::core::SatDesk::LastSkippedOffline() ? NR::Offline : NR::Failed;
            },
            [](const std::string& s) { Log("%s\n", s.c_str()); });
    }
    auto wxInternal = [&](int64_t now) { return wx::FromSky(skyWx.Get(), now); };
    auto wxLeoben = [&](int64_t now) {
        const auto ls = leoben.Get();
        return wx::FromLeoben(ls.last, now, raduk::net::LeobenClient::StateText(ls.state));
    };
    auto weatherNow = [&](int64_t now) {
        if (wxMode == wx::WeatherMode::Off) return wx::SiteWeather{};
        return wx::PickWeather(wxMode,
                               wx::ModeUsesInternal(wxMode) ? wxInternal(now) : wx::SiteWeather{},
                               wx::ModeUsesLeoben(wxMode) ? wxLeoben(now) : wx::SiteWeather{});
    };
    bool wxAirLogged = false;
    int64_t wxCmpNext = 0;   // "both": the next WXCMP line

    // Phase 155.4: the validation log. Through the night it keeps what the
    // UNVERIFIED constants' clear-night items need (solves, sharpness,
    // seeing, autofocus, exposure) and writes validation_<night>_<hhmmss>.json
    // in the logs folder every 5 minutes and at exit, for
    // tools/validation_report.py. Fed from the render loop, the solve
    // callback and the autofocus thread, so behind a mutex.
    namespace val = raduk::core::validation;
    std::mutex valMu;
    val::Recorder valLog;
    std::string valTarget;   // the render loop's target, for the autofocus thread
    std::string valPath;
    {
        SYSTEMTIME lt; GetLocalTime(&lt);
        const std::string night = val::NightOf(lt.wYear, lt.wMonth, lt.wDay, lt.wHour);
        char hms[16];
        snprintf(hms, sizeof(hms), "%02d%02d%02d", lt.wHour, lt.wMinute, lt.wSecond);
        valLog.Begin(night, RADUK_VERSION_A, (int64_t)std::time(nullptr));
        valPath = raduk::core::Paths::Logs() + "\\validation_" + night + "_" + hms + ".json";
    }
    // Written to a temporary name and renamed over, so a crash mid-write
    // leaves the last good file. Nothing is written for a run that saw
    // nothing.
    auto writeValidation = [&]() {
        std::string text;
        {
            std::lock_guard<std::mutex> lk(valMu);
            if (!valLog.Dirty() || valLog.Empty()) return;
            text = valLog.ToJson();
            valLog.MarkWritten();
        }
        const std::string tmp = valPath + ".tmp";
        {
            std::ofstream o(tmp, std::ios::binary | std::ios::trunc);
            if (!o) return;
            o << text;
            if (!o) return;
        }
        std::error_code ec;
        std::filesystem::rename(tmp, valPath, ec);
        if (ec) std::filesystem::remove(tmp, ec);
    };
    auto valNextWrite = std::chrono::steady_clock::now() + std::chrono::minutes(5);

    // B3: the dashboard's preview picture. Decimated, encoded and sent on
    // its own thread; the render loop only copies the frame, twice a
    // second, and only while a client has asked for it.
    raduk::net::PreviewStreamer previewStreamer;
    previewStreamer.Start([&wsServer](const std::vector<uint8_t>& jpeg) {
        wsServer.BroadcastPreview(jpeg);
    });
    constexpr auto kPreviewInterval = std::chrono::milliseconds(500);
    auto lastPreview = std::chrono::steady_clock::now();

    // ── Capture manager ────────────────────────────────────────
    auto& capturer = core.capturer;       // phase 153.0: owned by AppCore
    capturer.SetSessionLog(&slog);
    {
        CaptureConfig cfg;
        cfg.outputDir        = raduk::core::Paths::Captures();
        cfg.filePrefix       = "Jupiter";
        cfg.limitType        = LimitType::Frames;
        cfg.limitFrames      = 1000;
        cfg.limitTimeSec     = 60.0;
        cfg.format = raduk::core::CaptureFormatFromName(
            raduk::core::RigConfig::Get().captureFormat);
        cfg.cacheStopPct = raduk::core::RigConfig::Get().cacheStopPct;   // phase 210.0
        capturer.SetConfig(cfg);
        Log("[CAPTURE] recording cache safety stop at %d%%\n", cfg.cacheStopPct);
    }
    core.ApplyEmuFaults();   // phase 157.0d: disk-slow; nothing in the hardware build
    Log("[INIT] Capture manager ready\n");

    // Roadmap item 1 (2026-12-13): a run the app did not finish last time
    // (closed mid-write, a crash, a STOP whose drain never ended) left its
    // journal beside the file. Finish each one now, before anything records:
    // the stamps go back into the SER trailer or the FITS table, and the
    // observation record is written from the one kept at its start. A run
    // rebuilt here never reached the telemetry database, so it goes in now.
    std::wstring recoveredNotice;
    {
        raduk::core::fits::HeaderExtras ex;
        ex.instrument = raduk::core::CaptureInstrument();
        ex.telescope  = raduk::core::CaptureTelescope();
        const auto found = raduk::core::recovery::RecoverFolder(raduk::core::Paths::Captures(), &ex);
        int fixed = 0, failed = 0;
        for (const auto& r : found) {
            Log("[RECOVER] %s\n", r.Line().c_str());
            slog.System("Recovery: %s", r.Line().c_str());
            if (r.ok) ++fixed; else if (!r.skipped) ++failed;
            if (r.ok && r.wroteRecord) {
                tel::Emit(tel::RunRow(r.record, r.recordText, tel::SessionId()));
                tel::Emit(tel::FrameFile(r.record.file, raduk::core::QualitySidecarPathFor(r.capture)));
                // Phase 203 A.1: the SER's record, as in CaptureManager.
                if (tel::IsSerPath(r.capture))
                    tel::Emit(tel::SerFileFor(r.record, r.capture, raduk::core::QualitySidecarPathFor(r.capture),
                                              tel::MachineName()));
                // Phase 196.2: its pixel samples, as at the end of a run.
                if (tel::IsSerPath(r.capture) && !tel::SamplesRoot().empty())
                    tel::Emit(tel::SampleFileFor(r.record, r.capture, raduk::core::QualitySidecarPathFor(r.capture),
                                                 tel::SamplesRoot()));
            }
        }
        if (fixed || failed) {
            wchar_t b[200];
            swprintf(b, 200, L"Finished %d recording(s) the app did not close last time%ls (see the log, [RECOVER])",
                     fixed, failed ? L"; some could not be finished" : L"");
            recoveredNotice = b;
        }
    }

    // Recording takes EVERY frame, from the capture thread, rather than
    // one per render pass. See the comment in the render loop for what
    // that was costing. The ring is untouched: it feeds the preview,
    // which is supposed to skip frames.
    //
    // Phase 107: this is also the only place that sees every frame, so
    // ROI following measures here, and moves the window from the thread
    // that is already talking to the camera.
    raduk::core::RoiFollowLink roiFollow;
    roiFollow.SetMover([&cam](int x, int y) { return cam.SetStartPos(x, y); });
    raduk::core::SatFrameTap satTap;       // Phase 117
    capture.SetFrameSink([&capturer, &roiFollow, &satTap](const raduk::core::FrameSlot* slot) {
        capturer.SubmitFromCaptureThread(slot);
        g_rigFramesSeen.fetch_add(1, std::memory_order_relaxed);   // phase 200.0
        if (g_retroOn.load(std::memory_order_relaxed))   // phase 186.1
            g_retro.Push(slot->data, slot->dataSize, slot->timestamp * 1e-6);
        satTap.OnFrame(slot->data, (int)slot->width, (int)slot->height,
                       (int)slot->bitDepth);
        roiFollow.OnFrame(slot->data, (int)slot->width, (int)slot->height,
                          (int)slot->bitDepth);
    });

    // ── Session summary accumulators ───────────────────────────
    // Accumulate across all capture runs; written to log at shutdown.
    uint32_t summaryFramesRecorded = 0;
    int      summaryFramesDropped  = 0;
    double   summaryElapsedSec     = 0.0;
    uint64_t summaryBytesWritten   = 0;
    int      summaryRunCount       = 0;
    float    summarySeeingAcc      = 0.0f;
    int      summarySeeingCount    = 0;
    bool     summaryWasRecording   = false;

    // ── Window ─────────────────────────────────────────────────
    // Title carries the version (counted from git; see Version.h), with a
    // "+N.hash" tag on anything that is not a master build,
    // plus this binary's compile timestamp — a stale exe is visible at
    // a glance instead of being inferred from behavior.
    Window window;
    // 2026-11-22, 03:07: the end of a run waited on the window thread for
    // a 9.6 GB write buffer to drain to a slow disk; the window froze, the
    // watchdog stopped the mount, and Windows closed the app as hung. While
    // the writer drains: feed the mount's heartbeat, let Windows see a live
    // message loop (PeekMessage without removing anything, so no click can
    // reach a half-finished run), and show the frames left in the title.
    // 2026-11-22: each run's measured disk speed, kept per drive in rig.ini
    // [DiskSpeed], so the next run can be checked before it starts.
    capturer.SetWriteSpeedReport([](const std::string& path, double mbs) {
        const std::string vol = raduk::core::VolumeOf(path);
        if (vol.empty()) return;
        const std::string ini = raduk::core::RigConfig::PublicIniPath();
        char old[32] = {};
        GetPrivateProfileStringA("DiskSpeed", vol.substr(0, 1).c_str(), "", old, sizeof(old), ini.c_str());
        const double blended = raduk::core::BlendDiskSpeed(atof(old), mbs);
        char v[32]; snprintf(v, sizeof(v), "%.0f", blended);
        WritePrivateProfileStringA("DiskSpeed", vol.substr(0, 1).c_str(), v, ini.c_str());
        Log("[DISK] %s wrote %.0f MB/s; kept as %s MB/s\n", vol.c_str(), mbs, v);
    });
    capturer.SetDrainWaitHook([&](uint64_t pending) {
        if (mount && mount->IsConnected()) mount->Heartbeat();
        MSG m; PeekMessageW(&m, nullptr, 0, 0, PM_NOREMOVE);
        static std::wstring savedTitle;
        HWND hw = window.Handle();
        if (!hw || !IsWindow(hw)) return;
        if (pending > 0) {
            if (savedTitle.empty()) {
                wchar_t t[256] = {};
                GetWindowTextW(hw, t, 256);
                savedTitle = t;
            }
            wchar_t b[320];
            swprintf(b, 320, L"%ls  -  finishing the recording: %llu frames still to write, please wait",
                     savedTitle.c_str(), (unsigned long long)pending);
            SetWindowTextW(hw, b);
        } else if (!savedTitle.empty()) {
            SetWindowTextW(hw, savedTitle.c_str());
            savedTitle.clear();
        }
    });
    wchar_t title[192];
    swprintf(title, 192, L"RadukCapture v%s%s %s  [build %hs %hs]%s%s",
             RADUK_VERSION_W, RADUK_BUILD_W, RADUK_STAGE_W, __DATE__, __TIME__,
             useEmulator ? L"  [EMULATOR]" : L"",
             raduk::core::freshness::TitleTag(buildFresh));
    if (!window.Create(title, screenW, screenH)) {
        Log("[FATAL] Window creation failed\n");
        analyzer.Stop(); capture.Stop(); cam.Close(); return 1;
    }

    // ── APEX remote command queue ──────────────────────────────
    // WS thread enqueues commands; main thread drains in WM_USER+1 handler.
    // Using a queue avoids the lParam-forwarding limitation of
    // SetUserMessageHandler — string args are safe across the thread boundary.
    struct RemoteCmd { std::string cmd; std::string arg; };
    std::vector<RemoteCmd> remoteCmdQueue;
    std::mutex             remoteCmdMutex;

    wsServer.SetCommandCallback([&](const std::string& json) {
        APEXCommand cmd;
        if (!APEXCommand::Parse(json, cmd)) return;
        Log("[WS] Command: %s arg=%s\n", cmd.cmd.c_str(), cmd.arg.c_str());
        {
            std::lock_guard<std::mutex> lk(remoteCmdMutex);
            remoteCmdQueue.push_back({ cmd.cmd, cmd.arg });
        }
        PostMessage(window.Handle(), WM_USER+1, 0, 0); // ping main thread
    });

    // ── Control panel ──────────────────────────────────────────
    ControlPanel controls;
    // The mount is the MountProxy, always: a mount connected later through
    // [HW] swaps the proxy's backend, so ESC and the panel's STOP reach it.
    // A null here (when the mount was not connected at startup) left them
    // stopping nothing for the rest of the session.
    controls.Create(window.Handle(), &cam,
                    focuser.IsOpen()    ? &focuser : nullptr,
                    mount);
    controls.SnapToMainWindow();

    // ── Phase 197.0: USB telemetry ────────────────────────────
    // What is plugged in, where, what drives it, and the stand-ins for
    // trouble (core/UsbTelemetry.h). The scan runs on the monitor's own
    // thread; the readout block below copies its latest snapshot once a
    // second. It runs in the emulator too (the host's real USB tree is
    // read, never written); telemetry rows are only written with a store,
    // which the emulator never opens.
    namespace usbt = raduk::core::usb;
    usbt::UsbMonitor usbMonitor;
    usbMonitor.Start();

    // Phase 88: the sliders start from hardcoded constants, so after a
    // restore the camera and the panel would have disagreed on every
    // value -- and nudging a slider then wrote its stale number back to
    // the camera, undoing the restore. Same fault, same fix as Phase 85.
    if (cam.IsOpen()) {
        controls.SetCameraSliders(
            (int)cam.GetControlValue(ControlId::Gain),
            (int)cam.GetControlValue(ControlId::ExposureUs),        // slider is in us
            (int)cam.GetControlValue(ControlId::Gamma),
            (int)cam.GetControlValue(ControlId::WhiteBalanceRed),
            (int)cam.GetControlValue(ControlId::WhiteBalanceBlue),
            (int)cam.GetControlValue(ControlId::UsbBandwidth));
        // Phase 112: what this camera offers, in the log, because which
        // controls an SDK lists is a fact about the SDK and the camera
        // together and nothing else can say. Gamma is why.
        for (ControlId id : { ControlId::Gain, ControlId::ExposureUs,
                              ControlId::Gamma, ControlId::WhiteBalanceRed,
                              ControlId::WhiteBalanceBlue,
                              ControlId::UsbBandwidth }) {
            ControlRange r;
            if (cam.GetControlRange(id, r))
                Log("[CAMERA] control %d: %ld to %ld, default %ld, %s\n",
                    (int)id, r.min, r.max, r.defaultVal,
                    r.writable ? "writable" : "read only");
            else
                Log("[CAMERA] control %d: NOT LISTED by this camera\n", (int)id);
        }
    }

    // ── Toolbar strip (Win32 native buttons above preview) ─────
    raduk::gui::ToolbarStrip toolbar;
    toolbar.Create(window.Handle(), PANEL_WIDTH);
    toolbar.SnapToMainWindow();
    // Phase 120: the panel's Camera and Mount tabs hold buttons the
    // toolbar's logic still drives.
    controls.SetStripHooks(
        [&](int id, HWND h) { toolbar.Adopt(id, h); },
        [&](const DRAWITEMSTRUCT* d) { toolbar.DrawAdopted(d); },
        [&](int id) { toolbar.HandleCommand((WPARAM)id); });

    // ── GoTo Panel (Phase 6) ───────────────────────────────────
    raduk::gui::GoToPanel gotoPanel;
    gotoPanel.SetMount(mount);
    // Phase 66: last resort. rig.ini, Windows Location and a GPS probe
    // have all been tried above, and the mount was asked on connect.
    // If the site is still unknown, ask -- rather than falling back to
    // 0,0 and pushing a real place in the Gulf of Guinea to the mount,
    // which is what used to happen with nothing on screen to say so.
    {
        auto& rig = raduk::core::RigConfig::Get();
        if (!rig.SiteIsSet()) {
            Log("[INIT] Site still unknown after all sources - asking\n");
            auto res = raduk::gui::AskForSite(
                window.Handle(), controls.PanelHwnd(),
                "Windows Location was unavailable or declined, no GPS "
                "receiver answered, and the mount has no site of its own.");
            if (res.accepted) {
                // "manual" is deliberate: an explicit entry outranks any
                // later estimate and AdoptSite will refuse to replace it.
                rig.AdoptSite(res.latDeg, res.lonDeg,
                              res.elevM != 0.0 ? res.elevM
                                               : raduk::core::RigConfig::UNKNOWN_ELEV,
                              "manual");
                Log("[INIT] Site entered by hand and saved to rig.ini\n");
            } else {
                Log("[INIT] Site declined - alt/az tracking, the sky map and "
                    "the ADC model will not work until one is set\n");
                // notifBar is not constructed yet at this point in
                // startup; the log line is the record.
            }
        }
    }

    // Phase 67 step 4: an unaligned mount will not track, and the fix
    // is on the hand control rather than in here. Say so at the point
    // it matters, and translate "point the tube north" into the
    // landmarks actually in front of the user.
    // 2026-11-24: a hand control already aligned when the app starts is
    // carrying an alignment from an earlier setup. It is right only if
    // neither the mount nor the tube has moved since; at the scope tonight
    // it was stale and every GoTo went to the horizon.
    const bool alignedAtStart = mount && mount->IsConnected() && mount->IsAligned();
    if (alignedAtStart)
        Log("[ALIGN] The mount was already aligned when the app started (Quick Align on the hand "
            "control before launch)\n");
    {
        auto& rig = raduk::core::RigConfig::Get();
        if (rig.showAlignHelper && mount && mount->IsConnected()
            && !mount->IsAligned()) {
            Log("[ALIGN] Mount reports NOT aligned - showing Quick Align helper\n");
            bool never = raduk::gui::ShowQuickAlignHelper(window.Handle(),
                                                          controls.PanelHwnd());
            if (never) {
                rig.showAlignHelper = false;
                rig.Save();
                Log("[ALIGN] Helper suppressed at user request\n");
            }
        }
    }

    // Phase 68: say plainly whether the rig is ready. The device check
    // at startup answers "is it plugged in" and runs before the camera
    // or mount exist; this runs where alignment, tracking and the site
    // are all knowable.
    //
    // Logged every launch, shown to nobody. A list that appears each
    // time becomes a speed bump within a week, and the three manual
    // items are reminders rather than faults - they must never be the
    // reason for an interruption. The dialog is step 3.
    auto gatherReadiness = [&]() -> raduk::core::ReadyReport {
        raduk::core::ReadyInputs ri;
        ri.camOpen        = cam.IsOpen();
        ri.framesSeen     = (long long)capture.Stats().framesCaptured.load();
        ri.droppedFrames  = capture.Stats().droppedFrames.load();
        ri.focuserOpen    = focuser.IsOpen();
        ri.focusPos       = focuser.IsOpen() ? focuser.GetPosition() : 0;
        ri.mountConnected = mount && mount->IsConnected();
        ri.mountAligned   = ri.mountConnected && mount->IsAligned();
        ri.alignedBeforeStart = alignedAtStart && ri.mountAligned;
        ri.trackingKnown  = ri.mountConnected && mount->TrackingModeKnown();
        // PLANET LOCK driving the axes is tracking (core/TrackingState.h).
        ri.trackingOn     = (ri.trackingKnown &&
                             mount->GetTrackingMode() != IMount::OFF) ||
                            (ri.mountConnected && core.tracker.IsAppDriving());
        ri.siteSet        = raduk::core::RigConfig::Get().SiteIsSet();
        ri.profileLoaded  = profiles.Active() != nullptr;
        ri.filterName     = raduk::core::RigConfig::Get().filterName;
        ri.filterLowNm    = raduk::core::RigConfig::Get().filterLowNm;
        ri.filterHighNm   = raduk::core::RigConfig::Get().filterHighNm;
        {
            ULARGE_INTEGER avail = {}, total = {}, dummy = {};
            // The directory actually in use, not a literal - the user
            // can point captures anywhere, and checking the wrong
            // volume is worse than not checking.
            std::string capDir = controls.GetOutputDir();
            if (!capDir.empty() &&
                GetDiskFreeSpaceExA(capDir.c_str(), &avail, &total, &dummy))
                ri.diskFreeGB = (double)avail.QuadPart / 1073741824.0;
        }

        return raduk::core::EvaluateReadiness(ri);
    };


    gotoPanel.SetLocation(raduk::core::RigConfig::Get().siteLatDeg,
                          raduk::core::RigConfig::Get().siteLonDeg);

    gotoPanel.Create(window.Handle(), 0, 0, 500, 750);
    if (cam.IsOpen()) gotoPanel.SetPixelSizeUm(cam.Describe().pixelSizeUm);

    // ── Sky Map (Phase 6.1) ────────────────────────────────────
    // Positioned to the right of the GoTo panel
    // Click any object → GoTo fires automatically
    //
    // ── Phase 90: there are two ────────────────────────────────
    //
    // A sky map is the single best thing to have on a wall at a star
    // party -- it answers "what are we looking at and where is it"
    // without anyone having to ask. But that is the map doing a job for
    // other people, and it leaves the owner without one to drive from.
    //
    // So: skyMap stays where it is, maximised on whichever screen the
    // layout gives it, and skyMap2 opens on the control screen. M and
    // Shift+M. Everything either of them can do, both can do -- they
    // are fed and wired through kMaps below rather than by repeating
    // each line, because a pair of objects that must be kept in step by
    // hand is the shape of defect this file already has five of (D3).
    raduk::gui::SkyMapWindow skyMap;    // the one on the wall
    raduk::gui::SkyMapWindow skyMap2;   // the one to drive from
    raduk::gui::SkyMapWindow* const kMaps[] = { &skyMap, &skyMap2 };

    {
        // Both open centred on the primary; the workspace layout moves
        // them afterwards. The second is smaller because its default
        // home is the control screen, where it shares space with the
        // preview rather than owning a monitor.
        const int sw = GetSystemMetrics(SM_CXSCREEN);
        const int sh = GetSystemMetrics(SM_CYSCREEN);
        const int mw = 620, mh = 640;
        skyMap.Create(window.Handle(), (sw - mw) / 2, (sh - mh) / 2, mw, mh);
        const int w2 = 560, h2 = 580;
        skyMap2.Create(window.Handle(), (sw - w2) / 2, (sh - h2) / 2, w2, h2);
    }
    for (auto* m : kMaps) { m->SetMount(mount); m->Hide(); }
    // Phase 213.0: the wall map carries the legend and the next-launch card.
    skyMap.SetShowcase(true);

    // ── Phase 42: five-monitor workspace ──────────────────────
    // Detect how many screens there are, pick the layout profile for
    // that count, and open every window already on the screen it
    // belongs on. Keyed by COUNT so the app has a sane answer for five
    // screens, for one, and for whatever it finds in between, rather
    // than one saved arrangement that is wrong as soon as a cable
    // moves. Everything it does is clamped to the current desktop:
    // a window placed where no monitor is would be invisible but
    // focusable, which looks exactly like a broken feature.
    raduk::gui::WorkspaceLayout workspace;
    const std::string kWorkspacePath = "workspace.ini";
    // 134.5: the dock and a group left in fullscreen. Its own file, beside
    // workspace.ini: WorkspaceLayout::Save rewrites that one whole.
    static const std::string kDockPath = "dock.ini";
    bool workspaceHadConfig = false;
    workspace.SetLogCallback([](const std::string& m) { Log("%s\n", m.c_str()); });
    workspace.Detect();
    workspaceHadConfig = workspace.Load(kWorkspacePath);
    workspace.SelectProfile();

    // Click-to-GoTo: sky map click → GoToPanel.RequestGoTo
    // This triggers profile auto-load + mount slew + all status updates
    // Same code path as clicking GOTO SELECTED in the GoTo panel
    // Whatever we slew to becomes the TELESCOPE card's GoTo target, by
    // every route. That box is the input to a button that moves the
    // telescope, and it used to hold whatever was last typed -- so after
    // slewing to Saturn from the map, GOTO still said Jupiter, and a
    // mis-click sent the mount somewhere nobody had asked for.
    gotoPanel.SetTargetChangedCallback([&](const std::string& name) {
        controls.SetGoToTarget(name);
        // Phase 162: any slew leaves the section the map's GOTO went to.
        // The map's own slew sets it again once this has returned.
        moonRec.armed.clear();
    });

    // Both maps, same handler. Either can start a slew, and both ask
    // for the click-to-confirm first -- that guard is the reason a map
    // is safe to leave on a screen at an event, and it does not become
    // optional just because there are two of them now.
    // ── Phase 176.0: a pointing record on every GoTo, sync and lock ──
    // One row per event in data\pointing_log.csv and a [POINT] log line:
    // the measurement behind "after an ALIGN, a slew back two hours later
    // misses by several degrees" (core/PointingRecord.h).
    struct { std::string name; double raH = 0, decDeg = 0; bool valid = false; } lastGoTo;
    // Phase 176.5: LOCATE. The search itself is pure (core/LocateSearch.h);
    // the frame the owner had is kept here and given back when it ends.
    raduk::core::LocateSearch locate;
    struct { bool saved = false; int w = 0, h = 0, cx = 0, cy = 0;
             bool restoreOnLock = false;
             raduk::core::LocateSearch::State lastState = raduk::core::LocateSearch::State::Idle;
    } locateFrame;
    // Phase 208.0: CHASE. The last minute of frames while PLANET LOCK is on,
    // the lock's calibration and the hand control's position near them, so
    // LOCATE pressed after the planet left the frame searches where it went
    // (core/ChaseSolve.h). Main thread only.
    raduk::core::ChaseRecorder chaseRec;
    struct {
        bool on = false;              // the running LOCATE is a chase
        bool baseMount = false;       // from the hand control's position near the loss (else round the GoTo's target)
        double baseRa = 0, baseDec = 0;   // J2000, the hand control's frame
        raduk::core::ChaseLoss loss;
        raduk::core::ChaseTuning tune;
        bool offered = false;         // the "press LOCATE to chase it" line, once per loss
        double offeredFor = -1.0;
        double altDeg = 45.0;         // the planet's altitude, from the last position read
        double lastMountRead = -1e9;
        bool   missRead = false;      // a position read on the first frame without the planet
    } chaseRun;
    // Phase 208.0: a found planet off the middle of the frame is brought to
    // the middle by one GoTo before PLANET LOCK takes it (2026-12-11: found
    // 0.35 deg off at the edge, then calibration refused it there).
    struct { bool on = false; double t0 = 0; bool moved = false; } locateCentre;
    // Phase 208.1: the hand control against the sky, from centred locks.
    raduk::core::PointingOffsetKeeper ptOffset;
    std::mutex ptOffsetMx;
    auto rigF = [](const char* k, double d) {
        char b[32] = {};
        GetPrivateProfileStringA("Rig", k, "", b, sizeof b, raduk::core::RigConfig::PublicIniPath().c_str());
        return b[0] ? std::atof(b) : d;
    };
    auto rigS = [](const char* k, const char* d) {
        char b[32] = {};
        GetPrivateProfileStringA("Rig", k, d, b, sizeof b, raduk::core::RigConfig::PublicIniPath().c_str());
        return std::string(b);
    };
    auto steadyNowS = []() {
        return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
    };
    static std::mutex pointingMx;
    auto recordPointing = [&](const char* kind, const std::string& target, double raH, double decDeg) {
        std::lock_guard<std::mutex> lk(pointingMx);
        raduk::core::PointingRecord r;
        r.kind = kind; r.target = target;
        {
            std::time_t t = std::time(nullptr); std::tm g{}; gmtime_s(&g, &t);
            char b[32]; std::strftime(b, sizeof(b), "%Y-%m-%dT%H:%M:%SZ", &g); r.utc = b;
        }
        const auto& rig = raduk::core::RigConfig::Get();
        r.lstHours = raduk::core::LocalSiderealHours();
        r.latDeg = rig.siteLatDeg; r.lonDeg = rig.siteLonDeg;
        r.raJ2000H = raH; r.decJ2000 = decDeg;
        double raD = 0, decD = 0;
        raduk::core::PrecessJ2000ToDate(raH * 15.0, decDeg, raduk::core::CurrentJulianDate(), raD, decD);
        r.raDateH = raD / 15.0; r.decDate = decD;
        raduk::core::RADecToAltAzNow(r.raDateH, r.decDate, r.appAlt, r.appAz);
        if (mount && mount->IsConnected()) {
            double mr = 0, md = 0, ma = 0, mz = 0;
            if (mount->GetRADec(mr, md)) { r.mountRaH = mr; r.mountDec = md; }
            if (mount->GetAltAz(ma, mz)) { r.mountAlt = ma; r.mountAz = mz; }
        }
        Log("%s", raduk::core::PointingLogLine(r).c_str());
        tel::Emit(tel::PointingRow(r, tel::SessionId()));   // phase 196.1
        const std::string path = raduk::core::Paths::Data() + "\\pointing_log.csv";
        const bool fresh = GetFileAttributesA(path.c_str()) == INVALID_FILE_ATTRIBUTES;
        FILE* f = nullptr;
        if (fopen_s(&f, path.c_str(), "a") == 0 && f) {
            if (fresh) fputs(raduk::core::PointingCsvHeader().c_str(), f);
            fputs(raduk::core::PointingCsvLine(r).c_str(), f);
            fclose(f);
        }
    };
    // ── Phase 176.2: the alt-az pointing model ───────────────
    // Fitted in the mount's own frame from points where the app knows both
    // where the tube really points and where the mount says it does: an
    // ALIGN, a plate solve, and PLANET LOCK centred on the GoTo target.
    // With it on (rig.ini AltAzModel=1, the default) those no longer sync
    // the hand control: a sync changes the hand control's model under the
    // points already fitted. The hand control keeps its Quick Align as a
    // fixed frame and the app corrects every GoTo instead.
    const bool altAzModelOn = GetPrivateProfileIntA("Rig", "AltAzModel", 1,
                                  raduk::core::RigConfig::PublicIniPath().c_str()) != 0;
    raduk::core::AltAzPointingModel altAzModel;
    {   // Phase 218.0: over this rms the model is held back (rig.ini, arcminutes).
        char b[32] = {};
        GetPrivateProfileStringA("Rig", "PointingModelMaxRmsArcmin", "", b, sizeof b,
                                 raduk::core::RigConfig::PublicIniPath().c_str());
        const double v = b[0] ? atof(b) : raduk::core::AltAzPointingModel::kMaxRmsArcmin;
        altAzModel.SetMaxRmsArcmin(std::isfinite(v) ? v : raduk::core::AltAzPointingModel::kMaxRmsArcmin);
    }
    raduk::core::TrackLearner trackLearn;   // 2026-12-06: points along a held lock
    std::mutex altAzMx;   // the solve worker queues points
    struct AltAzPending { double raJ, decJ, mAlt, mAz; std::string src, target; };
    std::vector<AltAzPending> altAzQueue;
    const std::string altAzPath = raduk::core::Paths::Data() + "\\pointing_model.csv";
    auto altAzTrueNow = [](double raJ, double decJ, double& alt, double& az) {
        double raD = 0, decD = 0;
        raduk::core::PrecessJ2000ToDate(raJ * 15.0, decJ, raduk::core::CurrentJulianDate(), raD, decD);
        raduk::core::RADecToAltAzNow(raD / 15.0, decD, alt, az);
    };
    auto altAzSave = [&]() {
        FILE* f = nullptr;
        if (fopen_s(&f, altAzPath.c_str(), "w") == 0 && f) {
            fputs(altAzModel.ToCsv().c_str(), f);
            fclose(f);
        }
    };
    if (altAzModelOn) {
        if (alignedAtStart) {
            // The hand control kept its alignment, so its frame is the one
            // the saved points were measured in.
            FILE* f = nullptr; std::string text;
            if (fopen_s(&f, altAzPath.c_str(), "r") == 0 && f) {
                char buf[512];
                while (fgets(buf, sizeof buf, f)) text += buf;
                fclose(f);
            }
            if (altAzModel.FromCsv(text) > 0) {
                altAzModel.Fit();
                // 2026-12-19: on probation. The owner Quick Aligns before
                // launch, so "aligned at start" may be a fresh alignment
                // after a power cycle; the first point of this launch tests
                // these (AltAzPointingModel::CheckFrame).
                const double nowS = (double)std::time(nullptr);
                altAzModel.MarkLoaded(nowS);
                Log("%s (loaded, newest %.1f h old; %s)\n", altAzModel.Summary().c_str(),
                    altAzModel.NewestAgeHours(nowS),
                    altAzModel.HeldByRms() ? "held back: its rms is over the limit, so the next ALIGN starts it again"
                    : altAzModel.Confirmed() ? "applied; the first new point checks them"
                                           : "not applied until a new point agrees with them");
            }
        } else if (GetFileAttributesA(altAzPath.c_str()) != INVALID_FILE_ATTRIBUTES) {
            // Not aligned at start: re-aligned or power-cycled since, so the
            // old points describe a frame that no longer exists.
            altAzSave();   // writes an empty model
            Log("[POINT] model: the mount was not aligned at start - previous points dropped\n");
        }
    } else {
        Log("[POINT] model: off (rig.ini AltAzModel=0): each ALIGN syncs the hand control and replaces the "
            "last sync; ALIGN points are still recorded in telemetry.db (align_point)\n");
    }
    // 2026-12-19 (the owner): every ALIGN, solve and centred lock stamped in
    // telemetry.db, with what the model made of it (TelemetryRecords.h
    // AlignPointRow). Main thread or any; Emit only queues.
    auto alignRow = [&](raduk::core::telemetry::AlignPointIn a) {
        if (a.mode.empty()) a.mode = altAzModelOn ? "model" : "sync";
        tel::Emit(tel::AlignPointRow(a, tel::UtcMsNow(), tel::SessionId()));
    };
    // Capture where the mount says it is now, and queue the point; the
    // 500 ms tick fits it (Log and the file are main-thread only).
    // Phase 176.4: assigned below, once the maps' hooks are in scope; the
    // advice waits for the notification bar (it does not exist yet here).
    std::function<void(bool)> altAzPushToMapsLocked = [](bool) {};
    std::string altAzAdvice;
    auto altAzQueuePoint = [&](double raJ, double decJ, const char* src,
                               const std::string& target = std::string()) -> bool {
        if (!altAzModelOn || !mount || !mount->IsConnected()
            || !raduk::core::RigConfig::Get().SiteIsSet()) return false;
        double ma = 0, mz = 0;
        if (!mount->GetAltAz(ma, mz)) return false;
        std::lock_guard<std::mutex> lk(altAzMx);
        altAzQueue.push_back({raJ, decJ, ma, mz, src, target});
        return true;
    };
    auto altAzDrain = [&]() {
        std::vector<AltAzPending> q;
        { std::lock_guard<std::mutex> lk(altAzMx); q.swap(altAzQueue); }
        for (const auto& p : q) {
            raduk::core::AltAzPoint pt;
            pt.mAlt = p.mAlt; pt.mAz = p.mAz; pt.src = p.src;
            pt.t = (double)std::time(nullptr);
            altAzTrueNow(p.raJ, p.decJ, pt.tAlt, pt.tAz);
            const double sep = std::hypot(pt.tAlt - pt.mAlt,
                raduk::core::AltAzPointingModel::Wrap180(pt.tAz - pt.mAz)
                    * std::cos(pt.tAlt * 3.14159265358979 / 180.0));
            raduk::core::telemetry::AlignPointIn row;
            row.target = p.target; row.kind = p.src;
            row.raJ2000H = p.raJ; row.decJ2000 = p.decJ;
            row.trueAlt = pt.tAlt; row.trueAz = pt.tAz; row.hcAlt = pt.mAlt; row.hcAz = pt.mAz;
            {
                // Phase 201's position, which a sync does not move: the
                // frame a later model could be fitted in. Never waits on
                // HOME's lock (this is the half-second tick).
                std::unique_lock<std::mutex> hl(homeMx, std::try_to_lock);
                double fa = 0, fz = 0;
                if (hl.owns_lock() && pointDrift.Position(fa, fz)) {
                    row.frame = pointDrift.FromCounts() ? "counts" : "hc";
                    row.frameAlt = fa; row.frameAz = fz;
                }
            }
            // More than 10 degrees is a misidentified target, not pointing.
            if (sep > 10.0) {
                Log("[POINT] model: %s point refused - %.1f deg from where the mount says it is\n",
                    p.src.c_str(), sep);
                row.outcome = "refused";
                row.detail = "over 10 deg from the mount's position: the wrong target";
                alignRow(row);
                continue;
            }
            std::lock_guard<std::mutex> lk(altAzMx);
            // 2026-12-19: the first point of this launch tests the points
            // loaded from the file. Agreeing, they stand and apply; not,
            // they were measured in another alignment: archived, and the
            // model starts again from this point.
            double missDeg = 0;
            const auto fr = altAzModel.CheckFrame(pt, missDeg);
            bool restarted = false;
            if (fr == raduk::core::AltAzPointingModel::Frame::Agrees) {
                altAzModel.Confirm();
                row.checkMissArcmin = missDeg * 60.0;
                Log("[POINT] model: the loaded points agree with this %s point (%.1f' off what they predict) - kept and applied\n",
                    p.src.c_str(), missDeg * 60.0);
            } else if (fr == raduk::core::AltAzPointingModel::Frame::Disagrees) {
                row.checkMissArcmin = missDeg * 60.0;
                std::time_t tt = std::time(nullptr); std::tm lt{}; localtime_s(&lt, &tt);
                char stamp[32]; std::strftime(stamp, sizeof stamp, "%Y%m%d_%H%M%S", &lt);
                const std::string arch = raduk::core::Paths::Data() + "\\pointing_model_" + stamp + ".csv";
                CopyFileA(altAzPath.c_str(), arch.c_str(), FALSE);
                const size_t had = altAzModel.Points().size();
                altAzModel.Clear();
                restarted = true;
                Log("[POINT] model: the %zu loaded points miss this %s point by %.2f deg (over %.1f): a different "
                    "alignment. Kept in %s; the model starts again from this point\n",
                    had, p.src.c_str(), missDeg, raduk::core::AltAzPointingModel::kFrameTolDeg, arch.c_str());
                altAzAdvice = "Pointing model: the saved points did not fit this alignment, so it starts "
                              "again from this point. The old points are kept beside it.";   // the next tick shows it
            }
            // Phase 218.0: a model held back for its rms (its points
            // disagree: a clutch slip or a re-alignment between them) is
            // started again by an ALIGN, so its points share one frame.
            if (!restarted && p.src == "align" && altAzModel.HeldByRms()) {
                std::time_t tt = std::time(nullptr); std::tm lt{}; localtime_s(&lt, &tt);
                char stamp[32]; std::strftime(stamp, sizeof stamp, "%Y%m%d_%H%M%S", &lt);
                const std::string arch = raduk::core::Paths::Data() + "\\pointing_model_" + stamp + ".csv";
                CopyFileA(altAzPath.c_str(), arch.c_str(), FALSE);
                Log("[POINT] model: held back at rms %.1f' over %zu points (limit %.0f'): this ALIGN starts it again; "
                    "the old points are kept in %s\n", altAzModel.RmsArcmin(), altAzModel.Points().size(),
                    altAzModel.MaxRmsArcmin(), arch.c_str());
                altAzModel.Clear();
                restarted = true;
                altAzAdvice = "Pointing model: its points disagreed, so this ALIGN starts it again. "
                              "The old points are kept beside it.";
            }
            // 176.6: a point within a degree of one already held replaces
            // it, so repeated locks on one planet do not stack up there.
            const bool replaced = altAzModel.AddMerging(pt, 1.0);
            altAzModel.Trim(40);
            const bool heldBefore = altAzModel.HeldByRms();
            altAzModel.Fit();
            altAzSave();
            if (altAzModel.HeldByRms() && !heldBefore) {
                Log("[POINT] model: held back - %zu points fit to %.1f' rms, over %.0f' (they disagree: a clutch "
                    "slip or a re-alignment between them). GoTos go where the hand control says until an ALIGN "
                    "starts the model again\n", altAzModel.Points().size(), altAzModel.RmsArcmin(),
                    altAzModel.MaxRmsArcmin());
                altAzAdvice = "Pointing model held back: its points disagree (rms over 10'). GoTos use the hand "
                              "control; your next ALIGN on a star or the Moon starts the model again.";
            }
            altAzPushToMapsLocked(true);   // 176.4; 176.6: shown for a minute
            Log("[POINT] model: %s %s point%s%s, %.1f' off before\n", replaced ? "~ (replaced the one near it)" : "+",
                p.src.c_str(), p.target.empty() ? "" : " on ", p.target.c_str(), sep * 60.0);
            Log("%s\n", altAzModel.Summary().c_str());
            slog.Mount("Pointing model: %zu points, %d terms, rms %.1f'",
                       altAzModel.Points().size(), altAzModel.TermsUsed(), altAzModel.RmsArcmin());
            row.outcome = restarted ? "restarted" : replaced ? "replaced" : "added";
            row.modelPoints = (int)altAzModel.Points().size();
            row.modelTerms = altAzModel.TermsUsed();
            row.modelRmsArcmin = altAzModel.RmsArcmin();
            if (!altAzModel.Limit().empty()) row.detail = "held back: " + altAzModel.Limit();
            alignRow(row);
        }
    };
    // Phase 176.4: the model on the sky maps. Called with altAzMx held.
    altAzPushToMapsLocked = [&](bool pulse) {
        std::vector<raduk::gui::SkyMapWindow::ModelPointView> v;
        const auto& pts = altAzModel.Points();
        for (size_t i = 0; i < pts.size(); ++i)
            v.push_back({pts[i].tAlt, pts[i].tAz, altAzModel.ResidualArcmin(i), pts[i].t, pts[i].src});
        std::string sum;
        if (!pts.empty()) {
            char b[128];
            const double ageH = ((double)std::time(nullptr) - altAzModel.NewestT()) / 3600.0;
            std::snprintf(b, sizeof b, "Pointing model: %zu pts, %d terms, rms %.1f', newest %.1f h old",
                          pts.size(), altAzModel.TermsUsed(), altAzModel.RmsArcmin(), ageH);
            sum = b;
        }
        for (auto* m : kMaps) m->SetModelPoints(v, sum, pulse);
    };
    if (altAzModelOn) {
        std::lock_guard<std::mutex> lk(altAzMx);
        altAzPushToMapsLocked(false);
        // The crosshair: where the tube really points, not where the hand
        // control thinks it does.
        for (auto* m : kMaps)
            m->SetMountCorrector([&](double& ra, double& dec) {
                std::lock_guard<std::mutex> lk2(altAzMx);
                if (!altAzModel.Active()) return;
                double ma = 0, mz = 0, dh = 0, dA = 0;
                altAzTrueNow(ra, dec, ma, mz);   // the claim, in alt/az
                altAzModel.Correction(ma, mz, dh, dA);
                double raD = 0, decD = 0, raJ = 0, decJ = 0;
                raduk::core::AltAzToRADecNow(ma + dh, raduk::core::AltAzPointingModel::Wrap360(mz + dA), raD, decD);
                raduk::core::PrecessDateToJ2000(raD * 15.0, decD, raduk::core::CurrentJulianDate(), raJ, decJ);
                ra = raJ / 15.0; dec = decJ;
            });
    }
    // 2026-12-19 (the owner's yes): PLANET LOCK works out its base rates,
    // zenith lockout and cos(alt) rescale where the tube really points.
    // With the model on, ALIGN does not sync the hand control, so its own
    // alt/az keeps Quick Align's error. Guide thread: altAzMx only, which no
    // holder keeps while it waits on the tracker.
    if (altAzModelOn)
        tracker.SetPointingCorrector([&](double& alt, double& az) {
            std::lock_guard<std::mutex> lk(altAzMx);
            return altAzModel.CorrectedPosition(alt, az, 5.0);
        });
    gotoPanel.SetSyncOverride([&](double ra, double dec, const char* src) {
        const bool kept = altAzQueuePoint(ra, dec, src, lastGoTo.valid ? lastGoTo.name : std::string());
        if (!kept) { std::lock_guard<std::mutex> lk(ptOffsetMx); ptOffset.Reset(); }   // 208.1: the hand control is synced
        return kept;
    });
    // Phase 208.1: a GoTo aimed by the last centred lock's offset (the hand
    // control against the sky), when the alt-az model is not applied.
    // rig.ini GoToLockOffset=0 turns it off; GoToLockOffsetMaxMin (45) is how
    // old an offset may be.
    auto aimByLockOffset = [&](double& ra, double& dec) -> bool {
        if (rigF("GoToLockOffset", 1.0) == 0.0 || !raduk::core::RigConfig::Get().SiteIsSet()) return false;
        double ta = 0, tz = 0;
        altAzTrueNow(ra, dec, ta, tz);
        if (ta < 0) return false;
        double ha = 0, hz = 0;
        raduk::core::PointingOffsetSample cur;
        {
            std::lock_guard<std::mutex> lk(ptOffsetMx);
            const double now = (double)std::time(nullptr), maxAge = rigF("GoToLockOffsetMaxMin", 45.0) * 60.0;
            if (!ptOffset.Aim(now, maxAge, ta, tz, ha, hz)) return false;
            ptOffset.Current(now, maxAge, cur);
        }
        double raD = 0, decD = 0, raJ = 0, decJ = 0;
        raduk::core::AltAzToRADecNow(ha, hz, raD, decD);
        raduk::core::PrecessDateToJ2000(raD * 15.0, decD, raduk::core::CurrentJulianDate(), raJ, decJ);
        Log("[OFFSET] GoTo aimed by the last centred lock (%s, %.0f min ago): %+.1f' alt, %+.1f' az\n",
            cur.target.c_str(), ((double)std::time(nullptr) - cur.t) / 60.0, cur.dAltDeg * 60.0, cur.dAzDeg * 60.0);
        ra = raJ / 15.0; dec = decJ;
        return true;
    };
    gotoPanel.SetAltAzGoTo([&](double& ra, double& dec) -> bool {
        if (!altAzModelOn) return aimByLockOffset(ra, dec);
        std::lock_guard<std::mutex> lk(altAzMx);
        if (!altAzModel.Active()) return aimByLockOffset(ra, dec);
        double ta = 0, tz = 0;
        altAzTrueNow(ra, dec, ta, tz);
        if (ta < 0) return false;
        double ma = 0, mz = 0;
        altAzModel.MountForTrue(ta, tz, ma, mz);
        const double dAlt = ma - ta;
        const double dAz  = raduk::core::AltAzPointingModel::Wrap180(mz - tz);
        // A correction of more than 5 degrees means the model is wrong, not
        // the mount; send the plain GoTo and say so.
        if (std::hypot(dAlt, dAz * std::cos(ta * 3.14159265358979 / 180.0)) > 5.0) {
            Log("[POINT] model GoTo: correction over 5 deg refused - %s\n", altAzModel.Summary().c_str());
            return false;
        }
        double raD = 0, decD = 0, raJ = 0, decJ = 0;
        raduk::core::AltAzToRADecNow(ma, mz, raD, decD);
        raduk::core::PrecessDateToJ2000(raD * 15.0, decD, raduk::core::CurrentJulianDate(), raJ, decJ);
        Log("[POINT] model GoTo: %+.1f' alt, %+.1f' az (%d terms, %zu points)\n",
            dAlt * 60.0, dAz * 60.0, altAzModel.TermsUsed(), altAzModel.Points().size());
        ra = raJ / 15.0; dec = decJ;
        return true;
    });

    // Phase 182.1: GOTO + RUNS. The bound the GoTo tab's RUNS row gave,
    // applied to the next RUNS this chain starts (and to no other: the
    // rail's RUNS keeps rig.ini's run count, and a night plan's visit has
    // its own end). Set by the GoTo panel's callback, armed until the
    // GoTo lands and PLANET LOCK starts.
    struct PendingRunsBound {
        bool armed = false;      // a GOTO + RUNS is waiting for its slew
        bool applyNext = false;  // the next startRunsAs takes the bound
        std::string target;
        raduk::gui::GoToPanel::RunsBound b;
    } runsBound;
    // Phase 182.2: the end of the night plan's visit whose RUNS start next
    // (UT), so they go on for the whole slot rather than AutorunRuns runs.
    double nightSlotEndJd = 0.0;
    gotoPanel.SetGoToStartCallback([&](double ra, double dec, const std::string& name) {
        // Phase 182.1: a GoTo to anything else disarms a waiting GOTO + RUNS.
        if (runsBound.armed && name != runsBound.target) {
            runsBound.armed = false;
            Log("[AUTORUN] GOTO + RUNS for %s dropped: a GoTo to %s\n", runsBound.target.c_str(), name.c_str());
        }
        if (locate.Active()) locate.Abort("a new GoTo");   // 176.5
        chaseRec.Clear(); chaseRun.on = false; locateCentre.on = false;   // 208.0: a loss before this GoTo is not chased
        lastGoTo.name = name; lastGoTo.raH = ra; lastGoTo.decDeg = dec; lastGoTo.valid = true;
        relockGoToStart = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();   // 202.2
        recordPointing("goto", name, ra, dec);
        // Phase 176.4: a target far from every model point is where the
        // model extrapolates. Say so, and name a bright star near it.
        if (altAzModelOn) {
            double ta = 0, tz = 0, nearDeg = -1;
            altAzTrueNow(ra, dec, ta, tz);
            { std::lock_guard<std::mutex> lk(altAzMx); nearDeg = altAzModel.NearestPointDeg(ta, tz); }
            if (nearDeg > 30.0) {
                std::string star; double sep = 0;
                const bool haveStar = raduk::gui::MountController::NearestAlignStar(ra, dec, 20.0,
                    [&](double r, double d) { double a = 0, z = 0; altAzTrueNow(r, d, a, z); return a; },
                    star, sep);
                char b[256];
                if (haveStar)
                    std::snprintf(b, sizeof b, "%s is %.0f deg from every pointing-model point; for a "
                                  "better GoTo here, ALIGN on %s first (%.0f deg from it)",
                                  name.c_str(), nearDeg, star.c_str(), sep);
                else
                    std::snprintf(b, sizeof b, "%s is %.0f deg from every pointing-model point; an ALIGN "
                                  "near it would improve GoTos here", name.c_str(), nearDeg);
                Log("[POINT] %s\n", b);
                altAzAdvice = b;   // shown on the next 500 ms tick
            }
        }
    });

    for (auto* m : kMaps)
        m->SetGoToCallback([&](double ra, double dec, const std::string& name) {
            Log("[SKYMAP] GoTo: %s (%.4fh, %.4f\u00B0)\n", name.c_str(), ra, dec);
            slog.Mount("SkyMap GoTo: %s", name.c_str());
            gotoPanel.RequestGoTo(ra, dec, name);
        });

    // Phase 50a: Object Info Panel — shown on right-click (sky map) or
    // double-click (Tonight planner)
    raduk::gui::ObjectInfoPanel objectInfo;
    objectInfo.Create(window.Handle());
    // DB wired after aiChat is created below — see "Phase 50a DB wire" comment
    // GoTo from info panel — same path as sky map GoTo
    objectInfo.SetGoToCallback([&](const std::string& name) {
        gotoPanel.RequestGoToByName(name);
    });
    // Wire sky map right-click → info panel, from either map
    for (auto* m : kMaps)
        m->SetInfoCallback([&](const std::string& name,
                               float alt, float az, float mag) {
            objectInfo.ShowObject(name, alt, az, mag);
        });
    // Wire Tonight planner double-click → info panel
    gotoPanel.SetInfoCallback([&](const std::string& name,
                                  float alt, float az, float mag) {
        objectInfo.ShowObject(name, alt, az, mag);
    });

    // 2026-11-24: a bright target still not in the frame after a GoTo is
    // the mark of a stale alignment (core/GoToMiss.h).
    static raduk::core::GoToMissWatch gotoMiss;
    static std::mutex gotoMissMx;   // the GoTo callback and the readout tick may be different threads
    auto gotoMissNow = []() -> double {
        return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
    };
    gotoPanel.SetGoToCompleteCallback([&](const std::string& target) {
        Log("[GOTO] Slew to '%s' complete — starting acquisition in 3s\n",
            target.c_str());
        if (lastGoTo.valid) recordPointing("arrive", lastGoTo.name, lastGoTo.raH, lastGoTo.decDeg);   // 176.0
        relockGoToArrive = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();   // 202.2
        { std::lock_guard<std::mutex> lk(gotoMissMx); gotoMiss.GoToComplete(target, gotoMissNow()); }
        slog.Mount("GoTo complete: %s — acquisition armed", target.c_str());

        tracker.Reset();
        controls.SetSkyMapLocked(false);  // clear stale lock from previous target

        workers.Spawn([&, target]() {
            if (!workers.SleepFor(3000)) return;
            PostMessage(window.Handle(), WM_USER + 10, 0, 0);
        });
    });

    // Auto-load matching camera profile when GoTo is issued
    // Matches by name prefix (case-insensitive):
    //   "Jupiter" / "M*"  → exact profile name match
    //   Messier objects   → DSO profile
    //   Unknown           → no profile change
    // Phase 85: filled in further down, once applyFormat and the panel
    // setters are in scope. Declared here because the callbacks below
    // are registered before that point and capture it by reference --
    // they run later, by which time it holds both hooks.
    ProfileApplyHooks profileHooks;

    gotoPanel.SetLogCallback([&](const std::string& m) {
        Log("[GOTO] %s\n", m.c_str());
        slog.Mount("%s", m.c_str());
    });
    // ── Phase 97.5: the two edges of a mosaic panel ───────────
    //
    // The panel drives the mount; the recorder lives here, so the two
    // capture edges come back out as callbacks. Wiring them is what
    // ENABLES mosaics at all -- StartMosaic refuses without them,
    // rather than slewing eighteen times and recording nothing.
    //
    // Each panel is its own recording, which is what a stacker wants:
    // eighteen files to register separately and then join, not one
    // file containing eighteen different parts of the Moon.
    // Phase 108: this run's window, worked out when it starts. 0 is none.
    // Phase 108's derotation window is held by core.recCtl (phase 153.2).

    // Phase 113: a sequence of runs. It presses the same RECORD and the
    // same autofocus as a person does, so a press from it has to be told
    // apart from a person's, which stops it.
    auto& autorun = core.arCtl.runner;   // phase 153.3: AppCore's AutorunController
    // Phase 114: how the sky is doing against tonight's best, and the
    // runs so far, for the list written when the sequence ends.
    auto& seeing = core.seeing;          // phase 153.3: owned by AppCore
    // Phase 138: an hourly SEEING line in the session log, the forecast
    // Leoben passed on beside the seeing measured that hour.
    raduk::core::SeeingTally seeingTally;
    // Phase 188.1: seeing in arcseconds (core/SeeingFeed.h). Held here,
    // not inside the loop's block, since 188.1b: the status window, Dash
    // and the REPORT state read what it last worked out (seeingNow).
    raduk::core::SeeingFeed seeingFeed;
    raduk::core::SeeingNow  seeingNow;
    uint64_t    seeingLastFrame = 0;
    std::string seeingLastText;
    double      seeingShakeSaidAt = -1e9;   // 188.1b: the shake notice, at most every 10 minutes
    raduk::core::FadeWatch fadeWatch;   // 133.2
    // Phase 139.3: autofocus readiness, and when a fade last fired.
    auto lastFadeAt = std::chrono::steady_clock::now() - std::chrono::hours(1);
    raduk::core::AfReadyOut afReady;
    // The sequence's runs, its Jupiter note and its announcements are held
    // by core.arCtl (phase 153.3).

    // Phase 157.0c: called right before every recording starts, so a frame
    // widened for acquisition is never what gets recorded. Filled in below,
    // beside applyFormat, which it needs and which is defined later.
    std::function<void()> restoreBeforeRecording = []() {};

    gotoPanel.SetMosaicCapture(
        [&](int ordinal, int total) -> bool {
            if (capturer.IsRecording()) {
                Log("[MOSAIC] already recording; refusing panel %d\n",
                    ordinal);
                return false;
            }
            // roiBits, not a literal: it tracks what the camera GAVE
            // us rather than what was asked for, which is the whole
            // reason it exists and the reason the RECORD button was
            // wrong about it once already.
            //
            // Phase 108: the config still holds the last planet's window.
            core.recCtl.ClearDerotWindow();
            {
                CaptureConfig mc = capturer.Config();
                mc.derotationStopSec = 0.0;
                capturer.SetConfig(mc);
            }
            restoreBeforeRecording();   // phase 157.0c
            if (!capturer.StartRecording(roiWidth, roiHeight, roiBits)) {
                Log("[MOSAIC] StartRecording failed on panel %d\n", ordinal);
                return false;
            }
            usbMgr.SetCapturing(true);
            Log("[MOSAIC] panel %d of %d recording\n", ordinal, total);
            slog.Capture("Mosaic panel %d of %d", ordinal, total);
            return true;
        },
        [&]() {
            // A normal finish, so the usual post-capture handling runs
            // for each panel exactly as it would for a manual run.
            capturer.StopRecording();
            usbMgr.SetCapturing(false);
        });

    // ── Phase 116: satellite passes ────────────────────────────
    //
    // The pass thread only posts: recording belongs to this thread.
    gotoPanel.Satellites().SetCaptureHandlers(
        [&]() { PostMessageW(window.Handle(), WM_USER + 12, 0, 0); },
        [&]() { PostMessageW(window.Handle(), WM_USER + 13, 0, 0); });
    gotoPanel.Satellites().SetFrameTap(&satTap);
    gotoPanel.SetSatPreflight(
        [&](const raduk::sky::SatPassInfo& p) -> std::string {
            if (autorun.Running()) return "a sequence of runs is going";
            if (capturer.IsRecording()) return "already recording";
            // Rise, peak and set: a pass is an arc, and these three bound
            // it well enough to catch a wall.
            const auto& rigc = raduk::core::RigConfig::Get();
            if (rigc.KeepOutSet()) {
                for (double a : {p.riseAz, p.peakAz, p.setAz})
                    if (raduk::core::BearingInArc(a, rigc.keepOutStartDeg,
                                                  rigc.keepOutEndDeg))
                        return "that pass crosses the keep-out sector";
            }
            const double after = cordWrap.CumulativeDeg() + p.azTravelDeg;
            if (std::fabs(after) >= cordWrap.Limit())
                return "that pass would wrap the cord";
            // Phase 117: read before the reset below.
            {
                const auto cal = tracker.Calibration();
                raduk::core::GuideResponse r;
                r.exPerMs = cal.exPerMs; r.eyPerMs = cal.eyPerMs;
                r.nxPerMs = cal.nxPerMs; r.nyPerMs = cal.nyPerMs;
                gotoPanel.Satellites().SetImageCalibration(
                    tracker.HasCalibration(), r, cal.altDeg,
                    // The calibration is px per ms of a GUIDE_OFFSET_AS
                    // axis-rate offset now, not of rig.ini's guide rate.
                    raduk::core::CentroidTracker::GUIDE_OFFSET_AS);
            }
            // The correction thread steers this same mount.
            tracker.Reset();
            return "";
        });
    // Debt S3: the satellite desk flies by rate, which no GoTo guard sees,
    // so it asks the Sun guard's state itself: before a pass, and every
    // tick while it flies. Lifted by exactly what lifts the GoTo guard.
    gotoPanel.Satellites().SetSunGuard([&]() -> bool {
#ifdef RADUK_EMULATOR
        if (emuSunGuardOff) return false;
#endif
        return !solarSession.Active();
    });

    // ── The profile follows the target (2026-11-15) ───────────────
    //
    // A GoTo or an ALIGN names what the scope is pointed at, and the
    // active profile -- the status bar's [name], the OUTPUT tab's
    // profile and its note -- follows it. A target with no profile of
    // its own gets one, so its note is about that object: before this,
    // a GoTo to Vega found no "Vega" profile and kept Jupiter's, and the
    // status bar said [Jupiter] while the scope sat on Vega.
    //
    // A lunar feature uses the Moon's profile (one Moon, one note).
    // Otherwise a new profile starts from the settings of its class:
    // Star for a star, DSO for a Messier/NGC/IC object, else the profile
    // in use. It is stamped with the connected camera, and among
    // profiles of the same name one for that camera is preferred.
    //
    // Phase 217.0: fromSlew is true for a GoTo (the GoTo panel, the sky
    // map, APEX, LOCATE's target), false for an ALIGN or the Moon map. A
    // slew to a planet opens the full sensor unless PREFS says Profile ROI
    // (core/SlewFrame.h); the profile's frame is kept for when the planet
    // is locked or a recording starts.
    auto slewFrameAfterApply = [&](const TargetProfile& p, const std::string& target, bool full) {
        if (!full) {
            if (slewHold.Pending())
                Log("[SLEWFRAME] %s: the kept %dx%d frame for %s is dropped\n", target.c_str(),
                    slewHold.ProfileW(), slewHold.ProfileH(), slewHold.Target().c_str());
            slewHold.Disarm();
            if (raduk::core::IsPlanetName(target))
                Log("[SLEWFRAME] %s: the profile's frame (%s)\n", target.c_str(),
                    slewFrameMode == raduk::core::SlewFrameMode::ProfileRoi
                        ? "PREFS: Profile ROI" : "a recording is running");
            return;
        }
        const auto& rgc = raduk::core::RigConfig::Get();
        const int fw = cam.IsOpen() ? cam.MaxWidth()  : rgc.cameraWidth;
        const int fh = cam.IsOpen() ? cam.MaxHeight() : rgc.cameraHeight;
        if (slewHold.Arm(target, p.roiWidth, p.roiHeight, fw, fh)) {
            slewHold.NoteApplied(roiWidth, roiHeight);
            Log("[SLEWFRAME] %s: full frame %dx%d after the slew; the profile's %dx%d comes back "
                "when the planet is locked or a recording starts with it in view\n",
                target.c_str(), roiWidth, roiHeight, slewHold.ProfileW(), slewHold.ProfileH());
            slog.System("Slew to %s: full frame (%dx%d), profile frame %dx%d kept", target.c_str(),
                        roiWidth, roiHeight, slewHold.ProfileW(), slewHold.ProfileH());
        } else {
            Log("[SLEWFRAME] %s: the profile's frame is the full sensor already\n", target.c_str());
        }
    };
    std::function<void(const std::string&, bool)> profileForTarget =
        [&](const std::string& targetName, bool fromSlew) {
        // Typed coordinates name no object: there is nothing to keep a
        // profile for, so the one in use stays.
        if (targetName.empty() || _stricmp(targetName.c_str(), "Manual coords") == 0) return;
        const std::string camName = raduk::core::RigConfig::Get().cameraName;

        std::string want = targetName;
        if (gotoPanel.TargetIsLunarFeature(targetName)) want = "Moon";
        // Phase 216: a lunar feature is a place to hold; the Moon itself
        // is held where PLANET LOCK locks; anything else forgets the Moon.
        {
            double fLat = 0.0, fLon = 0.0;
            if (gotoPanel.LunarFeaturePlace(targetName, fLat, fLon)) {
                moonAnchor.SetHold(fLat, fLon, targetName.substr(targetName.rfind(" - ") == std::string::npos
                                                                     ? 0 : targetName.rfind(" - ") + 3));
                Log("[MOONMAP] hold: %s (lat %.2f lon %.2f), once the picture is matched\n",
                    moonAnchor.HoldName().c_str(), fLat, fLon);
            } else {
                moonAnchor.ClearHold();
                if (want != "Moon") moonAnchor.Forget();
            }
        }
        int idx = profiles.FindForTarget(want, camName);

        if (idx < 0) {
            auto startsWithNum = [&](const char* pre) {
                const size_t n = strlen(pre);
                return targetName.size() > n && _strnicmp(targetName.c_str(), pre, n) == 0 &&
                       (isdigit((unsigned char)targetName[n]) ||
                        (targetName[n] == ' ' && targetName.size() > n + 1 &&
                         isdigit((unsigned char)targetName[n + 1])));
            };
            const bool isDso = startsWithNum("M") || startsWithNum("NGC") || startsWithNum("IC");
            const TargetProfile* seed = nullptr;
            if (TargetIsStar(targetName)) seed = profiles.Find("Star");
            else if (isDso)              seed = profiles.Find("DSO");
            if (!seed) seed = profiles.Active();
            TargetProfile base = seed ? *seed : raduk::profiles::DefaultStar();
            const std::string from = seed ? seed->name : std::string("defaults");
            // Same optics, so where the focuser is now is a better start
            // than the seed's number from another night -- which the
            // focuser guard would refuse anyway when it is far off.
            {
                int fp = 0;
                if (focuser.IsOpen() && focuser.TryGetPosition(fp)) base.focusPosition = fp;
            }
            idx = profiles.CreateFor(targetName, base, camName);
            Log("[PROFILE] Created '%s' for '%s' from the %s profile (camera %s)\n",
                profiles.Profiles()[idx].filename.c_str(), targetName.c_str(),
                from.c_str(), camName.empty() ? "any" : camName.c_str());
            slog.Profile("Created: %s (from %s)", targetName.c_str(), from.c_str());
            std::vector<std::string> names;
            for (const auto& p : profiles.Profiles()) names.push_back(p.name);
            controls.SetProfileNames(names);
        }

        // Phase 217.0: decided once, for both paths below.
        const bool openFull = fromSlew &&
            raduk::core::SlewOpensFull(slewFrameMode, targetName, capturer.IsRecording());
        if (idx == profiles.ActiveIndex() && profiles.Active() &&
            _stricmp(profiles.Active()->name.c_str(), want.c_str()) == 0) {
            controls.SetActiveProfile(idx);
            // Phase 217.0: already on the profile, but a second GoTo to the
            // same planet still opens full (that GoTo can miss as well).
            if (fromSlew) {
                if (openFull && profileHooks.setFormat) {
                    const auto& rgc = raduk::core::RigConfig::Get();
                    const int fw = cam.IsOpen() ? cam.MaxWidth()  : rgc.cameraWidth;
                    const int fh = cam.IsOpen() ? cam.MaxHeight() : rgc.cameraHeight;
                    if (roiWidth < fw || roiHeight < fh) profileHooks.setFormat(fw, fh, roiBits);
                }
                slewFrameAfterApply(profiles.Profiles()[idx], targetName, openFull);
            }
            return;   // already on it: re-applying would move the focuser again
        }
        const TargetProfile p = profiles.Profiles()[idx];
        Log("[PROFILE] Auto-loading '%s' profile for target '%s'\n",
            p.name.c_str(), targetName.c_str());
        slog.Profile("Auto: %s → %s", targetName.c_str(), p.name.c_str());
        profiles.SetActive(idx);
        // 2026-11-28, the owner: stop GoTo moving the focuser. A profile's
        // saved position is a number from another night (Saturn 168,665,
        // the Moon 179,746, against a real focus near 170,923 on
        // 2026-11-23), and every optical target focuses at the same place
        // on this train. A GoTo now leaves the focuser where it is; LOAD
        // still applies the saved position. rig.ini GoToMovesFocuser=1
        // restores the old behaviour.
        const bool moveFocus = GetPrivateProfileIntA("Rig", "GoToMovesFocuser", 0,
                                   raduk::core::RigConfig::PublicIniPath().c_str()) != 0;
        if (!moveFocus && focuser.IsOpen())
            Log("[PROFILE] '%s': focuser left at %d (a GoTo does not move it; GoToMovesFocuser=0)\n",
                p.name.c_str(), focuser.GetPosition());
        // Phase 217.0: everything the profile says, on the full sensor.
        TargetProfile applied = p;
        if (openFull) { applied.roiWidth = 0; applied.roiHeight = 0; }
        ApplyProfile(applied, &cam,
            (moveFocus && focuser.IsOpen()) ? &focuser : nullptr,
            mount, slog, profileHooks);
        if (fromSlew) slewFrameAfterApply(p, targetName, openFull);
        else          slewHold.Disarm();   // ALIGN or the Moon map: the profile's frame, as it says
        controls.SetActiveProfile(idx);
        CaptureConfig cfg = capturer.Config();
        cfg.filePrefix = p.filePrefix.empty() ? p.name : p.filePrefix;
        capturer.SetConfig(cfg);
    };
    gotoPanel.SetProfileAutoLoadCallback([&](const std::string& name) { profileForTarget(name, true); });
    gotoPanel.SetSyncCallback([&](double ra, double dec) {
        Log("[GOTO] Sync: RA=%.4fh Dec=%.4f\u00B0\n", ra, dec);
        recordPointing("sync", lastGoTo.valid ? lastGoTo.name : std::string("sync"), ra, dec);   // 176.0
        slog.Mount("Sync: RA=%.4fh Dec=%.4f\u00B0", ra, dec);
    });
    Log("[INIT] GoTo panel ready (G key to toggle)\n");

    // ── Floating Mount Controller (Safety Panel) ───────────────
    // Always-on-top WS_EX_TOPMOST window — visible above all apps.
    // Lets you stop the mount even when RadukCapture is not focused.
    raduk::gui::MountController mountCtrl;
    mountCtrl.SetMount(mount);
    // 2026-11-22: "TRK: OFF" while PLANET LOCK drove the axes.
    mountCtrl.SetAppDrivingQuery([&] { return core.tracker.IsAppDriving(); });



    // Suspend tracker corrections around manual jogs (resume after a 500ms
    // settle). The generation counter prevents a stale resume timer from
    // re-enabling corrections in the middle of a newer jog: every start OR
    // stop bumps the generation, and a timer only resumes if no newer jog
    // event happened while it slept.
    auto jogGeneration = std::make_shared<std::atomic<int>>(0);
    // Phase 47b. suspendTrackerForJog is defined here, before the
    // preview renderer exists, and is also copied into a detached
    // thread. A shared_ptr to the action solves both: the lambda below
    // captures it by value, so the detached copy keeps its own
    // reference, and the real work is installed once the renderer is
    // up. Until then it is a no-op, which is correct -- there can be
    // no solution to invalidate before there is anything to draw it.
    auto invalidateWcs = std::make_shared<std::function<void()>>([]{});

    auto suspendTrackerForJog = [&tracker, &workers, invalidateWcs, jogGeneration](bool start) {
        // Phase 47b. Every manual jog and every recentre pulse passes
        // through here, so it is where a solve-derived readout stops
        // being true. A GoTo is covered inside GoToPanel instead,
        // because its own buttons never reach this lambda.
        //
        // What this does NOT catch is somebody driving the mount from
        // the hand controller, which the app never sees. The age
        // ceiling in PixelWCS.h is the only guard against that, and it
        // is a weak one; detecting it properly needs the polled alt/az
        // turned back into RA/Dec, which this rig has no inverse for
        // yet. Recorded in PHASE-STATUS.md rather than left implied.
        if (start) (*invalidateWcs)();
        if (start) {
            jogGeneration->fetch_add(1);
            if (tracker.IsRunning()) tracker.SuspendCorrections();
        } else {
            int gen = jogGeneration->fetch_add(1) + 1;
            workers.Spawn([&tracker, &workers, jogGeneration, gen]() {
                if (!workers.SleepFor(500)) return;
                if (jogGeneration->load() == gen) tracker.ResumeCorrections();
            });
        }
    };

    // ── Keep the two jog-rate selectors in step ────────────────
    // The main panel and the floating Mount Controller each have their own
    // 9 / FAST / MED / FINE row, and until v1.2.0 each owned a separate
    // rate variable, both starting at 9. Picking FINE in the floating panel
    // left the main panel's value at 9 - and the ARROW KEYS read that one,
    // so they kept slewing at full speed while the button showed FINE.
    // Mirror each change into the other; the setters do not notify back, so
    // this cannot loop.
    mountCtrl.SetRateChangeCallback([&](int r) {
        controls.SetJogRate(r);
        slog.Mount("Jog rate %dx (from mount controller)", r);
    });
    controls.SetJogRateChangeCallback([&](int r) {
        mountCtrl.SetJogRate(r);
        slog.Mount("Jog rate %dx (from main panel)", r);
    });

    // Phase 218.0: 2026-12-20, the GoTos after a run of preset-9 jogs
    // missed Jupiter by 1.7 deg, and the ALIGN that followed moved the
    // mount's reading by 3.6 deg in azimuth: a fast jog can slip the
    // clutch, and the mount's count then no longer says where the tube
    // points. Said once per lock (the bar, then the log), never refused.
    // Assigned once the notification bar exists (below).
    std::function<void(int)> warnFastJog = [](int) {};
    mountCtrl.SetJogCallback([&](int axis, int dir, bool start, int rate) {
        if (!mount) return;
        if (start) {
            if (!mount->IsConnected()) return;
            homeAbort("a jog");   // phase 199.0: the person has taken over
            rigAbort("a jog from the mount panel");   // phase 200.0
            warnFastJog(rate);   // phase 218.0
            { std::lock_guard<std::mutex> lk(homeMx); homeMoves.SetCause("jog"); }   // 199.1
            mount->SlewFixed(axis, dir, rate);
            suspendTrackerForJog(true);
            slog.Mount("MountCtrl: jog axis=%d dir=%d rate=%d start", axis, dir, rate);
        } else {
            // Stop is sent even if IsConnected() flickered — never strand a
            // moving mount because a status flag dropped mid-jog.
            mount->StopSlew(axis);
            suspendTrackerForJog(false);
            slog.Mount("MountCtrl: jog stop axis=%d", axis);
        }
    });
    mountCtrl.SetEmergencyStopCallback([&]() {
        Log("[SAFETY] MountCtrl: STOP pressed\n");
        slog.Mount("Emergency stop (MountCtrl)");
    });

    mountCtrl.Create(window.Handle());
    mountCtrl.Show();  // visible by default - safety first

    Log("[INIT] Mount controller ready (always on top)\n");

    // Phase 49: Help Window
    raduk::gui::HelpWindow helpWindow;
    {
        wchar_t exePath[MAX_PATH] = {};
        GetModuleFileNameW(nullptr, exePath, MAX_PATH);
        std::wstring exeDir(exePath);
        auto slash = exeDir.find_last_of(L"\\/");
        if (slash != std::wstring::npos) exeDir = exeDir.substr(0, slash);
        helpWindow.Create(window.Handle(), exeDir);
    }
    Log("[INIT] Help window ready\n");
    // Phase 181: F1 over a tooltip opens the Help where it points.
    mountCtrl.SetHelpCallback([&](const std::string& section) { helpWindow.ShowSection(section); });
    controls.SetHelpCallback([&](const std::string& section) { helpWindow.ShowSection(section); });
    toolbar.SetTipHelpCallback([&](const std::string& section) { helpWindow.ShowSection(section); });
    raduk::gui::Tooltips::SetHelpHandler([&](const std::string& section) { helpWindow.ShowSection(section); });

    // Phase 50: AI Chat Panel
    raduk::gui::AIChatPanel aiChat;
    {
        wchar_t exePath2[MAX_PATH] = {};
        GetModuleFileNameW(nullptr, exePath2, MAX_PATH);
        std::wstring exeDir2(exePath2);
        auto slash2 = exeDir2.find_last_of(L"\\/");
        if (slash2 != std::wstring::npos) exeDir2 = exeDir2.substr(0, slash2);
        aiChat.Create(window.Handle(), exeDir2);
    }
    aiChat.SetLogCallback([](const std::string& s) { Log("%s\n", s.c_str()); });
    Log("[INIT] AI chat panel ready\n");

    // Phase 42b: the histogram as a window of its own, for one of the
    // spare screens. Hidden until Shift+H; the overlay on the preview
    // stays as it was for single-screen work.
    raduk::gui::HistogramWindow histWindow;
    histWindow.Create(window.Handle(), 200, 200, 900, 520);
    Log("[INIT] Histogram window ready\n");

    // Phase 42c: sharpness over a long window, for the other spare
    // screen. Its own history, far longer than the overlay's five
    // seconds -- the overlay answers "is it sharp now", this answers
    // "is it drifting".
    raduk::gui::SharpnessWindow sharpWindow;
    sharpWindow.Create(window.Handle(), 240, 240, 1100, 520);
    Log("[INIT] Sharpness window ready\n");

    // Phase 42d: temperature over an hour, not the overlay's minute --
    // long enough to see the tube cooling pull focus with it.
    raduk::gui::TemperatureWindow tempWindow;
    tempWindow.Create(window.Handle(), 240, 200, 1280, 640);   // 2026-12-13: room for the larger text
    Log("[INIT] Temperature window ready\n");

    // Phase 42f: status in a window of its own. It was the last section
    // the control panel painted onto its own DC instead of building
    // from child controls, which put it on a different plane from
    // everything around it -- see StatusWindow.h.
    raduk::gui::StatusWindow statusWindow;
    statusWindow.Create(window.Handle(), 320, 320, 900, 220);

    // Phase 212.0: the four windows above are one now. The owner,
    // 2026-12-20: "The external temp focus and other telemetry panels that
    // I display on the monitor need to be combined now into one telemetry
    // panel. It should be high quality with 3d graphics." The deck draws
    // all of it (gui/TelemetryDeck.h), its 3D on a background thread to a
    // budget, so it never takes from a recording. The four still keep their
    // data and stay hidden; their keys open the deck, and the Focus and
    // temperature window (the AF run curve and the focus-temperature fit,
    // drawn nowhere else) opens from the deck with A.
    histWindow.Hide();
    sharpWindow.Hide();
    tempWindow.Hide();
    statusWindow.Hide();
    raduk::gui::TelemetryDeck deck;
    deck.Create(window.Handle(), 200, 120, 1600, 900);
    deck.SetLogCallback([](const std::string& s) { Log("%s\n", s.c_str()); });
    deck.SetDetailHandler([&]() { tempWindow.Show(); });
    {
        raduk::core::deckbudget::Settings ds;
        ds.restFps = RigConfig::Get().telemetryDeckFps;
        ds.recFps = RigConfig::Get().telemetryDeckRecFps;
        ds.whileRecording = RigConfig::Get().telemetryDeckWhileRecording;
        deck.SetBudget(ds);
    }
    Log("[INIT] Telemetry deck ready\n");
    // Phase 156.2c: SKY RUN's own window (Shift+R). The app is the
    // instrument; Dash's card mirrors this one (the owner, 2026-11-21).
    raduk::gui::LinesWindow skyRunWindow;
    skyRunWindow.Create(window.Handle(), L"RadukSkyRun", L"Sky self-test", 360, 260, 640, 560);   // phase 195.0
    // Phase 166.1: the weather's whole reading, and its refresh (Shift+W).
    raduk::gui::LinesWindow weatherWindow;
    weatherWindow.Create(window.Handle(), L"RadukWeather", L"Weather", 400, 300, 420, 420);
    // One refresh for the window's button and Dash's: the app's own fetch,
    // when it makes one (Offline=1 still asks nothing; SatDesk::HttpGet keeps it).
    auto refreshWeather = [&](const char* from) {
        if (wx::ModeUsesInternal(wxMode)) {
            skyWx.RefreshNow();
            Log("[WX] refresh from %s\n", from);
        } else {
            Log("[WX] refresh from %s: WeatherSource is %s, nothing to fetch here\n", from, wx::WeatherModeText(wxMode));
        }
    };
    weatherWindow.SetButtonCallback([&](const std::string& id) { if (id == "REFRESH") refreshWeather("the app"); });

    // Phase 203.6: the SER delete screen (TOOLS > DELETE SERS...). The owner
    // (2026-12-13): delete SERs only when their data is kept. It lists what
    // core/SerDeleteGuard.h clears for this PC and deletes only on his
    // confirmation, to the Recycle Bin; each delete is re-checked first and
    // recorded. It reads telemetry.db on a read-only connection of its own
    // (the store's writer keeps its own); the emulator never deletes.
    raduk::gui::LinesWindow serDeleteWindow;
    serDeleteWindow.Create(window.Handle(), L"RadukSerDelete", L"Delete SERs", 380, 280, 640, 540);
    raduk::app::SerDeleteController::Io serDelIo;
    serDelIo.open = [useEmulator](tel::Query& q, std::string& why) {
        if (useEmulator) { why = "the emulator never deletes files: start RadukCapture on the rig"; return false; }
        auto reader = std::make_shared<tel::SqliteReader>(raduk::core::Paths::TelemetryDir() + "\\telemetry.db");
        if (!reader->Open(why)) return false;
        q = [reader](const std::string& sql, tel::Rows& out) { return reader->Rows(sql, out); };
        return true;
    };
    serDelIo.machine = tel::MachineName();
    serDelIo.probe   = tel::ProbeDisk;
    serDelIo.bin     = tel::RecycleBinFor;
    serDelIo.remove  = tel::RemoveSerFile;
    serDelIo.emit    = [](const tel::Record& r) {
        Log("[SERDEL] deleted %s\n", r.cols.empty() ? "?" : r.cols[0].second.s.c_str());
        tel::Emit(r);
    };
    serDelIo.now     = [] { return tel::UtcMsNow(); };
    raduk::app::SerDeleteController serDelete(serDelIo);
    serDeleteWindow.SetButtonCallback([&](const std::string& id) {
        if (serDelete.Press(id)) {
            Log("[SERDEL] %s\n", id.c_str());
            serDeleteWindow.Update(serDelete.View());
        }
    });

    // Phase 206.0: DB on the rail. The owner (2026-12-19): the databases and
    // their sizes, backups to a drive or Elminster, auto backup OFF by
    // default, a warning past a size. The checked backup is
    // core/DatabaseVault.h; telemetry.db is only read, and SQLite never
    // touches the destination (it may be a share). Settings and the last
    // backup live in rig.ini [Databases].
    raduk::gui::LinesWindow dbWindow;
    dbWindow.Create(window.Handle(), L"RadukDatabases", L"Databases", 400, 260, 820, 560);
    const std::wstring dbIni = raduk::core::ToWide(raduk::core::RigConfig::PublicIniPath());
    auto dbIniGet = [dbIni](const char* key) {
        wchar_t buf[2048] = {};
        GetPrivateProfileStringW(L"Databases", raduk::core::ToWide(key).c_str(), L"", buf, 2048, dbIni.c_str());
        return raduk::core::ToUtf8(buf);
    };
    raduk::app::DatabasesController::Io dbIo;
    const std::string dbTelemetry = raduk::core::Paths::TelemetryDir() + "\\telemetry.db";
    dbIo.inventory = [dbTelemetry] {
        namespace vlt = raduk::core::vault;
        auto file = [](const char* name, const std::string& path, const char* role, bool backedUp) {
            vlt::DbFile f;
            f.name = name; f.path = path; f.role = role; f.backedUp = backedUp;
            f.bytes = vlt::WinFileSize(path);
            f.exists = f.bytes >= 0;
            if (!f.exists) f.bytes = 0;
            f.walBytes = std::max(0LL, vlt::WinFileSize(path + "-wal"));
            return f;
        };
        return std::vector<vlt::DbFile>{
            file("telemetry.db", dbTelemetry, "your telemetry, written all night (runs, focus, tracking, alignment)", true),
            file("object_knowledge.db", raduk::core::Paths::Data() + "\\object_knowledge.db",
                 "the object reference behind the map and the assistant; in the repository, so no backup needed", false),
            file("telemetry_backup_1.db", raduk::core::Paths::TelemetryBackup() + "\\telemetry_backup_1.db",
                 "the automatic second copy, made at most once a day after launch", false),
        };
    };
    dbIo.backup = raduk::core::vault::WindowsIo();
    dbIo.save = [dbIni](const raduk::core::vault::Settings& st) {
        raduk::core::vault::SaveSettings(st, [&](const char* k, const std::string& v) {
            WritePrivateProfileStringW(L"Databases", raduk::core::ToWide(k).c_str(), raduk::core::ToWide(v).c_str(), dbIni.c_str());
        });
    };
    dbIo.now = [] { return tel::UtcMsNow(); };
    dbIo.log = [](const std::string& t) { Log("[DATABASES] %s\n", t.c_str()); };
    dbIo.database = dbTelemetry;
    dbIo.stagingDir = raduk::core::Paths::TelemetryBackup() + "\\staging";
    dbIo.format.when = [](long long ms) {
        ULARGE_INTEGER u;
        u.QuadPart = (unsigned long long)(ms + 11644473600000LL) * 10000ULL;
        FILETIME ft{u.LowPart, u.HighPart};
        SYSTEMTIME utc{}, loc{};
        if (!FileTimeToSystemTime(&ft, &utc) || !SystemTimeToTzSpecificLocalTime(nullptr, &utc, &loc)) return std::string("?");
        char b[32];
        snprintf(b, sizeof(b), "%04u-%02u-%02u %02u:%02u", loc.wYear, loc.wMonth, loc.wDay, loc.wHour, loc.wMinute);
        return std::string(b);
    };
    raduk::app::DatabasesController dbVault(dbIo, raduk::core::vault::LoadSettings(dbIniGet));
    dbWindow.SetButtonCallback([&](const std::string& id) {
        if (id == "DEST") {
            if (dbVault.Busy() || dbVault.State().running) return;
            const HRESULT co = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
            BROWSEINFOW bi{};
            bi.hwndOwner = window.Handle();
            bi.lpszTitle = L"Where should database backups go? A folder on a drive, or a share on another PC:";
            bi.ulFlags   = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE | BIF_USENEWUI;
            PIDLIST_ABSOLUTE pidl = SHBrowseForFolderW(&bi);
            if (pidl) {
                wchar_t chosen[MAX_PATH] = {};
                if (SHGetPathFromIDListW(pidl, chosen) && chosen[0]) dbVault.SetDestination(raduk::core::ToUtf8(chosen));
                CoTaskMemFree(pidl);
            }
            if (SUCCEEDED(co)) CoUninitialize();
            dbWindow.Update(dbVault.View());
            return;
        }
        if (dbVault.Press(id)) {
            Log("[DATABASES] %s\n", id.c_str());
            dbWindow.Update(dbVault.View());
        }
    });
    dbVault.Press("REFRESH");   // the sizes, and the size warning, at launch

    // Phase 35: the ADC alignment tool. Starts hidden -- it is a job you
    // do once at the start of a session, not something you watch all
    // night, and on this desk a screen is worth more to anything you do
    // watch. Shift+A.
    raduk::gui::ADCAlignWindow adcAlignWindow;
    adcAlignWindow.Create(window.Handle(), 360, 360, 980, 560);
    raduk::core::ADCAlignment adcAlign;
    bool adcHaveFrame = false;   // set by the measuring pass each loop
    raduk::core::SkyTracker skyTracker;

    // ── Phase 89: the share view ──────────────────────────────
    // A second, deliberately empty window for a screen pointed at other
    // people. Hidden until Shift+V, and the sink below is the only
    // thing the preview does for it -- an empty std::function on every
    // night that is not a star party.
    raduk::gui::ShareView shareView;
    shareView.Create(window.Handle(), 200, 200, 1280, 720);

    // ── Phase 92: the object panel ────────────────────────────
    // The educational twin of the share view -- that window is the
    // photograph, this one is the caption. Hidden until Shift+I.
    raduk::gui::ObjectPanel objectPanel;
    objectPanel.Create(window.Handle(), 240, 240, 1100, 700);
    // The sink is wired further down, where `preview` exists.

    // ── Phase 214.0: the object panel's facts, one at a time ───
    // The owner, 2026-12-20: the knowledge on the object panel changes with
    // the screen rotation, for every target, with his own record of it among
    // the facts, chosen and worded by the local AI -- and "I don't want
    // anything making anything up". The deck and the check are in
    // core/ObjectFacts.h; the worker thread in core/FactWorker.h asks the
    // same Ollama the assistant uses, never while a recording runs.
    // rig.ini [Rig]: FactWording (1; 0 = the knowledge base's words only),
    // FactModel (llama3.2:3b), FactThreads (2: the CPU threads the model
    // may use), FactRotateMinutes (0 = with the screen rotation).
    namespace ofx = raduk::core::objectfacts;
    ofx::FactRotation objectFacts;
    const std::string factIni = raduk::core::RigConfig::PublicIniPath();
    const bool factWording = GetPrivateProfileIntA("Rig", "FactWording", 1, factIni.c_str()) != 0;
    std::string factModel;
    {
        char b[96] = {};
        GetPrivateProfileStringA("Rig", "FactModel", "llama3.2:3b", b, sizeof(b), factIni.c_str());
        factModel = b[0] ? b : "llama3.2:3b";
    }
    const int factThreads = (std::max)(1, (std::min)(16, (int)GetPrivateProfileIntA(
                                "Rig", "FactThreads", 2, factIni.c_str())));
    const int factRotateMin = (std::max)(0, (int)GetPrivateProfileIntA(
                                "Rig", "FactRotateMinutes", 0, factIni.c_str()));
    // The local UTC offset in minutes, for the history's dates and nights.
    const int factUtcOffsetMin = []() {
        TIME_ZONE_INFORMATION tz{};
        const DWORD r = GetTimeZoneInformation(&tz);
        const long bias = tz.Bias + (r == TIME_ZONE_ID_DAYLIGHT ? tz.DaylightBias : tz.StandardBias);
        return (int)-bias;
    }();
    // The transport before the worker: the worker is destroyed first and
    // stops its thread while the transport it calls still exists.
    ofx::OllamaTransport factTransport;
    ofx::FactWorker factWorker;
    factWorker.Start(
        [&factTransport](const std::string& body, std::string& reply, std::string& why,
                         const std::atomic<bool>& cancel) {
            return factTransport.Post(body, reply, why, cancel);
        },
        [&factTransport]() { factTransport.Cancel(); },
        [factUtcOffsetMin](const std::vector<std::string>& names, const std::string& target) {
            // A read-only connection of its own, opened and closed here, as
            // the SER delete screen does (TelemetrySqlite.h SqliteReader).
            raduk::core::telemetry::SqliteReader reader(
                raduk::core::Paths::TelemetryDir() + "\\telemetry.db");
            std::string why;
            if (!reader.Open(why)) {
                Log("[FACTS] no history for %s: telemetry.db not readable (%s)\n", target.c_str(), why.c_str());
                return std::vector<ofx::Fact>{};
            }
            const auto h = ofx::ReadCaptureHistory(
                [&reader](const std::string& sql, ofx::Rows& out) { return reader.Rows(sql, out); },
                names, factUtcOffsetMin);
            Log("[FACTS] %s in telemetry.db: %d recording(s) on %d night(s), %d stacked, %d golden\n",
                target.c_str(), h.recordings, h.nights, h.stacked, h.golden);
            return ofx::HistoryFacts(h, target, factUtcOffsetMin);
        },
        [](const std::string& m) { Log("%s\n", m.c_str()); },
        // Below the SER writer for CPU, disk and memory, as the deck's
        // renderer is: this thread only ever waits on the model or the db.
        []() { SetThreadPriority(GetCurrentThread(), THREAD_MODE_BACKGROUND_BEGIN); });
    raduk::core::rotation::RotationTimer factTimer;
    factTimer.Configure(factRotateMin > 0 ? factRotateMin : 15);
    Log("[FACTS] object panel facts: %s, new fact %s\n",
        factWording ? ("chosen and worded by " + factModel + " (checked against the source; "
                       + std::to_string(factThreads) + " CPU threads; never while recording)").c_str()
                    : "the knowledge base's words only (FactWording=0)",
        factRotateMin > 0 ? ("every " + std::to_string(factRotateMin) + " min").c_str()
                          : "with the screen rotation (every 15 min if that is off)");

    // ── Phase 162: the Moon map ───────────────────────────────
    // Hidden until Y. Its model and its commands are wired with the
    // controller's hooks, further down.
    raduk::gui::MoonMapWindow moonMapWindow;
    moonMapWindow.Create(window.Handle(), 260, 120, 880, 980);

    Log("[INIT] Status window ready\n");

    // ── Phase 42: place the windows ───────────────────────────
    // This has to be the point where the LAST window has been created,
    // and it has moved twice for that reason: Place() on a window that
    // does not exist yet finds a null HWND and silently does nothing,
    // so a placement simply goes missing with no error anywhere. The
    // mount panel and then these two were each lost that way. Anything
    // added later belongs after this line, not before it.
    //
    // Still ahead of the message loop, so the app comes up already
    // arranged instead of visibly rearranging itself.
    // ── D3: every window we own, found rather than listed ────
    //
    // kPlacedWindows is the roster the workspace places and saves by
    // NAME, and it has to be hand-maintained because a saved layout
    // needs a role for each entry. Three other things had quietly come
    // to depend on it being COMPLETE, which is a different and much
    // weaker claim -- a window added without a line here simply fell
    // out of each of them, silently, and the only symptom was a panel
    // left in day colours on a dark night or one that Ctrl+Shift+Home
    // did not rescue.
    //
    // Anything that just wants "all our windows" asks the OS instead.
    // EnumThreadWindows returns every top-level window on the UI
    // thread, which includes a few the system creates there (IME,
    // tooltips), so the filter is our own class prefix. Every window
    // class this app registers begins with "Raduk", and a new one that
    // did not would not be ours.
    //
    // The preview is a CHILD of the main window and so is not returned
    // here. It does not need to be: RDW_ALLCHILDREN reaches it.
    auto ourWindows = []() {
        std::vector<HWND> v;
        EnumThreadWindows(GetCurrentThreadId(),
            [](HWND h, LPARAM lp) -> BOOL {
                wchar_t cls[64] = {};
                if (GetClassNameW(h, cls, 64) > 0 &&
                    wcsncmp(cls, L"Raduk", 5) == 0)
                    reinterpret_cast<std::vector<HWND>*>(lp)->push_back(h);
                return TRUE;
            }, reinterpret_cast<LPARAM>(&v));
        return v;
    };

    const std::vector<std::pair<const char*, HWND>> kPlacedWindows = {
        { "main",   window.Handle()    },
        { "skymap",  skyMap.Handle()  },
        { "skymap2", skyMap2.Handle() },
        { "goto",   gotoPanel.Handle() },
        { "mount",  mountCtrl.Handle() },
        { "help",   helpWindow.Handle()},
        { "aichat", aiChat.Handle()    },
        { "temperature", tempWindow.Handle() },   // 212.0: the detail window, opened from the deck
        { "telemetry", deck.Handle() },           // 212.0: Histogram, Sharpness and Status are in it
        { "adcalign", adcAlignWindow.Handle() },
        { "share",  shareView.Handle()  },
        { "objectpanel", objectPanel.Handle() },
        { "moonmap", moonMapWindow.Handle() },
        { "skyrun", skyRunWindow.Handle() },
        { "weather", weatherWindow.Handle() },
    };
    bool s_restoredAnyPanel = false;
    // ── Phase 101: apply the saved open/closed state ──────────
    //
    // Startup only. Place() also runs on every display change, which
    // is why it never shows a window itself and why this does not go
    // inside it: a monitor coming or going is not a reason to reopen a
    // panel somebody closed.
    //
    // Before the Place loop, not after. Place maximises a role only
    // when the window is already visible, so a panel saved open AND
    // maximised has to be open by the time Place reaches it or it
    // comes back open but restored down.
    //
    // Each panel gets its own Show()/Hide() rather than a ShowWindow
    // on its handle, because several of them do real work there. Not
    // listed here: "main", which is the control window and is never a
    // panel to be closed.
    const std::vector<std::pair<const char*, std::function<void(bool)>>>
    kPanelVisibility = {
        { "skymap",      [&](bool v){ v ? skyMap.Show()         : skyMap.Hide(); } },
        { "skymap2",     [&](bool v){ v ? skyMap2.Show()        : skyMap2.Hide(); } },
        { "goto",        [&](bool v){ v ? gotoPanel.Show()      : gotoPanel.Hide(); } },
        { "mount",       [&](bool v){ v ? mountCtrl.Show()      : mountCtrl.Hide(); } },
        { "help",        [&](bool v){ v ? helpWindow.Show()     : helpWindow.Hide(); } },
        { "aichat",      [&](bool v){ v ? aiChat.Show()         : aiChat.Hide(); } },
        { "telemetry",   [&](bool v){ v ? deck.ShowNoActivate()  : deck.Hide(); } },   // 212.0
        { "adcalign",    [&](bool v){ v ? adcAlignWindow.Show() : adcAlignWindow.Hide(); } },
        { "share",       [&](bool v){ v ? shareView.Show()      : shareView.Hide(); } },
        { "objectpanel", [&](bool v){ v ? objectPanel.Show()    : objectPanel.Hide(); } },
        { "moonmap",     [&](bool v){ v ? moonMapWindow.Show()  : moonMapWindow.Hide(); } },
        { "skyrun",      [&](bool v){ v ? skyRunWindow.Show()   : skyRunWindow.Hide(); } },
        { "weather",     [&](bool v){ v ? weatherWindow.Show()  : weatherWindow.Hide(); } },
    };

    // ── The saved full-screen state ───────────────────────────
    //
    // The owner, 2026-12-12: "Saving windows has been bugged for a
    // while. They are not retaining their full screen assignments
    // after saving."
    //
    // Every window here goes full screen with its own F11, a borderless
    // SetWindowPos over its monitor rather than a maximise, and the
    // layout capture only ever asked IsZoomed. So a full-screen window
    // was saved as a plain window the size of its screen, and came back
    // with a caption and a frame -- and with no smaller size for F11 to
    // return to, because the saved rect was the screen.
    //
    // Each entry says whether the window is filling its screen now,
    // whether a save should record it as full screen, the rectangle it
    // has when it is not, and how to set it. The audience screens
    // (share, objectpanel) fill on Show() by themselves, so for a closed
    // one "full screen" is what it will do when opened, and setting it
    // takes no focus and shows no hint.
    struct FullscreenOps {
        HWND                      hwnd = nullptr;
        std::function<bool()>     isFull;
        std::function<bool()>     saveAsFull;
        std::function<RECT()>     windowed;
        std::function<void(bool)> set;
    };
    auto plainFull = [](auto& w) {
        return FullscreenOps{
            w.Handle(),
            [&w]() { return w.IsFullscreen(); },
            [&w]() { return w.IsFullscreen(); },
            [&w]() { return w.WindowedRect(); },
            // A hidden window cannot go full screen without being shown:
            // ToggleFullscreen sets WS_VISIBLE in the style. It opens
            // windowed, at the saved size, and F11 fills it from there.
            [&w](bool on) {
                if (IsWindowVisible(w.Handle()) && w.IsFullscreen() != on)
                    w.ToggleFullscreen();
            } };
    };
    auto audienceFull = [](auto& w) {
        return FullscreenOps{
            w.Handle(),
            [&w]() { return w.IsFullscreen(); },
            [&w]() { return w.IsVisible() ? w.IsFullscreen() : w.WantsFullscreen(); },
            [&w]() { return w.WindowedRect(); },
            [&w](bool on) { w.SetFullscreen(on); } };
    };
    const std::vector<std::pair<const char*, FullscreenOps>> kFullscreen = {
        { "main",        plainFull(window)         },
        { "skymap",      plainFull(skyMap)         },
        { "skymap2",     plainFull(skyMap2)        },
        { "temperature", plainFull(tempWindow)     },
        { "telemetry",   plainFull(deck)           },   // 212.0
        { "adcalign",    plainFull(adcAlignWindow) },
        { "share",       audienceFull(shareView)   },
        { "objectpanel", audienceFull(objectPanel) },
    };
    const raduk::gui::WorkspaceLayout::FullscreenQuery fullscreenOf =
        [&](const char* role, RECT* windowed) -> bool {
            for (const auto& [r, ops] : kFullscreen) {
                if (strcmp(r, role) != 0) continue;
                if (!ops.saveAsFull()) return false;
                if (windowed) *windowed = ops.windowed();
                return true;
            }
            return false;
        };
    //
    // A named lambda because it has to run twice. The first pass has to
    // precede Place for the maximise ordering; but startup carries on
    // for another two and a half thousand lines after that, and
    // anything in them that shows a window silently wins. One did: a
    // loop near the toolbar wiring force-showed the GoTo, help and AI
    // chat windows unconditionally, so those three never kept a closed
    // state no matter what the file said. That loop is fixed to respect
    // the saved state, and this runs again at the end of startup so the
    // next one cannot quietly undo the restore the same way.
    auto applySavedPanelState = [&](const char* when) {
        int opened = 0, closed = 0, unknown = 0;
        for (const auto& [role, apply] : kPanelVisibility) {
            const auto st = workspace.StateFor(role);
            if (st == raduk::gui::WorkspaceLayout::SavedState::Unknown) {
                ++unknown;
                continue;      // no line on disk: leave the app's default
            }
            const bool open =
                (st == raduk::gui::WorkspaceLayout::SavedState::Open);
            apply(open);
            if (open) ++opened; else ++closed;
            Log("[LAYOUT] %s: restored %s (%s)\n",
                role, open ? "open" : "closed", when);
        }
        Log("[LAYOUT] panel state (%s): %d open, %d closed, "
            "%d with no saved state\n", when, opened, closed, unknown);
        return opened > 0;
    };
    s_restoredAnyPanel = applySavedPanelState("startup");

    // Full screen is applied AROUND Place, not by it. A window the file
    // has a full-screen opinion about is first put back in a frame --
    // the share view, for one, has just filled whichever screen it was
    // created on -- so Place moves an ordinary window to its saved
    // windowed rectangle on its saved screen. Then each window asked
    // for full screen fills the screen it is now on, which is that one,
    // and keeps the windowed rectangle for F11 to come back to.
    //
    // Only where the file has an opinion: an older layout, or a role it
    // does not mention, leaves every window's own default exactly as it
    // was before this existed.
    using FullState = raduk::gui::WorkspaceLayout::FullState;
    for (const auto& [role, ops] : kFullscreen)
        if (workspace.FullFor(role) != FullState::Unknown && ops.isFull())
            ops.set(false);

    for (const auto& [role, hwnd] : kPlacedWindows)
        workspace.Place(role, hwnd);

    bool s_restoredAnyFull = false;
    for (const auto& [role, ops] : kFullscreen) {
        const FullState fs = workspace.FullFor(role);
        if (fs == FullState::Unknown) continue;
        const bool full = (fs == FullState::Fullscreen);
        ops.set(full);
        if (!full) continue;
        if (ops.isFull()) {
            s_restoredAnyFull = true;
            Log("[LAYOUT] %s: restored full screen\n", role);
        } else if (ops.saveAsFull()) {
            Log("[LAYOUT] %s: saved full screen, closed - fills its screen when opened\n", role);
        } else {
            Log("[LAYOUT] %s: saved full screen, closed - opens windowed at its saved place\n", role);
        }
    }

    // Phase 212.0: a layout saved before the deck existed has the four
    // windows it replaced, not it. Open the deck the first time where the
    // Focus and temperature window was (or the histogram, the sharpness, the
    // status, in that order), full screen if that one was, and open it at
    // all only if one of them was open; a fresh start opens it, as the
    // histogram and the temperature windows used to open by themselves.
    if (workspace.StateFor("telemetry") == raduk::gui::WorkspaceLayout::SavedState::Unknown) {
        using SS = raduk::gui::WorkspaceLayout::SavedState;
        const char* olds[] = { "temperature", "histogram", "sharpness", "status" };
        const char* from = nullptr;
        bool anyKnown = false, anyOpen = false;
        for (const char* r : olds) {
            const SS st = workspace.StateFor(r);
            anyKnown |= st != SS::Unknown;
            if (st == SS::Open) { anyOpen = true; if (!from) from = r; }
        }
        if (!from) for (const char* r : olds) if (workspace.StateFor(r) != SS::Unknown) { from = r; break; }
        if (from) workspace.Place(from, deck.Handle());
        if (!anyKnown || anyOpen) {
            deck.ShowNoActivate();
            if (from && workspace.FullFor(from) == FullState::Fullscreen) deck.ToggleFullscreen();
        }
        Log("[LAYOUT] telemetry: no saved state; %s%s\n", anyKnown ? (anyOpen ? "opened where " : "closed, placed where ") : "opened (fresh start)",
            from ? (std::string(from) + " was").c_str() : "");
    }

    // Phase 134.1: the operator panels that dock. The audience screens
    // (share, objectpanel) and the topmost tools stay out, by the owner's
    // call on 2026-11-11. The player registers where it is created.
    for (const auto& [role, h] : std::initializer_list<std::pair<const char*, HWND>>{
             { "skymap", skyMap.Handle() }, { "skymap2", skyMap2.Handle() }, { "goto", gotoPanel.Handle() },
             { "temperature", tempWindow.Handle() }, { "telemetry", deck.Handle() },
             { "adcalign", adcAlignWindow.Handle() }, { "moonmap", moonMapWindow.Handle() },
             { "skyrun", skyRunWindow.Handle() }, { "weather", weatherWindow.Handle() } })
        raduk::gui::panel_dock::Register(h, role);
    raduk::gui::panel_dock::SetEnabled(RigConfig::Get().panelSnap);

    // Phase 134.4a: the dock window. Hidden until a panel is docked into
    // it from the panel's window menu; it snaps and groups like a panel.
    static raduk::gui::DockWindow dockWindow;
    if (dockWindow.Create(window.Handle()))
        raduk::gui::panel_dock::Register(dockWindow.Handle(), "dock");
    else
        Log("[DOCK] The dock window could not be created\n");

    // Some panels take the foreground when shown, and restoring
    // several in a row leaves whichever came last holding focus. After
    // Place, not before: placing a window can raise it too. The
    // control window is where the keyboard belongs.
    if (s_restoredAnyPanel || s_restoredAnyFull) SetForegroundWindow(window.Handle());

    if (!workspaceHadConfig && workspace.Save(kWorkspacePath))
        Log("[LAYOUT] wrote a starting %s\n", kWorkspacePath.c_str());

    // ── D2: the chrome Windows draws for us ───────────────────
    //
    // Found by the same enumeration D3 uses, so a window added later
    // is covered without being registered anywhere. Re-applied on
    // every night-vision toggle, because the title bars, lists and
    // tabs all follow the mode.
    // 132.6b: Windows' dark scrollbars, where this build of Windows has
    // them and rig.ini has not turned them off (DarkScrollbars=0).
    {
        const bool dark = raduk::gui::darkbars::Enable(raduk::core::RigConfig::Get().darkScrollbars);
        Log("[THEME] Dark scrollbars: %s\n",
            dark ? "on" : (raduk::core::RigConfig::Get().darkScrollbars ? "not available on this Windows"
                                                                         : "off in rig.ini"));
    }
    auto styleChrome = [&]() {
        for (HWND h : ourWindows()) {
            raduk::gui::Theme::DarkTitleBar(h);
            raduk::gui::Theme::StyleStockControls(h);
            raduk::gui::StyleStrips(h);   // 132.3f: list headers and tab strips
            raduk::gui::darkbars::Style(h);   // 132.6b: after the de-theme above
        }
    };
    styleChrome();

    // 132.6: start with keyboard focus cues hidden. These windows have
    // no Tab navigation (no IsDialogMessage in the main loop), so a
    // button only takes focus by being clicked, and the old dotted ring
    // was left behind by every click. Pressing Alt brings the cues back
    // (DefWindowProc clears the flag), as anywhere else in Windows.
    // Once, not in styleChrome: a night-vision toggle is not a reason
    // to hide cues someone has turned on.
    for (HWND h : ourWindows())
        SendMessageW(h, WM_CHANGEUISTATE, MAKEWPARAM(UIS_SET, UISF_HIDEFOCUS), 0);

    // Turns since the windows were last put where the layout says (at
    // startup and on a display change). The layout save winds this many
    // turns back, so it records where each window LIVES -- the screen
    // it was given -- rather than wherever the rotation has it this
    // quarter hour. Without that, saving at the wrong moment shuffled
    // the owner's screen assignments one or more places along.
    int rotationTurns = 0;
    auto rotationScreens = [&]() {
        namespace rt = raduk::core::rotation;
        std::vector<rt::Screen> screens;
        for (const auto& m : workspace.Monitors()) {
            rt::Screen sc;
            sc.full = {m.full.left, m.full.top, m.full.right, m.full.bottom};
            sc.work = {m.work.left, m.work.top, m.work.right, m.work.bottom};
            sc.primary = m.primary;
            screens.push_back(sc);
        }
        return screens;
    };
    auto mainWindowAsWin = [&]() {
        raduk::core::rotation::Win w;
        RECT r{};
        GetWindowRect(window.Handle(), &r);
        w.id = (intptr_t)window.Handle();
        w.rect = {r.left, r.top, r.right, r.bottom};
        w.zoomed = IsZoomed(window.Handle()) != 0;
        w.excluded = true;
        return w;
    };
    // Ctrl+Shift+End records the arrangement as it stands. Drag the
    // windows where you want them, press it once, and that is what the
    // app opens with from then on. A generated default will never guess
    // an arrangement somebody built by hand.
    window.SetSaveLayoutHandler([&]() {
        // 134.3: a group in fullscreen would save its stretched rectangles
        // as the panels' normal places. Put it back first -- and 134.5,
        // remember it, so it is restored at the next start and put straight
        // back now.
        const std::string groupFullRole = raduk::gui::panel_dock::GroupFullRole();
        raduk::gui::panel_dock::ExitGroupFull();
        workspace.CaptureCurrent(kPlacedWindows, fullscreenOf);

        // Wind the burn-in rotation back before writing. The windows are
        // rotationTurns screens along from where they live; what goes in
        // the file is where they live, so the next start puts each one on
        // the screen it was given, and the rotation carries on from there.
        // Only the panel screens: the main screen never rotates.
        if (rotationTurns != 0) {
            namespace rt = raduk::core::rotation;
            const auto screens = rotationScreens();
            const auto ring = rt::PanelRing(screens, { mainWindowAsWin() });
            const auto& mons = workspace.Monitors();
            int wound = 0;
            workspace.ForEachActive([&](const std::string& role,
                                        raduk::gui::Placement& p) {
                if (role == "main") return;
                int cur = -1;
                for (int i = 0; i < (int)mons.size(); ++i)
                    if (mons[i].device == p.device && mons[i].id == p.id) { cur = i; break; }
                if (cur < 0 || cur >= (int)screens.size()) return;
                const int home = rt::ScreenAfter(ring, cur, -rotationTurns);
                if (home == cur) return;
                if (p.hasAbs) {
                    const rt::Rect r = rt::TranslateRect(
                        { p.abs.left, p.abs.top, p.abs.right, p.abs.bottom },
                        screens[cur].work, screens[home].work);
                    p.abs = { r.l, r.t, r.r, r.b };
                }
                p.device = mons[home].device;
                p.id     = mons[home].id;
                ++wound;
            });
            Log("[LAYOUT] the rotation is %d turn(s) along: %d window(s) saved on "
                "their own screens, not where the rotation has them now\n",
                rotationTurns, wound);
        }
        const bool wrote = workspace.Save(kWorkspacePath);

        // 134.5: the dock and the group that was fullscreen, then that group
        // straight back to fullscreen, so saving never disturbs the view.
        raduk::gui::dock::DockState dockState = dockWindow.State();
        dockState.groupFull = groupFullRole;
        bool dockWrote = false;
        if (FILE* df = nullptr; fopen_s(&df, kDockPath.c_str(), "wb") == 0 && df) {
            const std::string t = raduk::gui::dock::DockStateText(dockState);
            dockWrote = fwrite(t.data(), 1, t.size(), df) == t.size();
            dockWrote = (fclose(df) == 0) && dockWrote;
        }
        if (!dockWrote) Log("[DOCK] Could not write %s\n", kDockPath.c_str());
        if (HWND g = raduk::gui::panel_dock::HwndOf(groupFullRole); g)
            raduk::gui::panel_dock::EnterGroupFull(g);

        // Confirm against the FILE, not against Save() returning true.
        // fprintf not complaining is not the same as the arrangement
        // being on disk: buffering, a full disk, or a handle held by
        // something else can all leave a truthful-looking true beside a
        // file that is empty or stale. Re-reading costs a few
        // milliseconds and is the difference between telling the owner
        // it saved and knowing that it did.
        const auto proof = workspace.VerifyOnDisk(kWorkspacePath,
                                                  workspace.MonitorCount());
        const int expected = (int)kPlacedWindows.size();
        const bool ok = wrote && proof.Good(expected);

        if (ok)
            Log("[LAYOUT] saved %d window(s) to %s (%ld bytes, verified)\n",
                proof.rolesOnDisk, kWorkspacePath.c_str(), proof.bytes);
        else
            Log("[LAYOUT] SAVE FAILED for %s - wrote=%d exists=%d section=%d "
                "roles=%d/%d bytes=%ld\n",
                kWorkspacePath.c_str(), wrote ? 1 : 0, proof.fileExists ? 1 : 0,
                proof.sectionFound ? 1 : 0, proof.rolesOnDisk, expected,
                proof.bytes);

        // Name the windows that were written. The owner asked whether
        // the mount panel was included; a count alone cannot answer
        // that, and a list answers it for every role at once.
        // Wrapped at six per line. Eleven roles on one line overflowed
        // the toast and ellipsed the tail -- which hid exactly the kind
        // of question the list is there to answer.
        std::vector<std::wstring> roleLines;
        {
            std::wstring cur;
            int onLine = 0;
            for (const auto& [role, hwnd] : kPlacedWindows) {
                if (!hwnd || !IsWindow(hwnd)) continue;
                const std::string r(role);
                if (onLine == 6) { roleLines.push_back(cur); cur.clear(); onLine = 0; }
                if (!cur.empty()) cur += L"  ";
                cur += std::wstring(r.begin(), r.end());
                onLine++;
            }
            if (!cur.empty()) roleLines.push_back(cur);
        }

        std::vector<std::wstring> lines;
        if (ok) {
            wchar_t b[200];
            swprintf(b, 200, L"%d windows on %d screens, %ld bytes on disk",
                     proof.rolesOnDisk, proof.monitorCount, proof.bytes);
            lines.push_back(b);
            for (const std::wstring& rl : roleLines) lines.push_back(rl);
            lines.push_back(L"This is what the app will open with.");
            if (!dockWrote)
                lines.push_back(L"The dock could NOT be saved (dock.ini) - see raduk_log.txt.");
            else if (!dockState.tree.empty())
                lines.push_back(L"The dock and its panels are saved too.");
            if (!groupFullRole.empty())
                lines.push_back(L"A group in fullscreen is saved and is back on screen.");
        } else {
            lines.push_back(L"The file could not be verified after writing.");
            lines.push_back(L"The arrangement has NOT been saved.");
            lines.push_back(L"See raduk_log.txt for what failed.");
        }

        raduk::gui::ConfirmToast::Show(
            window.Handle(),
            ok ? L"LAYOUT SAVED" : L"LAYOUT NOT SAVED",
            lines, ok, 5000);
    });

    // Ctrl+Shift+Home brings everything home. Registered globally, so it
    // still works when the window you would otherwise click is sitting
    // on a monitor that has gone away.
    window.SetGatherWindowsHandler([&]() {
        // D3: everything we own. The help calls this "bring EVERY
        // window back", and a window stranded on a monitor that has
        // gone away is exactly as unreachable whether or not the
        // layout file happens to know its name.
        // 134.4a: a docked panel belongs to the dock's layout; cascading
        // it would tear it out of its slot. The dock itself is gathered,
        // and its panels follow it.
        std::vector<HWND> loose;
        for (HWND h : ourWindows())
            if (!raduk::gui::panel_dock::IsDocked(h)) loose.push_back(h);
        workspace.GatherToPrimary(loose);
    });
    // Phase 50a DB wire — both AI panel and object info panel share the same DB
    objectInfo.SetKnowledgeDB(&aiChat.GetKnowledgeDB());

    // ── Phase 92a: say whether the knowledge base is there ────
    //
    // It reports itself with printf, which a GUI-subsystem build
    // discards -- the same thing that hid the AI panel's failure in
    // P0.1, and the reason this went unnoticed for months. The
    // database opens or it does not, and raduk_log.txt should say
    // which, because a graceful failure that nothing ever notices is
    // indistinguishable from a feature that does not exist.
    {
        const auto& kdb = aiChat.GetKnowledgeDB();
        if (kdb.IsAvailable()) {
            Log("[KNOWLEDGE] object_knowledge.db open - %zu objects reachable\n",
                (size_t)kdb.ObjectCount());
        } else {
            Log("[KNOWLEDGE] NOT available - the object panel and the "
                "assistant will both fall back to ephemeris only. Check "
                "sqlite3.dll beside the exe and data\\object_knowledge.db\n");
            slog.System("Object knowledge base unavailable");
        }
    }

    // Phase 40: Notification Bar
    raduk::gui::NotificationBar notifBar;
    warnFastJog = [&](int preset) {
        static unsigned s_saidFor = ~0u;
        if (preset < 9) return;
        const auto st = tracker.Stage();
        const bool tracking = tracker.IsAppDriving() || st == raduk::core::AcquisitionStage::Locked ||
                              st == raduk::core::AcquisitionStage::Centering ||
                              st == raduk::core::AcquisitionStage::Calibrating;
        if (!tracking) return;
        const unsigned lockId = tracker.HandBackCount();
        Log("[MOUNT] jog at preset 9 while PLANET LOCK holds the planet: a fast jog can slip the clutch "
            "and leave the pointing wrong\n");
        if (s_saidFor == lockId) return;
        s_saidFor = lockId;
        notifBar.NotifyWarn(L"Jog at speed 9 while locked: it can slip the clutch and throw off GoTos. "
                            L"Speed 5 to 7 is safer for nudging.");
    };

    // Phase P5.3: a simulated mount must never be a quiet fact.
    //
    // connectMountBackend decides this before the notification bar
    // exists, and again on every reconnect long after it does, so the
    // announcement is a lambda called from both rather than two copies
    // of the wording. It fires on the TRANSITION, so a reconnect from
    // simulator to real mount clears the claim instead of leaving the
    // last warning standing.
    bool mountSimAnnounced = false;
    auto announceMountSim = [&]() {
        if (mountIsSimulated == mountSimAnnounced) return;
        mountSimAnnounced = mountIsSimulated;
        if (mountIsSimulated)
            notifBar.NotifyWarn(L"Mount is SIMULATED (AscomProgId in rig.ini) "
                                L"- slews and jogs move nothing");
        else
            notifBar.NotifyInfo(L"Mount is a real telescope again");
    };
    // The startup mount choice was made before the bar existed, so it
    // is announced here, the first moment there is anywhere to say it.
    announceMountSim();
    notifBar.Create(window.Handle(), PANEL_WIDTH);
    notifBar.SetDismissCallback([&]() {
        window.SetNotifBarHeight(notifBar.Height());
        notifBar.SnapToMainWindow();
    });
    Log("[INIT] Notification bar ready\n");
    // After Create: a notice before the bar has a window is never shown.
    // The title bar keeps saying it after this one times out.
    if (buildFresh.state == raduk::core::freshness::State::Stale)
        notifBar.NotifyWarn(raduk::core::freshness::Notice(buildFresh, buildFreshEmuDir));
    if (!recoveredNotice.empty()) notifBar.NotifyWarn(recoveredNotice);   // roadmap item 1
    // Phase 176.3: the hand control's clock or site disagrees with the PC's
    // (read at connect, aligned mounts only). Said once; never corrected
    // silently, since writing either can upset the alignment (phase 64).
    if (mount && mount->IsConnected()) {
        const std::string hcw = mount->HandControlWarning();
        if (!hcw.empty()) notifBar.NotifyWarn(raduk::core::ToWide(hcw));
    }

    // Phase 157.0e: a focuser whose number disagrees with the saved one.
    // Said, never synced silently, and not asked in a dialog here: a
    // modal at connect would stop the frame loop, and an unattended run
    // with it. The owner answers when pressing AUTO FOCUS, CALIBRATE or
    // GO TO (askFocuserTrust), or from Dash (focuser_trust).
    auto announceFocuserTrust = [&](const char* when) {
        if (!focuser.IsOpen() || focuser.PositionTrusted()) return;
        const std::string why = focuser.TrustProblem();
        Log("[FOCUS] %s: position NOT TRUSTED: %s\n", when, why.c_str());
        slog.Focuser("Position not trusted (%s): %s", when, why.c_str());
        notifBar.NotifyWarn(L"Focuser: " + raduk::core::ToWide(why) +
                            L". Press AUTO FOCUS or GO TO to answer");
        window.SetNotifBarHeight(notifBar.Height());
    };
    // True when the position is trusted afterwards.
    auto askFocuserTrust = [&]() -> bool {
        if (!focuser.IsOpen() || focuser.PositionTrusted()) return true;
        const std::wstring msg =
            L"The focuser's number does not match the one saved when it was last used:\n\n" +
            raduk::core::ToWide(focuser.TrustProblem()) +
            L"\n\nYes: put the saved number back (nothing moves)."
            L"\nNo: the focuser's number is right; keep it."
            L"\nCancel: decide later (automatic focus moves stay refused).";
        const int c = MessageBoxW(window.Handle(), msg.c_str(), L"RadukCapture \u2014 Focuser position",
                                  MB_YESNOCANCEL | MB_ICONWARNING | MB_DEFBUTTON3);
        if (c == IDYES || c == IDNO) {
            const bool ok = c == IDYES ? focuser.RestoreSavedPosition() : focuser.AcceptReportedPosition();
            const int at = focuser.GetPosition();
            Log("[FOCUS] owner: %s -> %s (position %d)\n", c == IDYES ? "put the saved number back" : "keep the focuser's number",
                ok ? "done" : "FAILED", at);
            slog.Focuser("Position %s by the owner: %d%s", c == IDYES ? "set back" : "accepted", at, ok ? "" : " (failed)");
            if (ok) notifBar.NotifyInfo(L"Focuser position confirmed: " + std::to_wstring(at));
            else    notifBar.NotifyWarn(L"Focuser position could not be confirmed: see the log");
            window.SetNotifBarHeight(notifBar.Height());
        }
        return focuser.PositionTrusted();
    };
    announceFocuserTrust("at startup");
    controls.SetFocuserTrustPrompt(askFocuserTrust);

    // Which card drives the preview. The rig runs five screens off two
    // GPUs, and the live preview presents through whichever adapter
    // drives the screen it is on; on the other card every frame costs a
    // cross-adapter copy for no gain, since both show the same picture.
    //
    // Said once at startup and once per move, never per frame.
    std::wstring previewAdapter = workspace.AdapterFor(window.Handle());
    {
        const std::wstring primaryAdapter = workspace.PrimaryAdapter();
        if (!previewAdapter.empty())
            Log("[LAYOUT] preview presents through %ls\n", previewAdapter.c_str());
        if (!previewAdapter.empty() && !primaryAdapter.empty() &&
            previewAdapter != primaryAdapter) {
            Log("[LAYOUT] WARNING preview is on %ls, not the primary's %ls - "
                "every frame costs a cross-adapter copy\n",
                previewAdapter.c_str(), primaryAdapter.c_str());
            notifBar.NotifyWarn(L"Preview is on the second GPU - every frame "
                                L"costs a cross-adapter copy");
        }
    }

    // ── The screens changed under us ──────────────────────────
    //
    // A monitor woke, slept, was unplugged, or a driver reset the
    // topology. Deliberately dull and defensive, and it logs what it
    // did: this fires during exactly the moments the rig is most
    // fragile, and a 3am misbehaviour has to be diagnosable afterwards.
    //
    // It re-places by saved layout rather than only rescuing. A monitor
    // coming back from sleep should get its windows back, not leave
    // them piled on the primary where a bare rescue would put them.
    // ── Screen-burn rotation ──────────────────────────────────
    // The owner, 2026-11-22: "To prevent screen burn the 4 display
    // monitors should rotate their full screen windows from monitor to
    // monitor every 15 minutes." Every window of ours that fills a screen
    // moves one screen along, left to right, the last to the first
    // (core/ScreenRotation.h). The main window and its live preview stay
    // put, and a screen with no full-screen window is never covered.
    // rig.ini [Rig] ScreenRotateMinutes (default 15, 0 = off).
    raduk::core::rotation::RotationTimer screenRotation;
    screenRotation.Configure((int)GetPrivateProfileIntA("Rig", "ScreenRotateMinutes", 15,
                                                        raduk::core::RigConfig::PublicIniPath().c_str()));
    auto steadySec = []() -> int64_t {
        return std::chrono::duration_cast<std::chrono::seconds>(
            std::chrono::steady_clock::now().time_since_epoch()).count();
    };
    auto rotateScreens = [&]() {
        namespace rt = raduk::core::rotation;
        const std::vector<rt::Screen> screens = rotationScreens();
        std::vector<rt::Win> wins;
        for (HWND h : ourWindows()) {
            if (h == window.Handle()) { wins.push_back(mainWindowAsWin()); continue; }
            RECT r{};
            if (!GetWindowRect(h, &r)) continue;
            rt::Win w;
            w.id = (intptr_t)h;
            w.rect = {r.left, r.top, r.right, r.bottom};
            w.zoomed = IsZoomed(h) != 0;
            w.visible = IsWindowVisible(h) != 0;
            // Hidden panels move with their screen, so one closed now
            // opens beside its neighbours. Not a minimised one, and not
            // a hidden maximised one: moving those means showing them.
            w.stay = IsIconic(h) || (!w.visible && w.zoomed);
            wins.push_back(w);
        }
        const auto moves = rt::PlanRotation(screens, wins);
        if (moves.empty()) return;
        // Moving a maximised window means restoring and maximising it
        // again, which activates it, and a panel's own F11 takes the
        // keyboard: give the focus back afterwards.
        const HWND fg = GetForegroundWindow();
        const HWND focus = GetFocus();
        int full = 0, plain = 0;
        for (const auto& mv : moves) {
            const HWND h = (HWND)mv.id;
            const int tw = (int)(mv.target.r - mv.target.l), th = (int)(mv.target.b - mv.target.t);

            // A window in its own full screen goes the long way round:
            // out of full screen, its WINDOWED rect moved to the new
            // screen, then full screen again there. Moving the
            // borderless rect alone left it believing it belonged on the
            // old screen, so F11 sent it back there -- its condition was
            // not kept. This way F11 gives its own window on the screen
            // it is on.
            const FullscreenOps* ops = nullptr;
            for (const auto& [role, o] : kFullscreen)
                if (o.hwnd == h) { ops = &o; break; }
            if (ops && IsWindowVisible(h) && ops->isFull()) {
                ops->set(false);
                RECT wr{};
                GetWindowRect(h, &wr);
                const rt::Rect moved = rt::TranslateRect({wr.left, wr.top, wr.right, wr.bottom},
                                                         screens[mv.from].work, screens[mv.to].work);
                SetWindowPos(h, nullptr, (int)moved.l, (int)moved.t,
                             (int)(moved.r - moved.l), (int)(moved.b - moved.t),
                             SWP_NOZORDER | SWP_NOACTIVATE);
                ops->set(true);
                ++full;
                continue;
            }
            if (mv.fill == rt::Fill::Maximized) {
                ShowWindow(h, SW_SHOWNOACTIVATE);   // restored, so it can move
                SetWindowPos(h, nullptr, (int)mv.target.l, (int)mv.target.t, tw, th,
                             SWP_NOZORDER | SWP_NOACTIVATE);
                ShowWindow(h, SW_MAXIMIZE);
            } else {
                SetWindowPos(h, nullptr, (int)mv.target.l, (int)mv.target.t, tw, th,
                             SWP_NOZORDER | SWP_NOACTIVATE);
            }
            if (mv.fill == rt::Fill::None) ++plain; else ++full;
        }
        if (fg && IsWindow(fg)) SetForegroundWindow(fg);
        if (focus && IsWindow(focus)) SetFocus(focus);
        ++rotationTurns;
        Log("[SCREENS] burn-in rotation: panel screens moved one along "
            "(%d full-screen, %d ordinary window(s); turn %d)\n", full, plain, rotationTurns);
    };
    if (screenRotation.Enabled())
        Log("[SCREENS] full-screen windows rotate every %d min (rig.ini ScreenRotateMinutes; 0 = off)\n",
            (int)GetPrivateProfileIntA("Rig", "ScreenRotateMinutes", 15,
                                       raduk::core::RigConfig::PublicIniPath().c_str()));
    else
        Log("[SCREENS] burn-in rotation off (rig.ini ScreenRotateMinutes=0)\n");

    window.SetDisplayChangeHandler([&]() {
        const int before = workspace.MonitorCount();
        const int now    = workspace.Detect();
        Log("[LAYOUT] display change: %d screen(s) -> %d\n", before, now);
        slog.Write("LAYOUT", "Display topology changed: %d screens -> %d",
                   before, now);

        // The profile is keyed by monitor count, so a changed count
        // means a different layout applies.
        if (now != before) workspace.SelectProfile();
        // The layout puts every window back where it is saved: the
        // burn-in rotation starts its period again from here.
        screenRotation.Restart(steadySec());
        rotationTurns = 0;    // Place below puts every window home

        // A full-screen window's saved rectangle is its WINDOWED one
        // now, so placing it while it fills a screen would shrink it to
        // that size and leave it borderless. Take it out of full screen,
        // place it, and fill the screen it lands on -- its saved one.
        std::vector<const FullscreenOps*> refill;
        for (const auto& [role, ops] : kFullscreen) {
            if (!ops.hwnd || !IsWindowVisible(ops.hwnd) || !ops.isFull()) continue;
            ops.set(false);
            refill.push_back(&ops);
        }

        for (const auto& [role, hwnd] : kPlacedWindows)
            workspace.Place(role, hwnd);

        for (const FullscreenOps* ops : refill) ops->set(true);
        if (!refill.empty())
            Log("[LAYOUT] display change: %d full-screen window(s) re-filled\n",
                (int)refill.size());

        // Anything still unreachable goes home. Place() already clamps
        // to a live screen, so this should find nothing -- but "should"
        // is not what you want standing between you and an unreachable
        // window in the dark.
        // D3: checked across every window we own. Place() above moves
        // only the ones with a role; this is the net under all of
        // them, and a window with no line in the layout file is the
        // one most likely to be left somewhere unreachable.
        std::vector<HWND> stranded;
        for (HWND hwnd : ourWindows()) {
            if (!IsWindowVisible(hwnd)) continue;
            RECT r{};
            if (!GetWindowRect(hwnd, &r)) continue;
            if (!workspace.WindowReachable(r)) {
                wchar_t cls[64] = {};
                GetClassNameW(hwnd, cls, 64);
                Log("[LAYOUT]   %ls was stranded - bringing it home\n", cls);
                stranded.push_back(hwnd);
            }
        }
        if (!stranded.empty()) {
            workspace.GatherToPrimary(stranded);
            slog.Write("LAYOUT", "%d window(s) were stranded and recovered",
                       (int)stranded.size());
            notifBar.NotifyWarn(L"A screen went away - windows that were on "
                                L"it have been brought back");
        }

        // The preview may now be presenting through the other card.
        const std::wstring nowAdapter = workspace.AdapterFor(window.Handle());
        if (!nowAdapter.empty() && nowAdapter != previewAdapter) {
            Log("[LAYOUT] preview now presents through %ls\n", nowAdapter.c_str());
            const std::wstring primaryAdapter = workspace.PrimaryAdapter();
            if (!primaryAdapter.empty() && nowAdapter != primaryAdapter)
                notifBar.NotifyWarn(L"Preview moved to the second GPU - every "
                                    L"frame now costs a cross-adapter copy");
            previewAdapter = nowAdapter;
        }
    });

    // Phase 72: one implementation for both entry points. Startup
    // calls it only when something is wrong; the READY button calls it
    // unconditionally, because someone pressing it has asked to see
    // the list whatever it says.
    auto showReadiness = [&]() {
        bool allTicked = raduk::gui::ShowReadinessDialog(
            window.Handle(), controls.PanelHwnd(), gatherReadiness,
            [&](const std::string& section) {
                helpWindow.ShowSection(section);
            });
        if (allTicked) {
            // They confirmed the cables among the rest, so the wrap
            // count should start from here rather than from connect.
            cordWrap.CablesDressed();
            Log("[READY] All manual items ticked - cord wrap reset\n");
        }
    };
    controls.SetReadinessCheckCallback([&]() {
        Log("[READY] Re-check requested\n");
        showReadiness();
    });

    {
        // The capture thread started moments ago. At startup the first
        // frame can easily arrive after this check would have run, and a
        // check that races the pipeline it is checking reports a failure
        // that is not real -- then blocks the launch with a modal dialog
        // about it, before any of the wiring below has happened. Give the
        // first frame a bounded chance to appear.
        //
        // The user-requested re-check deliberately does not wait: by then
        // the app has been running, and no frames means no frames.
        for (int i = 0; i < 40 && capture.Stats().framesCaptured.load() == 0; i++)
            std::this_thread::sleep_for(std::chrono::milliseconds(50));

        auto report = gatherReadiness();
        Log("[READY] %s\n", report.Summary().c_str());
        for (const auto& it : report.items) {
            // Only the things that need attention. Listing the passes
            // every launch buries them.
            if (it.state == raduk::core::ReadyState::Pass) continue;
            if (it.state == raduk::core::ReadyState::Manual) continue;
            Log("[READY]   %-10s %-5s %s\n", it.name.c_str(),
                raduk::core::ReadyStateName(it.state), it.detail.c_str());
        }
        if (report.AnyFailed())
            slog.System("Not ready: %s", report.Summary().c_str());
        if (alignedAtStart)
            notifBar.NotifyWarn(L"The mount was already aligned when RadukCapture started. That alignment is "
                                L"only right if the mount and tube haven't moved since - if they have, "
                                L"power-cycle the mount and run Quick Align.");

        // Phase 68 step 3: interrupt only when something is actually
        // wrong. Manual items never qualify on their own -- they are
        // reminders, and a dialog raised for them every launch is what
        // teaches people to dismiss it unread.
        if (report.WorthShowing() &&
            raduk::core::RigConfig::Get().showReadinessCheck) {
            showReadiness();
        }
    }

    // Phase 67: the only legitimate way to zero the cord-wrap total.
    // The app cannot see a cable, so it has to be told when one has
    // been freed; everything the warning later claims is measured from
    // this moment.
    // Phase 67 step 5: warn before a slew that would wrap the cables
    // further than the configured limit.
    //
    // The mount picks its own path for a GoTo -- the protocol carries
    // coordinates, not a direction -- so the forecast assumes the
    // SHORTEST turn. That is deliberately the optimistic case: if even
    // the short way breaks the limit, the long way certainly does, so
    // a warning raised on it is never a false alarm.
    //
    // The unwind is left to the user rather than driven automatically.
    // Shedding a turn means rotating the mount up to 360 degrees, which
    // is a long motion that can itself snag something; doing that
    // unattended on the strength of a dead-reckoned count is a worse
    // risk than the wrap. The dialog says which way to jog instead, and
    // the counter visibly falls as it unwinds.
    gotoPanel.SetPreSlewCheck([&](double raH, double decDeg) -> bool {
        // Phase 184.0: the Sun first, ahead of the keep-out sector and
        // cord wrap. The mount layer refuses this slew anyway; asking here
        // is where a person is present, so it is the one place that may
        // offer a solar session (the owner's choice, 2026-12-05).
        bool askSun = !solarSession.Active();
#ifdef RADUK_EMULATOR
        if (emuSunGuardOff) askSun = false;
#endif
        if (askSun) {
            const raduk::core::SunGuardVerdict sv = sunGuardVerdict(raH, decDeg);
            if (!sv.allowed) {
                Log("[SUNGUARD] GoTo refused: %s\n", sv.why.c_str());
                // A scenario has nobody to answer a dialog, and a dashboard
                // GoTo may have nobody at this PC: refuse, never ask, and
                // never offer a solar session from afar (184.1).
                if (g_scenario || g_remoteGoTo) {
                    slog.Mount("Slew refused by the Sun guard: %s", sv.why.c_str());
                    notifBar.NotifyError(raduk::core::ToWide("Slew refused by the Sun guard: " + sv.why).c_str());
                    {
                        std::lock_guard<std::mutex> lk(eventsMutex);
                        pendingEvents.push_back({"Sun guard: GoTo refused - " + sv.why, "err"});
                    }
                    return false;
                }
                const std::wstring why = raduk::core::ToWide(sv.why);
                wchar_t smsg[900];
                swprintf(smsg, 900,
                    L"Slew refused: %s.\n\n"
                    L"Pointing this telescope at the Sun without a filter destroys sight "
                    L"instantly and cooks the camera.\n\n"
                    L"Choose Yes ONLY if a full-aperture solar filter is fitted to the "
                    L"front of the telescope right now and the finder is capped or "
                    L"filtered. Yes starts a solar session: the Sun guard stays off until "
                    L"sunset, until you end it with Ctrl+Shift+S, or until RadukCapture "
                    L"closes.\n\n"
                    L"Start a solar session and slew?",
                    why.c_str());
                if (MessageBoxW(window.Handle(), smsg, L"Sun guard",
                                MB_YESNO | MB_ICONSTOP | MB_DEFBUTTON2) != IDYES) {
                    slog.Mount("Slew refused by the Sun guard: %s", sv.why.c_str());
                    return false;
                }
                solarSession.Start(raduk::core::CurrentJulianDate());
                Log("[SUNGUARD] Solar session started by the person (filter confirmed)\n");
                slog.Mount("Solar session started: Sun guard off until sunset or Ctrl+Shift+S");
                notifBar.NotifyWarn(L"Solar session: the Sun guard is off until sunset. Ctrl+Shift+S ends it now.");
                {
                    std::lock_guard<std::mutex> lk(eventsMutex);
                    pendingEvents.push_back({"Solar session started: the Sun guard is off until sunset", "warn"});
                }
            }
        }
        double alt = 0.0, az = 0.0;
        raduk::core::RADecToAltAzNow(raH, decDeg, alt, az);
        // Debt M3 (2026-12-15): a GoTo from Dash or the phone may have
        // nobody at this PC. It gets an altitude floor, and where a
        // person would be asked (keep-out sector, cord wrap) it is
        // refused instead: a dialog left open on an unattended PC also
        // stops the main loop. Refused like the Sun guard's remote case.
        // UNVERIFIED(item 121): send a remote goto_target below the floor, into the keep-out sector and past the wrap limit
        auto refuseRemote = [&](const std::string& why) {
            Log("[WS] Remote GoTo refused: %s\n", why.c_str());
            slog.Mount("Remote GoTo refused: %s", why.c_str());
            notifBar.NotifyError(raduk::core::ToWide("Remote GoTo refused: " + why).c_str());
            std::lock_guard<std::mutex> lk(eventsMutex);
            pendingEvents.push_back({"Remote GoTo refused - " + why, "err"});
            return false;
        };
        if (g_remoteGoTo) {
            namespace srr = raduk::core::skyrun;
            const auto& rcfg = raduk::core::RigConfig::Get();
            srr::Limits lim;
            std::string w;
            srr::ParseHorizon(rcfg.skyHorizon, lim.horizon, w);
            if (!srr::ParseSlewBounds(rcfg.skySlewAltMax, rcfg.skySlewAz, lim, w)) lim.slewSet = false;
            std::string why;
            if (!srr::RemoteGoToAllowed(lim, alt, az, &why)) return refuseRemote("the target is " + why);
        }
        // Phase 67 step 6: an obstruction sector, if one is configured.
        // Checked first because pointing into a wall is a harder stop
        // than wrapping a cable, and the two warnings should not stack
        // into a pair of dialogs.
        const auto& rigc = raduk::core::RigConfig::Get();
        if (rigc.KeepOutSet() &&
            raduk::core::BearingInArc(az, rigc.keepOutStartDeg,
                                      rigc.keepOutEndDeg)) {
            wchar_t kmsg[480];
            swprintf(kmsg, 480,
                L"That target is inside your keep-out sector.\n\n"
                L"  Target azimuth:  %.0f\u00b0\n"
                L"  Keep-out sector: %.0f\u00b0 to %.0f\u00b0 (clockwise)\n\n"
                L"This is the arc you marked as blocked - a wall, a tree, "
                L"the house. Slew anyway?",
                az, rigc.keepOutStartDeg, rigc.keepOutEndDeg);
            Log("[KEEPOUT] Target az %.0f is inside the sector %.0f-%.0f\n",
                az, rigc.keepOutStartDeg, rigc.keepOutEndDeg);
            if (g_remoteGoTo) return refuseRemote("the target is inside the keep-out sector");
            if (MessageBoxW(window.Handle(), kmsg, L"Keep-out sector",
                            MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES) {
                Log("[KEEPOUT] Slew cancelled\n");
                slog.Mount("Slew cancelled - target inside keep-out sector");
                return false;
            }
            slog.Mount("Keep-out warning overridden (az %.0f)", az);
            // Accepted: fall through so cord wrap still gets its say.
        }

        auto f = cordWrap.ForecastSlewTo(az);
        if (!f.usable || !f.wouldExceed) {               // nothing to say
            // Debt M4: the mount may take the long way, which the
            // warning does not assume; the log says when that matters.
            if (f.usable && f.longWouldExceed)
                Log("[CORDWRAP] Short way is fine (%+.0f deg); the long way round would reach %+.0f deg\n",
                    f.predictedDeg, f.longPredictedDeg);
            // UNVERIFIED(item 119): watch the wrap figure across real GoTos, including one the mount takes the long way
            cordWrap.NoteSlewTo(az);   // so a GoTo seen across a gap is still counted
            return true;
        }

        const wchar_t* jog = (f.predictedDeg > 0) ? L"west (anticlockwise)"
                                                  : L"east (clockwise)";
        wchar_t msg[640];
        swprintf(msg, 640,
            L"This slew would wrap the cables further than your limit.\n\n"
            L"  Travelled since CABLES OK:  %+.0f°\n"
            L"  This slew adds:             %+.0f°\n"
            L"  Would leave you at:         %+.0f°   (limit %.0f°)\n\n"
            L"To unwind, jog the mount %s until the wrap figure beside Az "
            L"drops, then slew again. Or press CABLES OK if you have just "
            L"freed them.\n\nSlew anyway?",
            cordWrap.CumulativeDeg(), f.turnDeg, f.predictedDeg,
            cordWrap.Limit(), jog);

        if (g_remoteGoTo) {
            char cw[120];
            std::snprintf(cw, sizeof cw, "the cables would wrap to %+.0f deg (limit %.0f)",
                          f.predictedDeg, cordWrap.Limit());
            return refuseRemote(cw);
        }
        Log("[CORDWRAP] Slew would reach %+.0f deg (limit %.0f) - asking\n",
            f.predictedDeg, cordWrap.Limit());
        int r = MessageBoxW(window.Handle(), msg, L"Cord wrap warning",
                            MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2);
        if (r == IDYES) {
            Log("[CORDWRAP] User chose to slew anyway\n");
            slog.Mount("Cord wrap warning overridden (%+.0f deg)", f.predictedDeg);
            cordWrap.NoteSlewTo(az);
            return true;
        }
        Log("[CORDWRAP] Slew cancelled\n");
        slog.Mount("Slew cancelled on cord-wrap warning");
        return false;
    });

    controls.SetRigSetupCallback([&]() {
        // The live azimuth is what makes the drawing checkable: a
        // bearing typed into a file is unfalsifiable, but one drawn
        // beside where the scope is actually pointing is not.
        raduk::gui::ShowRigSetupDialog(
            window.Handle(), controls.PanelHwnd(),
            [&]() -> double {
                return cordWrap.LastAz();   // -1 when not yet known
            });
        // The dialog can change the filter band, and the focuser panel
        // states it. Without this the label keeps naming the old filter
        // while the ADC figure beside it already uses the new band.
        controls.RefreshFilterLabel();
    });

    controls.SetCablesDressedCallback([&]() {
        double was = cordWrap.CumulativeDeg();
        cordWrap.CablesDressed();
        Log("[CORDWRAP] Cables dressed - reset from %+.0f deg\n", was);
        slog.Mount("Cord wrap reset (was %+.0f deg)", was);
        notifBar.NotifyInfo(L"Cord wrap reset - counting from here");
    });

    // Re-register align callback now that notifBar exists — adds notification flash
    // Phase 195.2: named, so the sky self-test's ALIGN is this same one.
    auto doAlign = [&](double ra_h, double dec_deg, const std::string& name) {
        // Phase 62: a one-point align, not merely a sync. The sync gives
        // the mount its orientation reference; tracking then has to be
        // switched on explicitly, which this never did -- so ALIGN could
        // not have started the drive however well the target was centred.
        // Both results are reported, because the old code discarded
        // SyncRADec's return and claimed "Aligned" unconditionally.
        Log("[ALIGN] One-point align on %s (RA=%.4fh Dec=%.4f)\n",
            name.c_str(), ra_h, dec_deg);
        bool synced = false, tracking = false, trackingPending = false;
        if (mount && mount->IsConnected()) {
            // A sync changes where the mount thinks it is; guiding holds
            // the axes with tracking off. End guiding first (2026-11-12).
            if (tracker.Stage() != raduk::core::AcquisitionStage::Off) tracker.Reset();
            // Phase 176.2: with the alt-az model on, the align is a model
            // point and the hand control is not synced (see the model).
            if (altAzQueuePoint(ra_h, dec_deg, "align", name)) {
                synced = true;
                Log("[ALIGN] kept as a pointing-model point; the hand control is not synced (AltAzModel=1)\n");
            } else {
                // 2026-12-19: a sync is stamped too, with where the hand
                // control said it pointed just before it.
                raduk::core::telemetry::AlignPointIn row;
                row.target = name; row.kind = "align"; row.mode = "sync";
                row.raJ2000H = ra_h; row.decJ2000 = dec_deg;
                double ha = 0, hz = 0;
                if (mount->GetAltAz(ha, hz)) { row.hcAlt = ha; row.hcAz = hz; }
                if (raduk::core::RigConfig::Get().SiteIsSet()) altAzTrueNow(ra_h, dec_deg, row.trueAlt, row.trueAz);
                synced = mount->SyncRADec(ra_h, dec_deg);
                // 208.1: a new frame, even when the reply says refused: on
                // 2026-12-19 21:16 a garbled or timed-out sync reply was
                // logged as refused, and the sync had been applied.
                { std::lock_guard<std::mutex> lk(ptOffsetMx); ptOffset.Reset(); }
                row.outcome = synced ? "synced" : "sync_refused";
                if (altAzModelOn) row.detail = "the model could not take it (no site or no mount position), so the hand control was synced";
                alignRow(row);
            }
            if (synced) tracking = mount->SetTrackingMode(IMount::ALT_AZ);
            // 2026-11-21: an ACK the hand control would not read back is
            // "confirming", settled by the position poll; never REFUSED.
            trackingPending = tracking && !mount->TrackingModeKnown();
            Log("[ALIGN] sync=%s tracking=%s\n",
                synced ? "ok" : "REFUSED",
                !tracking ? "REFUSED" : trackingPending ? "ALT-AZ sent, confirming" : "ALT-AZ");
            slog.Mount("Align: %s sync=%s tracking=%s", name.c_str(),
                       synced ? "ok" : "refused",
                       tracking ? "alt-az" : "refused");
        }
        for (auto* m : kMaps) m->SetMountPosition(ra_h, dec_deg, true);
        std::wstring wname(name.begin(), name.end());
        if (synced && tracking && trackingPending)
            notifBar.NotifyInfo(L"★ Aligned on " + wname + L" - tracking sent, confirming (TRK line)");
        else if (synced && tracking)
            notifBar.NotifyInfo(L"★ Aligned on " + wname + L" - tracking ALT-AZ");
        else if (synced)
            notifBar.NotifyWarn(L"Synced on " + wname + L" - mount refused tracking");
        else
            notifBar.NotifyError(L"Mount refused the sync - not aligned");
        // The scope is on this object now: its profile follows (2026-11-15).
        if (synced) profileForTarget(name, false);
    };
    mountCtrl.SetAlignCallback(doAlign);

    // RC is always in control - no CPWI. Set initial state before callbacks wired.
    if (startInRCControl) {
        controls.SetRCControl(true);
        Log("[INIT] RC in control (NexStar direct)\n");
    }

    {
        std::vector<std::string> names;
        for (const auto& p : profiles.Profiles()) names.push_back(p.name);
        controls.SetProfileNames(names);
        controls.SetActiveProfile(0);
    }

    controls.SetProfileLoadCallback([&](int index) {
        profiles.SetActive(index);
        const TargetProfile* p = profiles.Active();
        if (!p) return;
        slewHold.Disarm();   // phase 217.0: LOAD is the profile's frame, on purpose
        ApplyProfile(*p, &cam,
                     focuser.IsOpen()    ? &focuser : nullptr,
                     mount && mount->IsConnected() ? mount : nullptr, slog, profileHooks);
        controls.SetActiveProfile(index);
        CaptureConfig cfg = capturer.Config();
        cfg.filePrefix = p->filePrefix.empty() ? p->name : p->filePrefix;
        capturer.SetConfig(cfg);
        // The NOTES panel is filled by profileHooks.syncUi, with the
        // rest of the panel -- so the GoTo auto-load and APEX
        // load_profile fill it too, and there is one place that knows
        // which profile the box is showing.
    });

    controls.SetProfileSaveCallback([&](int index) {
        TargetProfile* p = profiles.ProfileAt(index);
        if (!p) return;
        // Capture the LIVE rig state, not just the notes box. Before
        // Phase 61 this wrote the stored profile straight back out, so
        // SAVE silently preserved the old numbers and a night of
        // tuning was lost on the next LOAD -- the settings that
        // actually worked never reached disk.
        if (cam.IsOpen()) {
            p->gain         = (int)cam.GetControlValue(ControlId::Gain);
            // SDK exposure is microseconds; the profile stores ms.
            p->exposureMs   = (double)cam.GetControlValue(ControlId::ExposureUs) / 1000.0;
            // Not from a camera that has no gamma control: GetControl
            // answers 0 for those, and the profile's own value is better.
            ControlRange gammaCaps;
            if (cam.GetControlRange(ControlId::Gamma, gammaCaps))
                p->gamma    = (int)cam.GetControlValue(ControlId::Gamma);
            p->wbRed        = (int)cam.GetControlValue(ControlId::WhiteBalanceRed);
            p->wbBlue       = (int)cam.GetControlValue(ControlId::WhiteBalanceBlue);
            p->usbBandwidth = (int)cam.GetControlValue(ControlId::UsbBandwidth);
            p->highSpeed    = cam.GetControlValue(ControlId::HighSpeedMode) != 0;

            int aW = 0, aH = 0, aB = 1; ImageType aT = ImageType::Raw8;
            if (cam.GetRegion(aW, aH, aB, aT) && aW > 0 && aH > 0) {
                // Phase 217.0: the full frame a slew opened is not this
                // profile's frame; SAVE keeps the frame it was holding.
                if (slewHold.Pending() && aW == slewHold.FullW() && aH == slewHold.FullH() &&
                    _stricmp(slewHold.Target().c_str(), p->name.c_str()) == 0) {
                    Log("[PROFILE] %s: kept its %dx%d frame (the %dx%d frame is the one a slew opened)\n",
                        p->name.c_str(), slewHold.ProfileW(), slewHold.ProfileH(), aW, aH);
                    p->roiWidth  = slewHold.ProfileW();
                    p->roiHeight = slewHold.ProfileH();
                } else {
                    p->roiWidth  = aW;
                    p->roiHeight = aH;
                }
                p->binning   = aB;
                p->imgType   = aT;  // phase 149.0b: the app's own format
            }
        }
        // Focus is the setting most worth preserving: ApplyProfile drives
        // the focuser to p->focusPosition on every LOAD, so a stale value
        // actively defocuses the rig.
        // Phase 161.0a: only a position that was read. A failed read used
        // to save 0, and the next LOAD drove the focuser there.
        if (focuser.IsOpen()) {
            int fp = 0;
            if (focuser.TryGetPosition(fp)) p->focusPosition = fp;
            else Log("[PROFILE] Focus position not saved: the focuser's position could not be read\n");
        }

        // Phase 85: the capture fields too. LOAD now pushes these into
        // the panel, so SAVE has to read them back or the round trip is
        // one-way: a limit or prefix typed into CAPTURE would be lost on
        // the next load, and the profile would quietly reimpose the old
        // one. These three are the whole overlap between the two
        // sections that were merged.
        p->filePrefix = controls.GetFilePrefix();
        // 2026-11-24: during a recording held to the derotation window the
        // panel shows the window's figure; the profile keeps the owner's.
        if (controls.GetLimitByFrames()) {
            p->limitType  = "frames";
            p->limitValue = ownLimit.active ? (int)ownLimit.frames : (int)controls.GetLimitFrames();
        } else {
            p->limitType  = "time";
            p->limitValue = ownLimit.active ? (int)ownLimit.sec : (int)controls.GetLimitTimeSec();
        }
        // Notes are the one field SAVE cannot simply read off the
        // rig. The box holds a note for ONE profile, and it is empty
        // until something fills it, so writing it unconditionally
        // emptied whichever profile the combo named. That is how
        // saturn.ini lost its note during a Jupiter session.
        const std::string boxNotes = controls.GetNotes();
        const bool takeBoxNotes =
            NotesBoxMayReplaceStored(boxNotes, controls.NotesProfile(),
                                     p->name, p->notes);
        if (takeBoxNotes) {
            p->notes = boxNotes;
            // The box now speaks for this profile, so a later SAVE can
            // clear the note deliberately.
            controls.SetNotes(boxNotes, p->name);
        }
        profiles.Save(*p);
        Log("[PROFILE] Saved %s: gain=%d exp=%.2fms gamma=%d wb=%d/%d "
            "usb=%d focus=%d roi=%dx%d limit=%s/%d prefix=%s\n",
            p->name.c_str(), p->gain, p->exposureMs, p->gamma,
            p->wbRed, p->wbBlue, p->usbBandwidth, p->focusPosition,
            p->roiWidth, p->roiHeight, p->limitType.c_str(),
            p->limitValue, p->filePrefix.c_str());
        slog.Profile("Saved: %s (gain=%d exp=%.2fms focus=%d)",
                     p->name.c_str(), p->gain, p->exposureMs, p->focusPosition);
        // Silence here is what made the old loss invisible. The bar,
        // not a dialog: SAVE must not stop to be acknowledged, and
        // nothing has gone wrong -- a note was simply left alone.
        if (!takeBoxNotes) {
            wchar_t wName[64] = {};
            MultiByteToWideChar(CP_UTF8, 0, p->name.c_str(), -1, wName, 64);
            notifBar.NotifyWarn(std::wstring(L"Saved ") + wName +
                                L" - kept its stored note (NOTES box is empty)");
            Log("[PROFILE] %s: empty NOTES box belongs to '%s' - "
                "stored note kept\n",
                p->name.c_str(), controls.NotesProfile().c_str());
            slog.Profile("Saved: %s (stored note kept)", p->name.c_str());
        }
    });

    // ── Profile editor modal (Phase 9/10 — EDIT button) ───────────
    // Builds a WS_POPUP dialog window entirely in code (no .rc resource).
    // Shows all TargetProfile fields as labeled edit boxes.
    // SAVE & CLOSE writes back to the profile and persists to disk.
    controls.SetProfileEditCallback([&](int index) {
        if (index < 0 || index >= (int)profiles.Profiles().size()) return;

        // We need a mutable copy to edit
        TargetProfile prof = profiles.Profiles()[index];
        // The name before the dialog can rename it -- the NOTES box is
        // keyed by name, so this is what tells us whether the box is
        // showing the note being edited here.
        const std::string editedName = prof.name;

        // ── Dialog dimensions ─────────────────────────────────
        const int DW = 420, DH = 548;
        const int LW = 130, EW = 250, EH = 22;
        const int PX = 12, PY = 10, ROWH = 28;

        // Centre over main window
        RECT wr; GetWindowRect(window.Handle(), &wr);
        int dlgX = wr.left + (wr.right  - wr.left - DW) / 2;
        int dlgY = wr.top  + (wr.bottom - wr.top  - DH) / 2;

        // ── Create the dialog window ──────────────────────────
        HWND hDlg = CreateWindowExW(
            WS_EX_DLGMODALFRAME | WS_EX_TOPMOST,
            L"STATIC",     // placeholder; we subclass immediately
            L"Edit Profile",
            WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE,
            dlgX, dlgY, DW, DH,
            window.Handle(), nullptr, GetModuleHandle(nullptr), nullptr);
        if (!hDlg) return;

        // Dark background
        SetClassLongPtrW(hDlg, GCLP_HBRBACKGROUND,
            (LONG_PTR)CreateSolidBrush(Theme::Rgb::PANEL));

        // ── Helpers ───────────────────────────────────────────
        auto MkLabel = [&](const wchar_t* txt, int x, int y, int w, int h) -> HWND {
            HWND h2 = CreateWindowExW(0, L"STATIC", txt, WS_CHILD | WS_VISIBLE | SS_LEFT,
                x, y, w, h, hDlg, nullptr, GetModuleHandle(nullptr), nullptr);
            return h2;
        };
        auto MkEdit = [&](const wchar_t* txt, int x, int y, int w, int h, int id) -> HWND {
            HWND h2 = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", txt,
                WS_CHILD | WS_VISIBLE | ES_LEFT | ES_AUTOHSCROLL,
                x, y, w, h, hDlg, (HMENU)(INT_PTR)id, GetModuleHandle(nullptr), nullptr);
            return h2;
        };

        // ── Build rows ────────────────────────────────────────
        // Each row: label on left (LW px), edit box (EW px), 1 row apart ROWH px
        int y = PY;

        enum EditIds {
            ED_NAME=3001, ED_GAIN, ED_EXP, ED_GAMMA,
            ED_WBR, ED_WBB, ED_USB, ED_FOCUS,
            ED_LIMIT, ED_PREFIX, ED_NOTES, ED_CAMERA,
            BTN_SAVE=3100, BTN_CANCEL
        };

        wchar_t tmp[64];
        struct Row { const wchar_t* lbl; HWND edit; } rows[12];
        int ri = 0;

        // Name
        MkLabel(L"Profile Name:", PX, y+3, LW, EH);
        const std::wstring wName = raduk::core::ToWide(prof.name);
        rows[ri++] = {L"Profile Name:", MkEdit(wName.c_str(), PX+LW, y, EW, EH, ED_NAME)};
        y += ROWH;

        // Gain
        MkLabel(L"Gain (0-570):", PX, y+3, LW, EH);
        swprintf(tmp, 64, L"%d", prof.gain);
        rows[ri++] = {L"Gain:", MkEdit(tmp, PX+LW, y, EW, EH, ED_GAIN)};
        y += ROWH;

        // Exposure ms
        MkLabel(L"Exposure (ms):", PX, y+3, LW, EH);
        swprintf(tmp, 64, L"%.3f", prof.exposureMs);
        rows[ri++] = {L"Exposure ms:", MkEdit(tmp, PX+LW, y, EW, EH, ED_EXP)};
        y += ROWH;

        // Gamma
        MkLabel(L"Gamma (1-100):", PX, y+3, LW, EH);
        swprintf(tmp, 64, L"%d", prof.gamma);
        rows[ri++] = {L"Gamma:", MkEdit(tmp, PX+LW, y, EW, EH, ED_GAMMA)};
        y += ROWH;

        // WB Red
        MkLabel(L"WB Red (0-100):", PX, y+3, LW, EH);
        swprintf(tmp, 64, L"%d", prof.wbRed);
        rows[ri++] = {L"WB Red:", MkEdit(tmp, PX+LW, y, EW, EH, ED_WBR)};
        y += ROWH;

        // WB Blue
        MkLabel(L"WB Blue (0-100):", PX, y+3, LW, EH);
        swprintf(tmp, 64, L"%d", prof.wbBlue);
        rows[ri++] = {L"WB Blue:", MkEdit(tmp, PX+LW, y, EW, EH, ED_WBB)};
        y += ROWH;

        // USB Bandwidth
        MkLabel(L"USB Bandwidth %:", PX, y+3, LW, EH);
        swprintf(tmp, 64, L"%d", prof.usbBandwidth);
        rows[ri++] = {L"USB BW:", MkEdit(tmp, PX+LW, y, EW, EH, ED_USB)};
        y += ROWH;

        // Focus position
        MkLabel(L"Focus Position:", PX, y+3, LW, EH);
        swprintf(tmp, 64, L"%d", prof.focusPosition);
        rows[ri++] = {L"Focus Pos:", MkEdit(tmp, PX+LW, y, EW, EH, ED_FOCUS)};
        y += ROWH;

        // Limit frames
        MkLabel(L"Limit Frames:", PX, y+3, LW, EH);
        swprintf(tmp, 64, L"%d", prof.limitValue);
        rows[ri++] = {L"Limit Frames:", MkEdit(tmp, PX+LW, y, EW, EH, ED_LIMIT)};
        y += ROWH;

        // File prefix
        MkLabel(L"File Prefix:", PX, y+3, LW, EH);
        const std::wstring wPfx = raduk::core::ToWide(prof.filePrefix);
        rows[ri++] = {L"File Prefix:", MkEdit(wPfx.c_str(), PX+LW, y, EW, EH, ED_PREFIX)};
        y += ROWH;

        // Notes
        MkLabel(L"Notes:", PX, y+3, LW, EH);
        const std::wstring wNotes = raduk::core::ToWide(prof.notes);
        rows[ri++] = {L"Notes:", MkEdit(wNotes.c_str(), PX+LW, y, EW, EH, ED_NOTES)};
        y += ROWH;

        // Camera (2026-11-15): the camera these settings are for. A
        // profile that names none is offered the one connected now, so
        // saving it stamps it; cleared, it means any camera.
        MkLabel(L"Camera:", PX, y+3, LW, EH);
        const std::wstring wCam = raduk::core::ToWide(
            prof.camera.empty() ? raduk::core::RigConfig::Get().cameraName : prof.camera);
        rows[ri++] = {L"Camera:", MkEdit(wCam.c_str(), PX+LW, y, EW, EH, ED_CAMERA)};
        y += ROWH + 6;

        // ── Buttons ───────────────────────────────────────────
        const int BW = 120, BH2 = 28;
        CreateWindowExW(0, L"BUTTON", L"SAVE && CLOSE",
            WS_CHILD | WS_VISIBLE | BS_OWNERDRAW | WS_TABSTOP,
            PX, y, BW, BH2, hDlg,
            (HMENU)(INT_PTR)BTN_SAVE, GetModuleHandle(nullptr), nullptr);
        CreateWindowExW(0, L"BUTTON", L"CANCEL",
            WS_CHILD | WS_VISIBLE | BS_OWNERDRAW | WS_TABSTOP,
            PX + BW + 12, y, BW, BH2, hDlg,
            (HMENU)(INT_PTR)BTN_CANCEL, GetModuleHandle(nullptr), nullptr);

        // Apply dark font to all children
        HFONT hFont = CreateFontW(-13, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
            ANSI_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
            DEFAULT_PITCH | FF_DONTCARE, L"Barlow Condensed");
        if (hFont) {
            EnumChildWindows(hDlg, [](HWND child, LPARAM lp) -> BOOL {
                SendMessage(child, WM_SETFONT, (WPARAM)lp, FALSE);
                return TRUE;
            }, (LPARAM)hFont);
        }

        // ── Modal loop — subclassed WndProc ───────────────────
        // Root causes of the old freeze+slew bug:
        //   1. WM_COMMAND from child buttons is dispatched by DefWindowProc to
        //      hDlg — the raw GetMessage loop never saw it on the right hwnd.
        //   2. Only the main window was disabled; PanelWndProc still forwarded
        //      arrow keys to the main window → accidental mount jog.
        // Fix: SetWindowSubclass on hDlg to catch WM_COMMAND correctly.
        //      Disable BOTH the main window and the panel for the duration.

        bool saved = false;

        struct DlgState { bool* pSaved; bool done; };
        DlgState dlgState { &saved, false };
        SetWindowLongPtrW(hDlg, GWLP_USERDATA, (LONG_PTR)&dlgState);

        struct DlgSubclass {
            static LRESULT CALLBACK Proc(HWND hw, UINT m, WPARAM wp, LPARAM lp,
                                         UINT_PTR, DWORD_PTR) {
                auto* st = reinterpret_cast<DlgState*>(
                               GetWindowLongPtrW(hw, GWLP_USERDATA));
                {   // phase 178.3b: flat button faces and fields
                    LRESULT fr = 0;
                    if (raduk::gui::flat::HandleButtonsAndFields(m, wp, lp, fr)) return fr;
                }
                if (m == WM_COMMAND) {
                    int id   = LOWORD(wp);
                    int note = HIWORD(wp);
                    if (note == BN_CLICKED && (id == 3100 || id == 3101)) {
                        if (st) { *(st->pSaved) = (id == 3100); st->done = true; }
                        return 0;
                    }
                }
                if (m == WM_KEYDOWN && wp == VK_ESCAPE) {
                    if (st) { *(st->pSaved) = false; st->done = true; }
                    return 0;
                }
                if (m == WM_CLOSE) {
                    if (st) { *(st->pSaved) = false; st->done = true; }
                    return 0;
                }
                return DefSubclassProc(hw, m, wp, lp);
            }
        };
        SetWindowSubclass(hDlg, DlgSubclass::Proc, 1, 0);

        // Disable main window AND panel — prevents jog key forwarding
        EnableWindow(window.Handle(),      FALSE);
        EnableWindow(controls.PanelHwnd(), FALSE);
        SetForegroundWindow(hDlg);

        MSG msg2 = {};
        while (!dlgState.done) {
            if (!GetMessageW(&msg2, nullptr, 0, 0)) break; // WM_QUIT — propagate
            if (!IsDialogMessageW(hDlg, &msg2)) {          // handles Tab/Enter/Esc
                TranslateMessage(&msg2);
                DispatchMessageW(&msg2);
            }
        }

        // ── Read back values if saved ─────────────────────────
        if (saved) {
            // Ask each control how long its text is rather than
            // guessing: this read-back ran through wchar_t[256] and
            // char[256], so SAVE & CLOSE quietly shortened any note
            // past ~255 characters -- and planet_focus.ini ships a
            // 323-character one, so opening it here and saving was
            // enough to lose the tail. Same sizing as the NOTES panel
            // in ControlPanel; both go through core/TextConv.h.
            auto GetEditA = [&](int id) -> std::string {
                return raduk::core::GetWindowTextUtf8(GetDlgItem(hDlg, id));
            };
            auto GetEditI = [&](int id, int def) -> int {
                std::string s = GetEditA(id);
                return s.empty() ? def : atoi(s.c_str());
            };
            auto GetEditF = [&](int id, double def) -> double {
                std::string s = GetEditA(id);
                return s.empty() ? def : atof(s.c_str());
            };

            prof.name          = GetEditA(ED_NAME);
            prof.gain          = GetEditI(ED_GAIN,  prof.gain);
            prof.exposureMs    = GetEditF(ED_EXP,   prof.exposureMs);
            prof.gamma         = GetEditI(ED_GAMMA, prof.gamma);
            prof.wbRed         = GetEditI(ED_WBR,   prof.wbRed);
            prof.wbBlue        = GetEditI(ED_WBB,   prof.wbBlue);
            prof.usbBandwidth  = GetEditI(ED_USB,   prof.usbBandwidth);
            prof.focusPosition = GetEditI(ED_FOCUS, prof.focusPosition);
            prof.limitValue    = GetEditI(ED_LIMIT, prof.limitValue);
            prof.filePrefix    = GetEditA(ED_PREFIX);
            prof.notes         = GetEditA(ED_NOTES);
            prof.camera        = GetEditA(ED_CAMERA);

            // Clamp values to valid ranges
            prof.gain          = std::max(0,      std::min(570,    prof.gain));
            prof.exposureMs    = std::max(0.001,  std::min(60000.0,prof.exposureMs));
            prof.gamma         = std::max(1,      std::min(100,    prof.gamma));
            prof.wbRed         = std::max(0,      std::min(100,    prof.wbRed));
            prof.wbBlue        = std::max(0,      std::min(100,    prof.wbBlue));
            prof.usbBandwidth  = std::max(40,     std::min(100,    prof.usbBandwidth));
            prof.focusPosition = std::max(0,      std::min(600000, prof.focusPosition));

            // Write back into the profiles collection and persist
            // profiles.Profiles() returns const&; we save via Save() with the modified copy
            profiles.Save(prof);
            // Reload all so the in-memory copy matches disk
            profiles.LoadAll();

            // If the NOTES box is showing this profile's note, it is
            // now the stale one: SAVE would write it straight back
            // over what was just typed here, which is the same loss
            // by another route.
            if (controls.NotesProfile() == editedName)
                controls.SetNotes(prof.notes, prof.name);

            // Refresh combo box names (name may have changed)
            {
                std::vector<std::string> names;
                for (const auto& p : profiles.Profiles()) names.push_back(p.name);
                controls.SetProfileNames(names);
                controls.SetActiveProfile(index);
            }

            slog.Profile("Edited: %s", prof.name.c_str());
            Log("[PROFILE] Edited and saved: %s\n", prof.name.c_str());
        }

        // Cleanup — re-enable both windows before destroying the dialog
        EnableWindow(controls.PanelHwnd(), TRUE);
        EnableWindow(window.Handle(),      TRUE);
        SetForegroundWindow(window.Handle());
        RemoveWindowSubclass(hDlg, DlgSubclass::Proc, 1);
        DestroyWindow(hDlg);
        if (hFont) DeleteObject(hFont);
    });

    // ── Status bar ─────────────────────────────────────────────
    StatusBar statusBar;
    raduk::gui::StatusStripWindow statusStrip;      // Phase 120
    statusStrip.Create(window.Handle());
    statusStrip.Place(window.PreviewWidth());
    statusBar.Init(statusStrip.Target(), window.DWriteFactory());
    statusBar.SetEmulatorMode(useEmulator);
    statusBar.SetProfile("Jupiter");
    statusStrip.AddTips(statusBar);   // phase 181.3: hover tips on the fields

    // ── Preview renderer ───────────────────────────────────────
    PreviewRenderer preview;
    // Phase 149.0: the full sensor and the camera's name, from the camera.
    {
        const auto& rgc = raduk::core::RigConfig::Get();
        preview.SetSensorMax(rgc.cameraWidth, rgc.cameraHeight);
        toolbar.SetFullSensor(rgc.cameraWidth, rgc.cameraHeight);
        telemetry.camera = rgc.cameraName;
    }
    if (!preview.Init(window.RenderTarget(), window.DWriteFactory()) ||
        !preview.SetFrameSize(roiWidth, roiHeight)) {
        Log("[FATAL] PreviewRenderer init failed\n");
        analyzer.Stop(); capture.Stop(); cam.Close(); return 1;
    }
    // Phase 181.3b: hover tips on the preview's side panels, which are
    // drawn in DIPs into the main window.
    raduk::gui::Tooltips previewTips;
    previewTips.Create(window.Handle());
    previewTips.AddHover([&](POINT p) -> const char* {
        float dx = 96.0f, dy = 96.0f;
        if (window.RenderTarget()) window.RenderTarget()->GetDpi(&dx, &dy);
        const float s = 96.0f / (dx > 0 ? dx : 96.0f);
        return preview.TipKeyAt((float)p.x * s, (float)p.y * s);
    });

    // Phase 47b: every solve, and every slew that invalidates one,
    // on its way to the thing that draws the cursor. An unsolved
    // result is the invalidation.
    gotoPanel.SetWcsCallback([&](const raduk::sky::SolveResult& r,
                                 int fw, int fh) {
        if (!r.solved) {
            preview.ClearPlateSolution();
            Log("[WCS] cleared\n");
            return;
        }
        const raduk::sky::PlateSolution ps =
            raduk::sky::PlateSolutionFromSolve(r, fw, fh);
        preview.SetPlateSolution(ps);
        if (ps.valid) {
            // Phase 155.4: every solve's scale against the configured one.
            {
                val::Solve s;
                s.unixSec    = (int64_t)std::time(nullptr);
                s.measured   = raduk::sky::ArcsecPerPixel(ps);
                s.configured = RigConfig::Get().plateScaleArcsecPx;
                s.frameW = fw; s.frameH = fh;
                int rw = 0, rh = 0, rbin = 1;
                ImageType rit{};
                if (cam.GetRegion(rw, rh, rbin, rit) && rbin > 0) s.bin = rbin;
                std::lock_guard<std::mutex> lk(valMu);
                valLog.AddSolve(s);
            }
            Log("[WCS] %dx%d  %.3f\"/px  %s  ref [%.1f,%.1f]\n",
                fw, fh, raduk::sky::ArcsecPerPixel(ps),
                raduk::sky::IsMirrored(ps) ? "mirrored" : "normal",
                ps.refX, ps.refY);
        } else {
            Log("[WCS] solve carried no usable geometry\n");
        }
    });

    // Now that there is something to draw on, the jog path can really
    // clear the solution; see the shared_ptr above.
    *invalidateWcs = [&preview]() { preview.ClearPlateSolution(); };
    preview.SetSensorROI(roiWidth, roiHeight);

    // Phase 89: hand the finished RGBA to the share view as well. An
    // empty std::function until the window is up, and the view itself
    // drops most of the frames it is offered.
    preview.SetPresentSink(
        [&](const uint8_t* rgba, int fw, int fh) {
            shareView.Present(rgba, fw, fh);
        });

    // ── Wire handlers ──────────────────────────────────────────
    window.SetMoveHandler([&]() {
        controls.OnMainWindowMoved();
        notifBar.SnapToMainWindow();
        window.SetNotifBarHeight(notifBar.Height());
        toolbar.SnapToMainWindow(notifBar.Height());
        statusStrip.Place(window.PreviewWidth());
    });

    // ── Phase 47: click to recentre ───────────────────────
    //
    // Centring a planet by jogging is overshoot in the dark: a jog
    // moves the MOUNT, and which way the image then goes depends on
    // where the camera sits in the focuser. The phase 51 calibration
    // already measured that, so a click can be exact -- and the same
    // solve the guide loop uses turns the offset into two pulses.
    //
    // Deliberately per-click with Ctrl held rather than a mode. A mode
    // that moves the telescope is a mode somebody forgets they are in,
    // and the first sign of it is the target leaving the frame.
    //
    // Everything that could make the move wrong refuses instead. The
    // notification says which, because "nothing happened" is the one
    // response that teaches the user nothing.
    // The guards a recentre needs before it may pulse, and the pulse
    // sender itself. Shared with phase 48's framing restore, so the two
    // can never disagree about when moving is safe or how it is done.
    // 'who' starts every refusal, so the user knows which one refused.
    auto recentreReady = [&](const wchar_t* who,
                             raduk::core::GuideCalibration& cal,
                             raduk::core::GuideResponse& resp) -> bool {
        if (!mount || !mount->IsConnected()) {
            notifBar.NotifyWarn(std::wstring(who) + L": no mount connected");
            return false;
        }
        if (!tracker.HasCalibration()) {
            notifBar.NotifyWarn(std::wstring(who) + L" needs a guide "
                                L"calibration -- run it once first");
            return false;
        }
        // While the loop is actively correcting, a manual move is two
        // hands on the same wheel: it would pull the target off centre
        // and the loop would pull it back.
        const auto stage = tracker.Stage();
        if (stage == raduk::core::AcquisitionStage::Locked ||
            stage == raduk::core::AcquisitionStage::Centering) {
            notifBar.NotifyWarn(std::wstring(who) + L": the tracker is "
                                L"centring already -- stop it first");
            return false;
        }

        cal  = tracker.Calibration();
        resp = raduk::core::GuideResponse{ cal.exPerMs, cal.eyPerMs,
                                           cal.nxPerMs, cal.nyPerMs };
        double altNow = -1.0, azNow = 0.0;
        if (mount->GetAltAz(altNow, azNow))
            resp = raduk::core::RescaleForAltitude(resp, cal.altDeg,
                                                   (float)altNow);
        return true;
    };

    // NexStar's PulseGuide blocks for the duration, so the pulses go on
    // their own thread and the UI is not held for several seconds --
    // which means the caller must have had its say already.
    auto sendRecentrePulses = [&](int eMs, int nMs) {
        suspendTrackerForJog(true);
        IMount* mnt = mount;
        // 2026-11-07: through the tracker's rate-offset pulse, which the
        // calibration's px/ms belong to. A plain PulseGuide replaces the
        // axis's tracking on this mount and moves by a different amount.
        auto* trk = &tracker;
        workers.Spawn([mnt, trk, eMs, nMs, suspendTrackerForJog]() {
            using raduk::core::GuideDirection;
            if (eMs != 0) {
                trk->RatePulse(mnt, eMs > 0 ? GuideDirection::East
                                            : GuideDirection::West,
                               eMs > 0 ? eMs : -eMs);
                std::this_thread::sleep_for(std::chrono::milliseconds(50));
            }
            if (nMs != 0) {
                trk->RatePulse(mnt, nMs > 0 ? GuideDirection::North
                                            : GuideDirection::South,
                               nMs > 0 ? nMs : -nMs);
            }
            Log("[RECENTRE] pulses done\n");
            suspendTrackerForJog(false);
        });
    };

    auto doRecentreClick = [&](float sxD2D, float syD2D) {
        int fx = 0, fy = 0;
        if (!preview.ScreenToFramePixel(sxD2D, syD2D, fx, fy)) return;

        raduk::core::GuideCalibration cal;
        raduk::core::GuideResponse resp;
        if (!recentreReady(L"Recentre", cal, resp)) return;

        // 10 s is about 75" at the configured guide rate, which is far
        // more than a planet ever sits from centre. Past that the right
        // tool is a GoTo, and PlanRecentre says so rather than sending
        // a clamped pulse to somewhere nobody asked for.
        const raduk::core::RecentrePlan plan = raduk::core::PlanRecentre(
            (float)fx, (float)fy,
            preview.FrameWidthPx(), preview.FrameHeightPx(),
            resp, cal.arcsecPerPx, 10000);

        if (!plan.valid) {
            wchar_t w[160] = {};
            MultiByteToWideChar(CP_UTF8, 0, plan.why, -1, w, 160);
            notifBar.NotifyWarn(std::wstring(L"Recentre: ") + w);
            Log("[RECENTRE] refused at [%d,%d]: %s (%.0f px, %.1f\" off centre)\n",
                fx, fy, plan.why, plan.offsetPx, plan.offsetArcsec);
            return;
        }

        Log("[RECENTRE] [%d,%d] -> centre: %.0f px (%.1f\") "
            "E/W %dms N/S %dms\n",
            fx, fy, plan.offsetPx, plan.offsetArcsec,
            plan.eastMs, plan.northMs);
        slog.Mount("Recentre from [%d,%d]: %.1f\" (E/W %dms N/S %dms)",
                   fx, fy, plan.offsetArcsec, plan.eastMs, plan.northMs);

        // Said before the move, not after.
        {
            wchar_t w[160] = {};
            swprintf(w, 160, L"Recentring %.0f px (%.1f\")  E/W %dms  N/S %dms",
                     plan.offsetPx, plan.offsetArcsec,
                     plan.eastMs, plan.northMs);
            notifBar.NotifyInfo(w);
        }
        sendRecentrePulses(plan.eastMs, plan.northMs);
    };

    // ── Phase 48: framing recall ("go to previous image") ─────
    //
    // Shift+G: pick a past capture, and the telescope goes back to it.
    // Its observation record says what it was pointed at; the slew is
    // the GoTo panel's own DoGoTo, so the keep-out sector, the cord-
    // wrap forecast and the profile auto-load all apply exactly as for
    // any other GoTo. Nothing here commands the mount directly.
    //
    // PlanRecall adds what the GoTo buttons check elsewhere -- aligned,
    // above the Tonight list's 15 degree floor -- and one thing no GoTo
    // checks yet: distance from the Sun. Then a confirmation, defaulting
    // to No, because a slew picked from a file is a slew the person at
    // the eyepiece did not see coming.
    //
    // Ctrl+Shift+G, afterwards: put the target back where it sat in the
    // recorded frame, through the click-to-recentre path above. Only
    // needed when that framing was off-centre on purpose; acquisition
    // after the GoTo centres it otherwise.
    raduk::core::ObservationRecord recallRec;
    bool recallLoaded = false;

    auto toWide = [](const std::string& s) {
        std::wstring w;
        const int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
        if (n > 1) { w.resize(n - 1); MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, &w[0], n); }
        return w;
    };

    auto doRecallFraming = [&]() {
        wchar_t fileBuf[MAX_PATH] = {};
        const std::wstring initDir = toWide(controls.GetOutputDir());
        OPENFILENAMEW ofn{};
        ofn.lStructSize = sizeof(ofn);
        ofn.hwndOwner   = window.Handle();
        ofn.lpstrFilter = L"Captures (*_observation.txt, *.ser, *.fits)\0*_observation.txt;*.ser;*.fits\0"
                          L"All files\0*.*\0";
        ofn.lpstrFile   = fileBuf;
        ofn.nMaxFile    = MAX_PATH;
        ofn.lpstrInitialDir = initDir.empty() ? nullptr : initDir.c_str();
        ofn.lpstrTitle  = L"Recall framing - pick a past capture";
        ofn.Flags       = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
        if (!GetOpenFileNameW(&ofn)) return;

        std::string picked;
        {
            const int n = WideCharToMultiByte(CP_UTF8, 0, fileBuf, -1, nullptr, 0, nullptr, nullptr);
            if (n > 1) { picked.resize(n - 1); WideCharToMultiByte(CP_UTF8, 0, fileBuf, -1, &picked[0], n, nullptr, nullptr); }
        }
        const std::string obsPath = raduk::core::ObservationPathFor(picked);

        std::string text;
        if (FILE* f = _wfopen(toWide(obsPath).c_str(), L"rb")) {
            char buf[4096];
            size_t got;
            while ((got = fread(buf, 1, sizeof(buf), f)) > 0 && text.size() < (1u << 20))
                text.append(buf, got);
            fclose(f);
        } else {
            notifBar.NotifyWarn(L"Recall: no observation record beside that capture "
                                L"-- it was recorded before phase 48");
            Log("[RECALL] no record at %s\n", obsPath.c_str());
            return;
        }

        raduk::core::ObservationRecord rec;
        std::string why;
        if (!raduk::core::ParseObservation(text, rec, &why)) {
            notifBar.NotifyWarn(L"Recall: " + toWide(why));
            Log("[RECALL] %s: %s\n", obsPath.c_str(), why.c_str());
            return;
        }

        raduk::core::RecallInputs in;
        in.mountConnected = mount && mount->IsConnected();
        in.mountAligned   = in.mountConnected &&
                            (mount->IsAligned() || gotoPanel.IsPlateSynced());
        double tRa = 0, tDec = 0;
        if (gotoPanel.LookupNow(rec.target, tRa, tDec)) {
            in.targetResolved = true;
            in.resolvedRaH = tRa; in.resolvedDecDeg = tDec;
        }
        if (gotoPanel.LookupNow("Sun", tRa, tDec)) {
            in.sunKnown = true;
            in.sunRaH = tRa; in.sunDecDeg = tDec;
        }
        in.altitudeNow = [](double ra, double dec, double& alt) {
            if (!raduk::core::RigConfig::Get().SiteIsSet()) return false;
            double az = 0;
            raduk::core::RADecToAltAzNow(ra, dec, alt, az);
            return true;
        };

        const raduk::core::RecallPlan plan = raduk::core::PlanRecall(rec, in);
        if (!plan.valid) {
            notifBar.NotifyWarn(L"Recall refused: " + toWide(plan.why));
            Log("[RECALL] refused %s: %s\n", rec.file.c_str(), plan.why.c_str());
            slog.Mount("Recall refused (%s): %s", rec.file.c_str(), plan.why.c_str());
            return;
        }

        const std::string when = raduk::core::FormatUtcIso(rec.startUnix);
        const std::wstring wFile = toWide(rec.file), wWhen = toWide(when);
        const std::wstring wTarget = toWide(rec.target), wProfile = toWide(rec.profile);
        wchar_t msg[900];
        swprintf(msg, 900,
            L"Slew the telescope back to this capture?\n\n"
            L"  Capture:   %s\n"
            L"  Recorded:  %s\n"
            L"  Target:    %s\n"
            L"  Profile:   %s\n\n"
            L"  Slew to:   RA %.4fh  Dec %+.3f°  (%s)\n"
            L"  Altitude now: %.0f°\n\n"
            L"The slew goes through the normal GoTo, so the keep-out and "
            L"cable-wrap checks still apply.",
            wFile.c_str(),
            wWhen.empty()    ? L"(time not recorded)" : wWhen.c_str(),
            wTarget.empty()  ? L"(none recorded)"     : wTarget.c_str(),
            wProfile.empty() ? L"(none recorded)"     : wProfile.c_str(),
            plan.raHours, plan.decDeg,
            plan.fromCatalogue ? L"where it is tonight" : L"the recorded mount position",
            plan.altNowDeg);
        if (MessageBoxW(window.Handle(), msg, L"Recall framing",
                        MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) != IDYES) {
            Log("[RECALL] declined: %s\n", rec.file.c_str());
            return;
        }

        Log("[RECALL] %s -> %s RA %.4fh Dec %+.3f (%s), alt %.1f\n",
            rec.file.c_str(), plan.name.c_str(), plan.raHours, plan.decDeg,
            plan.fromCatalogue ? "catalogue now" : "recorded position",
            plan.altNowDeg);
        slog.Mount("Recall %s: %s", rec.file.c_str(), plan.name.c_str());

        recallRec    = rec;
        recallLoaded = true;
        gotoPanel.RequestGoTo(plan.raHours, plan.decDeg, plan.name);
    };

    auto doRecallOffset = [&]() {
        if (!recallLoaded) {
            notifBar.NotifyWarn(L"Framing restore: recall a capture first (Shift+G)");
            return;
        }
        if (mount && mount->IsConnected() && mount->IsSlewing()) {
            notifBar.NotifyWarn(L"Framing restore: the mount is still slewing");
            return;
        }
        if (!tracker.LastCentroidValid()) {
            notifBar.NotifyWarn(L"Framing restore: no target in the frame to move "
                                L"-- start acquisition so it is found");
            return;
        }
        raduk::core::GuideCalibration cal;
        raduk::core::GuideResponse resp;
        if (!recentreReady(L"Framing restore", cal, resp)) return;

        const float nx = tracker.LastCentroidX(), ny = tracker.LastCentroidY();
        const raduk::core::RecentrePlan plan = raduk::core::PlanFramingRestore(
            recallRec, nx, ny,
            preview.FrameWidthPx(), preview.FrameHeightPx(),
            resp, cal.arcsecPerPx, 10000);
        if (!plan.valid) {
            wchar_t w[160] = {};
            MultiByteToWideChar(CP_UTF8, 0, plan.why, -1, w, 160);
            notifBar.NotifyWarn(std::wstring(L"Framing restore: ") + w);
            Log("[RECALL] offset refused: %s (now %.0f,%.0f, recorded %.0f,%.0f)\n",
                plan.why, nx, ny, recallRec.targetXPx, recallRec.targetYPx);
            return;
        }
        Log("[RECALL] offset (%.0f,%.0f) -> (%.0f,%.0f): E/W %dms N/S %dms\n",
            nx, ny, recallRec.targetXPx, recallRec.targetYPx,
            plan.eastMs, plan.northMs);
        slog.Mount("Recall framing restore: E/W %dms N/S %dms",
                   plan.eastMs, plan.northMs);
        {
            wchar_t w[160] = {};
            swprintf(w, 160, L"Restoring recorded framing %.0f px  E/W %dms  N/S %dms",
                     plan.offsetPx, plan.eastMs, plan.northMs);
            notifBar.NotifyInfo(w);
        }
        sendRecentrePulses(plan.eastMs, plan.northMs);
    };

    // Forward clicks to preview renderer for frame bar + ROI drag start
    window.SetClickHandler([&](float x, float y) -> bool {
        return preview.HandleMouseDown(x, y);
    });

    // Mouse move — feeds rubber-band drag
    window.SetMouseMoveHandler([&](float x, float y) {
        preview.HandleMouseMove(x, y);
        // Phase 24: feed hover position for pixel readout (convert screen→D2D coords)
        if (preview.PixelReadoutEnabled()) {
            float dpi = window.DpiScale();
            preview.SetPixelHover(x / dpi, y / dpi);
        }
    });

    // Phase 24: pixel click lock/unlock.
    // Phase 47: Ctrl+click puts the clicked pixel in the middle.
    window.SetPixelClickHandler([&](float x, float y) {
        const float dpi = window.DpiScale();
        if (GetKeyState(VK_CONTROL) & 0x8000) {
            doRecentreClick(x / dpi, y / dpi);
            return;   // a recentre is not also a pixel lock
        }
        if (preview.PixelReadoutEnabled())
            preview.ClickPixelLock(x / dpi, y / dpi);
    });

    // Mouse up — completes ROI selection
    window.SetMouseUpHandler([&](float x, float y) {
        preview.HandleMouseUp(x, y);
    });

    // Phase 88: store the live rig so the next launch comes back to it.
    // Reads the camera rather than any cached copy, so whatever the user
    // actually last dialled in is what gets kept -- including changes
    // made with the sliders, which write straight to the camera and are
    // not mirrored anywhere else.
    auto saveSession = [&](const char* why) {
        auto& rg = raduk::core::RigConfig::Get();
        rg.lastRoiWidth  = roiWidth;
        rg.lastRoiHeight = roiHeight;
        rg.lastBitDepth  = roiBits;
        if (cam.IsOpen()) {
            rg.lastGain       = (int)cam.GetControlValue(ControlId::Gain);
            rg.lastExposureMs = (float)(cam.GetControlValue(ControlId::ExposureUs) / 1000.0);
            rg.lastGamma      = (int)cam.GetControlValue(ControlId::Gamma);
            rg.lastWbRed      = (int)cam.GetControlValue(ControlId::WhiteBalanceRed);
            rg.lastWbBlue     = (int)cam.GetControlValue(ControlId::WhiteBalanceBlue);
            rg.lastUsb        = (int)cam.GetControlValue(ControlId::UsbBandwidth);
        }
        rg.Save();
        Log("[SESSION] Saved (%s): %dx%d %d-bit gain=%d exp=%.2fms gamma=%d wb=%d/%d usb=%d\n",
            why, rg.lastRoiWidth, rg.lastRoiHeight, rg.lastBitDepth,
            rg.lastGain, rg.lastExposureMs, rg.lastGamma,
            rg.lastWbRed, rg.lastWbBlue, rg.lastUsb);
    };

    // ── Phase 84: the one place the capture format changes ────
    // Three paths reconfigured the camera -- startup, a dragged box and
    // the [ROI] crop -- each carrying its own copy of the
    // stop/apply/read-back/reallocate/restart sequence, and each
    // hardcoding RAW8. Nothing could widen an ROI again, so a crop was
    // permanent until restart. This is the sequence they now share and
    // the only place bit depth is decided.
    auto applyFormat = [&](int reqW, int reqH, int bits,
                           int wantCx, int wantCy, const char* why) -> bool {
        if (!cam.IsOpen()) return false;
        roiFollow.Disarm();   // the render loop re-arms on the new format

        // ASI alignment: width %8, height %2. Enforced here rather than
        // at each call site, so a preset and a dragged box cannot
        // disagree about what is legal.
        int w = std::max(8, std::min(reqW, cam.MaxWidth()));
        int h = std::max(2, std::min(reqH, cam.MaxHeight()));
        w = (w / 8) * 8;
        h = (h / 2) * 2;
        const ImageType type = (bits == 16) ? ImageType::Raw16 : ImageType::Raw8;

        // The origin is NOT computed here. The camera may grant a
        // smaller mode than was asked for, and an origin clamped against
        // the requested size then leaves the ROI somewhere it was never
        // meant to be -- asking for the full sensor and being given less
        // used to pin it to the top-left corner instead of the centre.
        // So callers say where they want the ROI CENTRED, and the origin
        // is derived below from the size actually granted.

        const bool wasRecording = capturer.IsRecording();
        if (wasRecording) {
            // A format change mid-file would leave the rest of the SER
            // unreadable, so the file is closed. Not a normal finish,
            // so it must not auto-stack.
            capturer.StopRecording(false);
            usbMgr.SetCapturing(false);
        }

        capture.Stop();                      // required before SetROI
        cam.SetRegion(w, h, 1, type);

        // Believe the camera, not the request. Both the real SDK and the
        // emulator clamp, and trusting the request is how the ring buffer
        // ends up sized for a frame that never arrives.
        {
            int aW = w, aH = h, aB = 1;
            ImageType aT = type;
            cam.GetRegion(aW, aH, aB, aT);
            w = aW; h = aH;
            bits = (aT == ImageType::Raw16) ? 16 : 8;
        }

        // Now that the real size is known, place it. Centre-in, origin-out:
        // the ROI ends up where it was asked to be whatever the camera
        // decided to grant.
        int absX = wantCx - w / 2;
        int absY = wantCy - h / 2;
        absX = std::max(0, std::min(absX, cam.MaxWidth()  - w));
        absY = std::max(0, std::min(absY, cam.MaxHeight() - h));
        absX = (absX / 8) * 8;
        absY = (absY / 2) * 2;
        cam.SetStartPos(absX, absY);

        roiWidth  = w; roiHeight = h; roiBits = bits;
        roiStartX = absX; roiStartY = absY;

        const int bytes = FrameSizeBytes(
            w, h, (bits == 16) ? ImageType::Raw16 : ImageType::Raw8);
        ring.Allocate(DEFAULT_RING_SIZE, bytes);
        capture.Start(cam, ring, 8.0);

        preview.SetFrameSize(w, h);
        tracker.NotifyFrameChanged();   // guiding re-references, not a runaway
        preview.SetSensorROI(w, h);
        statusBar.SetCameraStats(0.0, 0, cam.GetTemperatureC(), w, h, bits);
        toolbar.UpdateFormat(w, h, bits);

        Log("[FORMAT] %s -> %dx%d @ (%d,%d)  %d-bit  %d bytes/frame\n",
            why ? why : "change", w, h, absX, absY, bits, bytes);
        slog.System("Format: %dx%d %d-bit (%s)", w, h, bits,
                    why ? why : "change");

        if (wasRecording && capturer.StartRecording(w, h, bits))
            usbMgr.SetCapturing(true);
        // Persisted straight away. A format change is deliberate, and
        // the app does get killed at the mount rather than closed.
        saveSession("format change");
        return true;
    };

    // ── Phase 157.0c: find and calibrate wide, image small ───────
    //
    // An auto-acquire runs on a wide frame and the profile's frame comes
    // back when it ends (core/AcquireFrame.h says when). On a 640x480 ROI a
    // GoTo's pointing error left the target at the edge, calibration
    // refused it, and the first soak made 0 locks in 7.
    raduk::core::WideAcquire wideAcq;
    auto wideIn = [&]() {
        raduk::core::WideAcquire::In in;
        const auto& rig = raduk::core::RigConfig::Get();
        in.enabled   = rig.acquireWide;
        in.wideMaxW  = rig.acquireWideMaxW;
        in.wideMaxH  = rig.acquireWideMaxH;
        in.acquiring = tracker.AutoAdvancing();
        in.recording = capturer.IsRecording();
        in.focusing  = core.afCtl.Busy();   // the frame holds still under a sweep
        in.locked    = tracker.Stage() == raduk::core::AcquisitionStage::Locked;
        in.centroidValid = tracker.LastCentroidValid();
        in.centroidX = roiStartX + (int)tracker.LastCentroidX();   // ROI-relative to sensor
        in.centroidY = roiStartY + (int)tracker.LastCentroidY();
        in.roiW  = roiWidth;  in.roiH  = roiHeight;
        in.roiCx = roiStartX + roiWidth / 2;
        in.roiCy = roiStartY + roiHeight / 2;
        in.sensorW = cam.MaxWidth();
        in.sensorH = cam.MaxHeight();
        return in;
    };
    auto applyWide = [&](const raduk::core::WideAcquire::Out& o) {
        using Act = raduk::core::WideAcquire::Act;
        if (o.act == Act::None) return;
        if (o.act == Act::Forget) {
            preview.HoldViewScale(0, 0);   // the operator changed the frame: their view
            Log("[ACQUIRE] %s\n", o.why);
            return;
        }
        const int fromW = roiWidth, fromH = roiHeight;
        const char* tag = (o.act == Act::Widen) ? "acquire wide" : "acquire restore";
        // 2026-11-24: the preview keeps the view it had; only the camera
        // reads wide (PreviewRenderer::HoldViewScale).
        if (o.act == Act::Widen) preview.HoldViewScale(fromW, fromH);
        else                     preview.HoldViewScale(0, 0);
        applyFormat(o.w, o.h, roiBits, o.cx, o.cy, tag);
        if (o.act == Act::Widen) wideAcq.NoteApplied(roiWidth, roiHeight);
        Log("[ACQUIRE] %s: %dx%d -> %dx%d\n", o.why, fromW, fromH, roiWidth, roiHeight);
        slog.System("Acquire frame: %s (%dx%d)", o.why, roiWidth, roiHeight);
    };
    auto stepWide = [&]() { applyWide(wideAcq.Step(wideIn())); };
    restoreBeforeRecording = [&]() { applyWide(wideAcq.BeforeRecording(wideIn())); };

    // startX/startY arrive ROI-RELATIVE (PreviewRenderer computes them
    // within the currently displayed frame) -- convert to sensor-absolute.
    // 2026-12-12, the owner: "When I draw a box around a centoid, that
    // should become the ROI and area of focus." The box is centred on
    // the target inside it, measured by the render loop on the frame the
    // box was drawn on (boxCentre), so the new ROI holds the target in
    // its middle however roughly the box was drawn, and the analyser and
    // AUTO FOCUS, which measure the whole frame, measure that target.
    // A box with nothing bright in it keeps its own centre.
    preview.SetROIChangeCallback([&](int newW, int newH, int startX, int startY) {
        int cx = roiStartX + startX + newW / 2;
        int cy = roiStartY + startY + newH / 2;
        const char* why = "dragged box";
        if (boxCentre.valid && (newW < cam.MaxWidth() || newH < cam.MaxHeight())) {
            cx = roiStartX + (int)std::lround(boxCentre.x);
            cy = roiStartY + (int)std::lround(boxCentre.y);
            why = "dragged box, centred on the target";
            Log("[ROI] box centred on the target at sensor (%d,%d), not the box's centre (%d,%d)\n",
                cx, cy, roiStartX + startX + newW / 2, roiStartY + startY + newH / 2);
        }
        boxCentre.valid = false;
        followEdge.Reset();
        applyFormat(newW, newH, roiBits, cx, cy, why);
    });

    // ── Phase 85: fill in the profile hooks ───────────────────
    // Declared far above, next to the GoTo auto-load callback that
    // captured it; only here are applyFormat and the panel setters in
    // scope. Both hooks run on an explicit target selection only --
    // selecting an object on the map or in GoTo, pressing LOAD, or an
    // APEX load_profile. Startup never calls ApplyProfile, so the app
    // still comes up at full frame.
    profileHooks.setFormat = [&](int w, int h, int bits) {
        // Keep the ROI where it already is. A profile says how wide to
        // read the sensor, not where to point it -- the mount and the
        // tracker decide that, and recentring here would fight them.
        applyFormat(w, h, bits,
                    roiStartX + roiWidth / 2, roiStartY + roiHeight / 2,
                    "profile");
    };
    // Phase 95: the analyser only answers the star question when told.
    profileHooks.setStarMode = [&](bool on) { analyzer.SetStarMode(on); };
    profileHooks.mountBusy = [&]() { return tracker.IsRunning(); };

    profileHooks.syncUi = [&](const TargetProfile& p) {
        // The slider is in microseconds; the profile stores milliseconds.
        controls.SetCameraSliders(p.gain, (int)(p.exposureMs * 1000.0),
                                  p.gamma, p.wbRed, p.wbBlue, p.usbBandwidth);
        controls.SetFilePrefix(p.filePrefix.empty() ? p.name : p.filePrefix);
        // The note, and whose note it is. Every explicit profile load
        // comes through here, so the box and its owner can never
        // disagree about which profile is on screen.
        controls.SetNotes(p.notes, p.name);
        // limitValue means frames or seconds depending on limitType, and
        // the two boxes are separate, so only the matching one is set.
        const bool byFrames = (p.limitType != "time");
        controls.SetCaptureLimit(byFrames,
                                 byFrames ? (uint32_t)p.limitValue : 0,
                                 byFrames ? 0.0 : (double)p.limitValue);
        Log("[PROFILE] Panel synced: gain=%d exp=%.2fms gamma=%d wb=%d/%d "
            "usb=%d limit=%s/%d prefix=%s\n",
            p.gain, p.exposureMs, p.gamma, p.wbRed, p.wbBlue, p.usbBandwidth,
            p.limitType.c_str(), p.limitValue,
            (p.filePrefix.empty() ? p.name : p.filePrefix).c_str());
    };

    // ── Phase 46: connect / disconnect all hardware ──────────
    //
    // Until now the rig was all-or-nothing at startup: whatever was
    // switched on and plugged in when the app launched was what the
    // session had. A camera that dropped off USB, a mount switched on
    // late, a focuser in the wrong socket -- each meant closing the app
    // and starting again, in the dark, usually after something had
    // already been framed.
    //
    // One button, three devices. What a press does is
    // raduk::core::NextAction's decision, not this code's: everything
    // up means disconnect (end of session), anything less means pick up
    // what is missing -- because the way a rig arrives at "two of three"
    // is a device that was not ready yet, and tearing down the two that
    // work is never the wanted answer there.
    auto currentLinks = [&]() {
        raduk::core::DeviceLinks d;
        d.camera  = cam.IsOpen();
        d.focuser = focuser.IsOpen();
        d.mount   = mountProxy.IsConnected();
        return d;
    };

    auto reportLinks = [&](const raduk::core::DeviceLinks& before) {
        const raduk::core::DeviceLinks after = currentLinks();
        const std::string msg = raduk::core::LinkSummary(before, after);
        wchar_t w[256] = {};
        MultiByteToWideChar(CP_UTF8, 0, msg.c_str(), -1, w, 256);
        // Amber unless everything is up: a bar that says "connected"
        // in green while the mount is missing is how a night gets lost
        // to a telescope that was never going to track.
        if (raduk::core::LinkStateOf(after) == raduk::core::LinkState::All)
            notifBar.NotifyInfo(w);
        else
            notifBar.NotifyWarn(w);
        Log("[HW] %s\n", msg.c_str());
        slog.System("Hardware: %s", msg.c_str());
        toolbar.UpdateHardware(after);
    };

    auto connectMissing = [&]() {
        const raduk::core::DeviceLinks before = currentLinks();

        // Camera first, same order as startup, because the preview and
        // every analyser downstream hang off it.
        if (!cam.IsOpen()) {
            if (cam.Open(0)) {
                Log("[HW] Camera: %s\n", cam.Name().c_str());
                logIdentity('C', cam.Identity());
                gotoPanel.SetPixelSizeUm(cam.Describe().pixelSizeUm);
                // Phase 149.0: a different camera may have been plugged in.
                {
                    const CameraInfo ci = cam.Describe();
                    if (raduk::core::RigConfig::Get().NoteCamera(ci.name, ci.maxWidth, ci.maxHeight,
                                                                 ci.pixelSizeUm, ci.isColor))
                        Log("[HW] A different camera: %s\n",
                            raduk::core::RigConfig::Get().Train().Describe().c_str());
                    preview.SetSensorMax(ci.maxWidth, ci.maxHeight);
                    toolbar.SetFullSensor(ci.maxWidth, ci.maxHeight);
                    telemetry.camera = ci.name;
                }
                // The settings the session was using, not the camera's
                // defaults: a reconnect mid-session should look like
                // nothing happened.
                const auto& rgs = raduk::core::RigConfig::Get();
                if (rgs.HasLastCamera()) {
                    cam.SetGain(rgs.lastGain >= 0 ? rgs.lastGain : 100);
                    cam.SetExposure(rgs.lastExposureMs > 0.0f
                                        ? (double)rgs.lastExposureMs : 8.0);
                    cam.SetGamma(rgs.lastGamma >= 0 ? rgs.lastGamma : 50);
                    cam.SetWhiteBalance(rgs.lastWbRed  >= 0 ? rgs.lastWbRed  : 52,
                                        rgs.lastWbBlue >= 0 ? rgs.lastWbBlue : 47);
                    cam.SetUSBBandwidth(rgs.lastUsb >= 0 ? rgs.lastUsb : 80);
                    cam.SetHighSpeedMode(true);
                }
                // applyFormat owns the ROI, the ring buffer and the
                // capture thread together. Reusing it here rather than
                // repeating those three steps is the difference between
                // one restart path and two that drift apart.
                applyFormat(roiWidth, roiHeight, roiBits,
                            roiStartX + roiWidth / 2,
                            roiStartY + roiHeight / 2, "hardware connect");
            } else {
                Log("[HW] Camera: open failed\n");
            }
        }

        if (!focuser.IsOpen()) {
#ifdef RADUK_EMULATOR
            focuser.Open(0);
#else
            if (!useEmulator && EAFFocuser::GetCount() > 0) focuser.Open(0);
#endif
            configureFocuser();
            if (focuser.IsOpen()) {
                Log("[HW] EAF: pos=%d\n", focuser.GetPosition());
                logIdentity('F', focuser.Identity());
                focuserLost = false;
                announceFocuserTrust("after connecting");   // 157.0e
            }
            else
                Log("[HW] EAF: not found\n");
        }

        if (!mountProxy.IsConnected()) {
            // A fresh choice, not a reconnect of the old object: CPWI
            // may have started since launch, or the hand control may
            // have come up on a different port.
            mountProxy.SetBackend(connectMountBackend());
            announceMountSim();
            if (mountProxy.IsConnected()) {
                controls.SetRCControl(startInRCControl);
                Log("[HW] Mount: %s\n", mountProxy.ConnectionId().c_str());
            }
        }

        reportLinks(before);
    };

    auto disconnectAll = [&]() {
        const raduk::core::DeviceLinks before = currentLinks();

        // Order is the reverse of connecting, and the first two steps
        // are not optional: a recording left open mid-write is a
        // truncated SER, and the tracker would keep pulsing a mount
        // that is about to go away.
        if (capturer.IsRecording()) {
            capturer.StopRecording(false);   // not a normal finish: no auto-stack
            usbMgr.SetCapturing(false);
        }
        if (tracker.IsRunning()) tracker.Reset();
        core.afCtl.Cancel();

        homeAbort("the mount is disconnecting");   // phase 199.0
        rigAbort("the mount is disconnecting");    // phase 200.0
        if (mountProxy.IsConnected()) {
            mountProxy.StopSlew(0);
            mountProxy.StopSlew(1);
            gotoPanel.StopSatellite("disconnecting");
            mountProxy.Disconnect();
        }
        g_mountForCrash = nullptr;   // not left pointing at a retired mount
        // Forget the backend without destroying it -- the tracker
        // thread may still be inside a pulse on it. MountProxy keeps
        // retired backends alive for exactly that reason.
        mountProxy.ClearBackend();

        if (focuser.IsOpen()) focuser.Close();
        focuserLost = false;   // 157.0e: the owner disconnected it; nothing to recover

        if (cam.IsOpen()) {
            capture.Stop();     // before the camera, always
            cam.Close();
        }

        reportLinks(before);
    };

    auto doHardwareButton = [&]() {
        const raduk::core::DeviceLinks links = currentLinks();
        if (raduk::core::NeedsConfirmation(links, capturer.IsRecording())) {
            if (MessageBoxW(window.Handle(),
                    L"A capture is recording.\n\n"
                    L"Disconnecting closes the file and stops the mount.\n"
                    L"Disconnect anyway?",
                    L"RadukCapture \u2014 Disconnect hardware",
                    MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES)
                return;
        }
        if (raduk::core::NextAction(links) ==
                raduk::core::LinkAction::DisconnectAll)
            disconnectAll();
        else
            connectMissing();
    };

    // Reticle toggle — now lives on the frame bar. Keyboard R key still works.
    // preview.ToggleReticle() is the single source of truth for state.
    // ── Phase 39: framing shot ────────────────────────────────
    // A faint target is invisible at planetary settings, so checking
    // whether it is even in frame meant dialling gain and exposure up
    // by hand and remembering what they were. This does that and puts
    // them back.
    //
    // Restore is driven from the main thread via WM_USER+11 rather than
    // from the sleeping thread: the camera control writes belong on the
    // thread that owns the rest of them, and a detached thread writing
    // gain while the user drags the gain slider is a race.
    //
    // Deliberately not a one-frame grab. The spec said capture a single
    // frame and display it, but the preview is already live, so leaving
    // the boosted settings up for five seconds shows the same thing and
    // avoids a second capture path that could desync the ring buffer.
    struct FramingShot {
        std::atomic<bool> active{false};
        int    savedGain = 0;
        long   savedExpUs = 0;
    };
    static FramingShot framing;
    auto doFramingShot = [&]() {
        if (!cam.IsOpen()) return;
        if (framing.active.load()) {
            Log("[FRAME] Framing shot already running\n");
            return;
        }
        if (capturer.IsRecording()) {
            // Boosting gain mid-recording would put unusable frames in
            // the middle of the file, and the user would not find out
            // until stacking.
            notifBar.NotifyWarn(L"Framing shot not available while recording");
            Log("[FRAME] Refused - recording in progress\n");
            return;
        }
        framing.savedGain  = (int)cam.GetControlValue(ControlId::Gain);
        framing.savedExpUs = (long)cam.GetControlValue(ControlId::ExposureUs);
        framing.active.store(true);

        cam.SetGain(570);            // slider maximum; HCG well into deep gain
        cam.SetExposure(2000.0);     // ms - long enough for a faint disc
        notifBar.NotifyInfo(L"Framing shot - boosted for 5s, then restored");
        Log("[FRAME] Framing shot: gain %d->570, exp %.1fms->2000ms\n",
            framing.savedGain, framing.savedExpUs / 1000.0);
        slog.Camera("Framing shot (5s boost)");

        workers.Spawn([&]() {
            if (!workers.SleepFor(5000)) return;
            PostMessage(window.Handle(), WM_USER + 11, 0, 0);
        });
    };
    window.SetFramingShotHandler([&]() { doFramingShot(); });
    // Debt S4: the person ends a solar session (Ctrl+Shift+S, or the
    // palette). Ending one is always safe, so it asks nothing.
    window.SetSolarSessionEndHandler([&]() {
        if (solarSession.End()) {
            Log("[SUNGUARD] Solar session ended by the person\n");
            slog.Mount("Solar session ended by the person. The Sun guard is back on.");
            notifBar.NotifyInfo(L"Solar session ended. The Sun guard is back on.");
            std::lock_guard<std::mutex> lk(eventsMutex);
            pendingEvents.push_back({"Solar session ended by the person. The Sun guard is back on.", "info"});
        } else {
            notifBar.NotifyInfo(L"No solar session is running. The Sun guard is on.");
        }
    });
    toolbar.SetFramingShotCallback([&]() { doFramingShot(); });

    // ── Phase 45: move, size and rotate the reticle ──────
    // Modifiers rather than new keys: the plain wheel and plain drag are
    // the preview zoom and the ROI rubber band, both used constantly.
    // Each change reports the new state, because an overlay nudged by
    // accident with no feedback is just a mystery.
    auto reticleState = [&]() {
        wchar_t b[128];
        if (!preview.ReticleVisible()) return;
        if (preview.ReticleRotatable())
            swprintf(b, 128, L"%ls  %.0f%%  %.0f°",
                     preview.ReticleLabel(),
                     preview.ReticleScale() * 100.0f,
                     preview.ReticleRotation());
        else
            swprintf(b, 128, L"%ls  %.0f%%", preview.ReticleLabel(),
                     preview.ReticleScale() * 100.0f);
        notifBar.NotifyInfo(b);
        // Logged too. The notification bar is transient and cannot be
        // read back, so without this the transform is unverifiable --
        // the same blind spot as the advisory printf and the
        // guide-rate warning.
        Log("[RETICLE] %ls  scale=%.2f rot=%.0f off=(%.3f,%.3f)\n",
            preview.ReticleLabel(), preview.ReticleScale(),
            preview.ReticleRotation(),
            preview.ReticleDX(), preview.ReticleDY());
    };
    window.SetReticleSizeHandler([&](int dir) {
        if (!preview.ReticleVisible()) return;
        preview.SetReticleScale(preview.ReticleScale() + dir * 0.03f);
        reticleState();
    });
    window.SetReticleRotateHandler([&](int dir) {
        if (!preview.ReticleVisible()) return;
        if (!preview.ReticleRotatable()) {
            // Said rather than silently ignored: a circle and three
            // concentric rings look identical rotated, so a user turning
            // the wheel would otherwise think rotation was broken.
            notifBar.NotifyInfo(L"This reticle shape has no orientation "
                                L"- try BOX or CROSS");
            return;
        }
        preview.RotateReticle(dir * 5.0f);
        reticleState();
    });
    window.SetReticleDragHandler([&](float dxPx, float dyPx) {
        if (!preview.ReticleVisible()) return;
        // Pixels to fractions of the preview. Using the preview size,
        // not the window size, or the reticle would lag the cursor by
        // the width of the control panel.
        const float pw = (float)window.PreviewWidth();
        const float ph = (float)window.PreviewHeight();
        if (pw < 1.0f || ph < 1.0f) return;
        preview.NudgeReticle(dxPx / pw, dyPx / ph);
    });
    window.SetReticleDragEndHandler([&]() { reticleState(); });

    auto doReticle = [&]() {
        // Phase 45: steps Off -> Crosshair -> Circle -> Rings -> Box -> Off.
        preview.ToggleReticle();
        // Phase 45: cycling back to off also clears any drag, size and
        // rotation. Without that a reticle nudged somewhere odd stays
        // odd for the rest of the session, with nothing obvious to press.
        if (!preview.ReticleVisible()) preview.ResetReticleTransform();
        toolbar.SetReticleShapeLabel(preview.ReticleLabel());
        Log("[RETICLE] %ls\n", preview.ReticleLabel());
        slog.System("Reticle: %s",
                    preview.ReticleVisible() ? "on" : "off");
    };
    auto doZoom     = [&]() { preview.CycleZoom(); controls.SetZoomLabel(preview.ZoomLabel()); };
    auto doZoomStep = [&](int dir) { preview.ZoomStep(dir); controls.SetZoomLabel(preview.ZoomLabel()); };
    auto doFullscreen = [&]() { window.ToggleFullscreen(); };

    // ── Phase 77: hand a finished recording to AutoStakkert ────
    // AS does multi-point alignment and drizzle well and is free;
    // nothing here would beat it. What was missing was the handoff.
    static raduk::core::AutoStakkertRunner stacker;
    {
        auto& rg = raduk::core::RigConfig::Get();
        if (!rg.autoStakkertPath.empty()) {
            // Review pass 2: this was an iterator-pair widening, which
            // promotes each BYTE to a wchar_t. Phase 83 fixed the same
            // mistake in the other direction, but that one only spoiled
            // a log line -- this is the path used to launch the program,
            // so a non-ASCII character anywhere in it produced a path
            // that cannot exist and a launch that silently never starts.
            // Worth noting given how long AutoStakkert has been refusing
            // to run: it is not the cause for an ASCII path, but it
            // would be an invisible one for any other.
            const std::string& p = rg.autoStakkertPath;
            int need = MultiByteToWideChar(CP_UTF8, 0, p.c_str(), -1,
                                           nullptr, 0);
            if (need > 0) {
                std::wstring w((size_t)need - 1, L'\0');
                MultiByteToWideChar(CP_UTF8, 0, p.c_str(), -1, &w[0], need);
                stacker.SetPath(w);
            }
        }
        stacker.SetLogger([](const std::string& s) {
            Log("[STACK] %s\n", s.c_str());
        });
        Log("[STACK] AutoStakkert %s\n",
            stacker.IsAvailable() ? "found" : "NOT found");
    }
    auto doStackFile = [&](const std::string& serPath) {
        if (serPath.empty()) {
            notifBar.NotifyInfo(L"No finished recording to stack yet");
            return;
        }
        if (!stacker.IsAvailable()) {
            notifBar.NotifyWarn(L"AutoStakkert not found - set "
                                L"AutoStakkertPath in rig.ini");
            return;
        }
        if (raduk::core::IsFitsCapture(serPath)) {
            const bool opened = stacker.OpenInteractive(toWide(serPath));
            Log("[STACK] FITS, %s in AutoStakkert's window: %s\n",
                opened ? "opened" : "COULD NOT open", serPath.c_str());
            if (opened) notifBar.NotifyInfo(L"FITS opened in AutoStakkert - "
                                            L"it stacks from its own window");
            else        notifBar.NotifyWarn(L"Could not start AutoStakkert");
            return;
        }
        if (stacker.IsRunning()) {
            notifBar.NotifyInfo(L"A stack is already running");
            return;
        }
        slog.System("Stacking %s", serPath.c_str());
        notifBar.NotifyInfo(L"Stacking in AutoStakkert...");
        // MultiByteToWideChar, not an iterator copy: a byte-for-byte widen
        // mangles any non-ASCII character in the path and the stack then
        // fails on a file that plainly exists.
        std::wstring serW;
        {
            int need = MultiByteToWideChar(CP_UTF8, 0, serPath.c_str(),
                                           -1, nullptr, 0);
            if (need > 0) {
                serW.resize(need - 1);
                MultiByteToWideChar(CP_UTF8, 0, serPath.c_str(), -1,
                                    &serW[0], need);
            }
        }
        stacker.StackAsync(serW,
            [&](raduk::core::StackResult r) {
                // Worker thread: log only, no UI calls from here.
                if (r.ok)
                    Log("[STACK] done: %d image(s) in %.0fs\n",
                        r.filesProduced, r.seconds);
                else
                    Log("[STACK] failed: %s\n", r.error.c_str());
            });
    };

    // ── Phase 98: one place a recording ends ───────────────────
    //
    // From the owner's report that the RECORD button stays depressed
    // after a frame-limited run. The button is fixed in ControlPanel
    // (nothing invalidated it), but investigating turned up the same
    // root cause doing a second kind of damage: the limit-triggered
    // stop was a bare `capturer.StopRecording()` and skipped the
    // bookkeeping the manual stop does. So after a frame-limited run
    // USB STAYED IN CAPTURE MODE, with the EAF and the mount still
    // throttled, until something else happened to stop a recording.
    //
    // Two call sites doing the same thing differently is how that
    // happens, so now there is one.
    // Phase 153.2: the stop lives in AppCore's RecordingController; the
    // USB manager, the session log, the bar and the preview are its hooks.
    {
        raduk::app::RecordingHooks h;
        h.usbCapturing = [&](bool on) { usbMgr.SetCapturing(on); };
        h.usbStatus = [&]() { return std::string(usbMgr.StatusString()); };
        h.session = [&](const std::string& t) { slog.System("%s", t.c_str()); };
        h.notify = [&](raduk::app::ToastLevel l, const std::string& u8) {
            wchar_t w[320];
            MultiByteToWideChar(CP_UTF8, 0, u8.c_str(), -1, w, 320);
            if (l == raduk::app::ToastLevel::Error)     notifBar.NotifyError(w);
            else if (l == raduk::app::ToastLevel::Warn) notifBar.NotifyWarn(w);
            else                                        notifBar.NotifyInfo(w);
        };
        h.resetDisplayFx = [&]() {
            // Phase 25: disable FX on recording start — capture raw frames
            if (preview.GetDisplayFX() != DisplayFX::Normal) {
                preview.SetDisplayFX(DisplayFX::Normal);
                controls.SetFXLabel(L"[FX] NORMAL");
                Log("[FX] Reset to NORMAL for capture\n");
            }
        };
        core.recCtl.SetHooks(std::move(h));
    }
    auto endRecording = [&](bool normal, const char* why) { core.recCtl.End(normal, why); };

    // Phase 108: how long this target has before rotation blurs it.
    auto workOutDerotWindow = [&](const std::string& frameType) {
        core.recCtl.ClearDerotWindow();
        if (frameType != "Light") return;
        std::string tgt = gotoPanel.CurrentTarget();
        if (tgt.empty())
            if (const auto* ap = profiles.Active()) tgt = ap->name;
        if (const auto* b = raduk::core::FindRotatingBody(tgt)) {
            const auto sz = raduk::sky::PlanetApparentSizeAt(
                b->name, raduk::sky::CurrentJD());
            if (sz.valid)
                core.recCtl.SetDerotWindow(raduk::core::DerotationWindowSec(
                    sz.discArcsec, b->periodSec,
                    raduk::core::RayleighArcsec(
                        raduk::core::RigConfig::Get().apertureMm)), b->name);
        }
    };

    std::vector<std::string> recordedDirs;   // phase 173: this session's capture folders
    // ── Record toggle — also notifies USB manager ──────────────
    auto doRecord = [&]() {
        // Phase 113: RECORD during a sequence stops the sequence, and the
        // next tick closes the file.
        if (autorun.Running() && !core.arCtl.Pressing()) {
            autorun.Abort("stopped with RECORD");
            return;
        }
        // Phase 162: and a Moon map run, the same way.
        if (moonMap.runner.Running() && !moonMap.Pressing()) {
            moonMap.Stop("stopped with RECORD");
            return;
        }
        if (capturer.IsRecording()) {
            endRecording(true, "operator");
        } else if (capturer.Flushing()) {
            // 2026-11-24: the last recording is still going to disk.
            notifBar.NotifyWarn(L"Still writing the last recording to disk: RECORD is back when FLUSHING ends");
        } else {
            CaptureConfig cfg = capturer.Config();
            cfg.filePrefix    = controls.GetFilePrefix();
            cfg.outputDir     = controls.GetOutputDir();
            // Phase 162: a section's recording is named for the section
            // and kept in the project's own folder, so the stitcher is
            // handed one folder. A hand recording after the map's GOTO
            // counts the same as a run's.
            moonRec.manual.clear();
            if (!moonRec.on && !moonRec.armed.empty() && moonMap.HasProject() &&
                moonMap.Active().Find(moonRec.armed)) {
                moonRec.manual = moonRec.armed;
                moonRec.prefix = raduk::app::MoonMapController::PrefixFor(moonRec.armed);
                moonRec.dir    = moonMap.CaptureDir(cfg.outputDir);
            }
            if (moonRec.on || !moonRec.manual.empty()) {
                cfg.filePrefix = moonRec.prefix;
                cfg.outputDir  = moonRec.dir;
            }
            cfg.frameType     = controls.GetFrameType();  // Phase 44
            cfg.format        = (CaptureFormat)controls.GetCaptureFormatIndex();
            cfg.limitFrames   = controls.GetLimitFrames();
            cfg.limitTimeSec  = controls.GetLimitTimeSec();
            cfg.limitType     = controls.GetLimitByFrames()
                                    ? LimitType::Frames : LimitType::Time;

            const auto& rig = raduk::core::RigConfig::Get();
            workOutDerotWindow(cfg.frameType);
            // Phase 113: a sequence always stops at the window. A run
            // past it is what a sequence exists to prevent.
            const bool stopAtWindow = rig.derotationStop || autorun.Running();
            cfg.derotationStopSec = stopAtWindow ? core.recCtl.DerotWindowSec() : 0.0;
            // 2026-11-24: when the window comes first, the limit the run
            // goes to and the one shown in OUTPUT become the window, so
            // the frame count and the countdown are what will happen.
            {
                const auto cap = raduk::core::CapForWindow(
                    cfg.limitType == LimitType::Frames, cfg.limitFrames, cfg.limitTimeSec,
                    cfg.derotationStopSec, capture.Stats().fps.load(), core.recCtl.DerotBody());
                if (cap.capped) {
                    ownLimit.active   = true;
                    ownLimit.byFrames = cfg.limitType == LimitType::Frames;
                    ownLimit.frames   = cfg.limitFrames;
                    ownLimit.sec      = cfg.limitTimeSec;
                    cfg.limitFrames   = cap.frames;
                    cfg.limitTimeSec  = cap.sec;
                    controls.SetCaptureLimit(ownLimit.byFrames, cap.frames, cap.sec);
                    Log("[DEROT] limit for this recording: %s\n", cap.why.c_str());
                }
            }
            cfg.winJuposNames     = rig.winJuposNames;
            // Phase 192.1: WinJUPOS-ready packaging, off unless rig.ini asks.
            cfg.nameConvention       = raduk::core::ParseNameConvention(rig.nameConvention);
            cfg.packageRename        = rig.packageRename;
            cfg.observerCode         = rig.observerCode;
            cfg.cacheStopPct         = rig.cacheStopPct;   // phase 210.0: Settings' value
            cfg.derotationAllowedSec = core.recCtl.DerotWindowSec();
            capturer.SetConfig(cfg);
            CreateDirectoryA(cfg.outputDir.c_str(), nullptr);
            // Phase 173: RUN DARKS reads every folder recorded to tonight.
            if (std::find(recordedDirs.begin(), recordedDirs.end(), cfg.outputDir) == recordedDirs.end())
                recordedDirs.push_back(cfg.outputDir);

            // roiBits, not 8.
            //
            // This said 8 outright, so every recording sized its write
            // buffer for an 8-bit frame whatever the camera was actually
            // sending. In 16-bit each frame is twice the slot size, every
            // Push is rejected as too large, the writer thread consumes
            // nothing, and the capture produces a 0-byte SER while the UI
            // reports it recording normally.
            //
            // roiBits is the variable that tracks what the camera gave
            // us rather than what was asked for -- which is the whole
            // reason it exists, and the format-change path on line ~2147
            // has always passed it. Only this one, the RECORD button,
            // did not.
            // Phase 157.0: a long exposure is not a silent camera.
            core.recCtl.SetExpectedFrameSec(
                cam.GetControlValue(ControlId::ExposureUs) / 1.0e6);
            restoreBeforeRecording();   // phase 157.0c
            // Phase 147: AVI holds 8-bit frames only. Say why nothing
            // started rather than leave RECORD looking dead.
            {
                const std::string no = raduk::core::CaptureFormatRefusal(cfg.format, roiBits);
                if (!no.empty()) {
                    Log("[REC] Not started: %s\n", no.c_str());
                    notifBar.NotifyError(raduk::core::ToWide(no));
                }
            }
            core.recCtl.Begin(roiWidth, roiHeight, roiBits, stopAtWindow);   // phase 153.2
            // 2026-11-22 (core/DiskBudget.h): this run against what its disk
            // has shown it can write. 1280x960 16-bit at 114 fps (280 MB/s)
            // went to a slower S:, filled the buffer and hung the app at the end.
            if (capturer.IsRecording()) {
                const std::string vol = raduk::core::VolumeOf(cfg.outputDir);
                char have[32] = {};
                if (!vol.empty())
                    GetPrivateProfileStringA("DiskSpeed", vol.substr(0, 1).c_str(), "", have, sizeof(have),
                                             raduk::core::RigConfig::PublicIniPath().c_str());
                const double frameBytes = (double)roiWidth * roiHeight * (roiBits == 16 ? 2.0 : 1.0);
                const auto dv = raduk::core::JudgeDiskRate(frameBytes, (double)capture.Stats().fps.load(),
                                                           atof(have), capturer.BufferBytes(), vol);
                Log("[DISK] this run %.0f MB/s; %s has shown %s MB/s%s\n", dv.needMBs,
                    vol.empty() ? "the output" : vol.c_str(), have[0] ? have : "(not yet measured)",
                    dv.warn ? " - TOO FAST for it" : "");
                if (dv.warn) {
                    Log("[DISK] %s\n", dv.text.c_str());
                    notifBar.NotifyWarn(raduk::core::ToWide(dv.text));
                }
            }
        }
        // Immediately sync the button visual — don't wait for the 500ms readout tick.
        // UpdateCaptureStatus sets m_status.recording and invalidates the owner-drawn
        // button; without this the button stays stale until the next readout fires.
        controls.ForceRecordButtonUpdate(capturer.IsRecording());
    };

    controls.SetZoomCycleCallback(doZoom);
    controls.SetFullscreenToggleCallback(doFullscreen);
    controls.SetRecordStartCallback(doRecord);

    // ── Phase 173: RUN DARKS ───────────────────────────────────
    // The owner, 2026-11-22: "at the end of the night I click run darks and
    // it runs my darks based on what is in the capture folders for the
    // night." Ctrl+Shift+D (or the palette's "darks"): the first press reads
    // tonight's observation records and shows the plan; the second, within a
    // minute and with the scope capped, records each set into a Darks folder
    // beside its lights. ESC stops it; the camera is put back either way.
    auto nightStartUnix = []() -> int64_t {
        // The night began at the local noon before now.
        std::time_t t = std::time(nullptr);
        std::tm lt{}; localtime_s(&lt, &t);
        if (lt.tm_hour < 12) { t -= 24 * 3600; localtime_s(&lt, &t); }
        lt.tm_hour = 12; lt.tm_min = 0; lt.tm_sec = 0;
        return (int64_t)std::mktime(&lt);
    };
    auto readRecordsIn = [](const std::string& dir, const std::string& lightsFolder,
                            std::vector<raduk::core::FoundRecord>& found) {
        WIN32_FIND_DATAA fd{};
        HANDLE h = FindFirstFileA((dir + "\\*_observation.txt").c_str(), &fd);
        if (h == INVALID_HANDLE_VALUE) return;
        do {
            FILE* f = fopen((dir + "\\" + fd.cFileName).c_str(), "rb");
            if (!f) continue;
            std::string text; char buf[4096]; size_t n;
            while ((n = fread(buf, 1, sizeof(buf), f)) > 0) text.append(buf, n);
            fclose(f);
            raduk::core::FoundRecord fr;
            if (raduk::core::ParseObservation(text, fr.rec)) { fr.folder = lightsFolder; found.push_back(fr); }
        } while (FindNextFileA(h, &fd));
        FindClose(h);
    };
    auto readNightRecords = [&](std::vector<std::string> dirs) {
        std::vector<raduk::core::FoundRecord> found;
        const std::string current = controls.GetOutputDir();
        if (!current.empty() && std::find(dirs.begin(), dirs.end(), current) == dirs.end())
            dirs.push_back(current);
        for (const auto& d : dirs) {
            readRecordsIn(d, d, found);                                                // the lights
            readRecordsIn(raduk::app::DarkRunController::DarksFolder(d), d, found);   // darks already taken
        }
        return found;
    };
    raduk::app::DarkRunHooks darkHooks;
    darkHooks.capture = [&] {
        raduk::app::DarkCameraState st;
        st.width = roiWidth; st.height = roiHeight; st.bitDepth = roiBits;
        st.exposureMs = cam.GetControlValue(ControlId::ExposureUs) / 1000.0;
        st.gain = (double)cam.GetControlValue(ControlId::Gain);
        st.aeEnabled = ae.IsEnabled(); st.aeAuto = ae.IsAuto();
        return st;
    };
    darkHooks.applyFormat = [&](int w, int h, int bits) {
        if (w == roiWidth && h == roiHeight && bits == roiBits) return true;
        return applyFormat(w, h, bits, roiStartX + roiWidth / 2, roiStartY + roiHeight / 2, "darks");
    };
    darkHooks.setExposure = [&](double ms) {
        cam.SetControlValue(ControlId::ExposureUs, (long)std::lround(ms * 1000.0));
    };
    darkHooks.setGain = [&](double g) {
        cam.SetControlValue(ControlId::Gain, (long)std::lround(g));
        controls.UpdateSlider(false, (int)std::lround(g));
    };
    darkHooks.setAeAuto = [&](bool on) {
        ae.SetEnabled(on);
        if (!on) { controls.SetAEState(0); controls.SetAEStatus(L"AE: off for the darks"); }
    };
    darkHooks.startDarkRecording = [&](const std::string& prefix, const std::string& folder, int frames) {
        if (capturer.IsRecording()) return false;
        CaptureConfig cfg = capturer.Config();
        cfg.filePrefix = prefix;
        cfg.outputDir = folder;
        cfg.frameType = "Dark";
        cfg.limitType = LimitType::Frames;
        cfg.limitFrames = frames;
        cfg.derotationStopSec = 0.0;
        capturer.SetConfig(cfg);
        CreateDirectoryA(folder.c_str(), nullptr);
        core.recCtl.Begin(roiWidth, roiHeight, roiBits, false);
        return capturer.IsRecording();
    };
    darkHooks.recording = [&] { return capturer.IsRecording(); };
    darkHooks.restore = [&](const raduk::app::DarkCameraState& st) {
        if (st.width > 0 && (st.width != roiWidth || st.height != roiHeight || st.bitDepth != roiBits))
            applyFormat(st.width, st.height, st.bitDepth, roiStartX + roiWidth / 2, roiStartY + roiHeight / 2, "darks done");
        cam.SetControlValue(ControlId::ExposureUs, (long)std::lround(st.exposureMs * 1000.0));
        cam.SetControlValue(ControlId::Gain, (long)std::lround(st.gain));
        controls.UpdateSlider(false, (int)std::lround(st.gain));
        ae.SetEnabled(st.aeEnabled);
        if (st.aeEnabled) ae.SetAuto(st.aeAuto);
        controls.SetAEState(!st.aeEnabled ? 0 : (st.aeAuto ? 2 : 1));
        // The lights' own settings come back for the next run.
        CaptureConfig cfg = capturer.Config();
        cfg.frameType = controls.GetFrameType();
        cfg.filePrefix = controls.GetFilePrefix();
        cfg.outputDir = controls.GetOutputDir();
        capturer.SetConfig(cfg);
    };
    darkHooks.log = [](const std::string& s) { Log("%s\n", s.c_str()); };
    static raduk::app::DarkRunController darkRun(darkHooks);
    auto darkNow = [] {
        return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
    };
    auto runDarks = [&]() {
        if (darkRun.Running()) { notifBar.NotifyInfo(L"RUN DARKS is running - ESC stops it"); return; }
        if (darkRun.Armed()) {
            if (capturer.IsRecording()) { notifBar.NotifyWarn(L"RUN DARKS: stop the recording first"); return; }
            if (darkRun.Confirm(darkNow())) notifBar.NotifyInfo(L"RUN DARKS: running - keep the scope capped");
            else notifBar.NotifyWarn(L"RUN DARKS did not start - see the log ([DARKS])");
            return;
        }
        const auto plan = raduk::core::PlanDarks(readNightRecords(recordedDirs), nightStartUnix());
        const int frames = (int)GetPrivateProfileIntA("Rig", "DarkFrames", 200,
                                                      raduk::core::RigConfig::PublicIniPath().c_str());
        const double fps = (std::max)(1.0, (double)capture.Stats().fps.load());
        const std::string text = darkRun.Arm(plan, frames > 0 ? frames : 200, fps, darkNow());
        if (plan.lightsUnusable > 0)
            Log("[DARKS] %d light record(s) had no exposure, gain or frame size and were left out\n", plan.lightsUnusable);
        if (darkRun.Armed()) notifBar.NotifyWarn(raduk::core::ToWide(text));
        else notifBar.NotifyInfo(raduk::core::ToWide(text));
    };
    window.SetDarksHandler(runDarks);

    // ── Phase 146.4: THROUGHPUT TEST (Ctrl+Shift+T, press twice) ──
    // 146.2's indoor procedure, planned from the attached camera and run
    // like RUN DARKS; each run's drop ledger becomes a QUALIFICATION.md
    // row in data\qualification_throughput.md, for the owner to copy in.
    raduk::app::ThroughputHooks tputHooks;
    tputHooks.capture = [&] {
        raduk::app::ThroughputCameraState st;
        st.width = roiWidth; st.height = roiHeight; st.bitDepth = roiBits;
        st.exposureMs = cam.GetControlValue(ControlId::ExposureUs) / 1000.0;
        st.aeEnabled = ae.IsEnabled(); st.aeAuto = ae.IsAuto();
        st.highSpeed = cam.GetControlValue(ControlId::HighSpeedMode) != 0;
        st.usbBandwidth = (int)cam.GetControlValue(ControlId::UsbBandwidth);
        return st;
    };
    tputHooks.applyFormat = [&](int w, int h, int bits) {
        if (w == roiWidth && h == roiHeight && bits == roiBits) return true;
        return applyFormat(w, h, bits, roiStartX + roiWidth / 2, roiStartY + roiHeight / 2, "throughput test");
    };
    tputHooks.setExposure = [&](double ms) {
        cam.SetControlValue(ControlId::ExposureUs, (long)std::lround(ms * 1000.0));
    };
    tputHooks.setAeAuto = [&](bool on) {
        ae.SetEnabled(on);
        if (!on) { controls.SetAEState(0); controls.SetAEStatus(L"AE: off for the throughput test"); }
    };
    tputHooks.setHighSpeed = [&](bool on) { cam.SetControlValue(ControlId::HighSpeedMode, on ? 1 : 0); };
    tputHooks.setUsbMax = [&]() -> int {
        ControlRange r;
        if (!cam.GetControlRange(ControlId::UsbBandwidth, r) || !r.writable) return 0;
        cam.SetControlValue(ControlId::UsbBandwidth, r.max);
        return (int)cam.GetControlValue(ControlId::UsbBandwidth);
    };
    tputHooks.startRecording = [&](const std::string& prefix, double seconds) {
        if (capturer.IsRecording()) return false;
        CaptureConfig cfg = capturer.Config();
        cfg.filePrefix = prefix;
        cfg.frameType = "Throughput";
        cfg.limitType = LimitType::Frames;
        // A frame count no run at 0.1 ms reaches in its seconds: the
        // controller stops the run on time.
        cfg.limitFrames = (int)(std::min)(2000000.0, seconds * 2000.0);
        cfg.derotationStopSec = 0.0;
        capturer.SetConfig(cfg);
        core.recCtl.Begin(roiWidth, roiHeight, roiBits, false);
        return capturer.IsRecording();
    };
    tputHooks.recording = [&] { return capturer.IsRecording(); };
    tputHooks.stopRecording = [&] { if (capturer.IsRecording()) endRecording(true, "throughput test run ended"); };
    tputHooks.lastReport = [&](std::string& file) {
        const std::string path = capturer.LastFilePath();
        const size_t slash = path.find_last_of("\\/");
        file = slash == std::string::npos ? path : path.substr(slash + 1);
        return capturer.LastDropReport();
    };
    tputHooks.dateLocal = [] {
        const std::time_t t = std::time(nullptr);
        std::tm lt{};
        localtime_s(&lt, &t);
        char b[32];
        std::strftime(b, sizeof(b), "%Y-%m-%d %H:%M", &lt);
        return std::string(b);
    };
    tputHooks.writeRow = [](const std::string& row) {
        const std::string path = raduk::core::Paths::Data() + "\\qualification_throughput.md";
        const bool fresh = !std::filesystem::exists(path);
        std::ofstream f(path, std::ios::app);
        if (fresh)
            f << "# Throughput self-test rows (phase 146.4)\n\n"
                 "Rows in the shape of docs/QUALIFICATION.md section 2.1. Set Config (H1 is this rig today) "
                 "and copy them in. Measured by the app; nothing here is from a spec sheet.\n\n"
                 "| Date | Config | Target | Frame | Exposure | Frames | Duration | Sustained rate | MB/s | "
                 "Dropped (SDK, buffer) | Timestamp gaps | Limited by | Source |\n"
                 "|---|---|---|---|---|---|---|---|---|---|---|---|---|\n";
        f << row << "\n";
    };
    tputHooks.restore = [&](const raduk::app::ThroughputCameraState& st) {
        if (st.width > 0 && (st.width != roiWidth || st.height != roiHeight || st.bitDepth != roiBits))
            applyFormat(st.width, st.height, st.bitDepth, roiStartX + roiWidth / 2, roiStartY + roiHeight / 2, "throughput test done");
        cam.SetControlValue(ControlId::ExposureUs, (long)std::lround(st.exposureMs * 1000.0));
        cam.SetControlValue(ControlId::HighSpeedMode, st.highSpeed ? 1 : 0);
        if (st.usbBandwidth > 0) cam.SetControlValue(ControlId::UsbBandwidth, st.usbBandwidth);
        ae.SetEnabled(st.aeEnabled);
        if (st.aeEnabled) ae.SetAuto(st.aeAuto);
        controls.SetAEState(!st.aeEnabled ? 0 : (st.aeAuto ? 2 : 1));
        CaptureConfig cfg = capturer.Config();
        cfg.frameType = controls.GetFrameType();
        cfg.filePrefix = controls.GetFilePrefix();
        capturer.SetConfig(cfg);
    };
    tputHooks.log = [](const std::string& s) { Log("%s\n", s.c_str()); };
    static raduk::app::ThroughputTestController tputTest(tputHooks);
    auto runThroughputTest = [&]() {
        if (tputTest.Running()) { notifBar.NotifyInfo(L"THROUGHPUT TEST is running - ESC stops it"); return; }
        if (darkRun.Running()) { notifBar.NotifyWarn(L"THROUGHPUT TEST: RUN DARKS is running"); return; }
        if (tputTest.Armed()) {
            if (capturer.IsRecording()) { notifBar.NotifyWarn(L"THROUGHPUT TEST: stop the recording first"); return; }
            if (tputTest.Confirm(darkNow())) notifBar.NotifyInfo(L"THROUGHPUT TEST: running - keep the camera capped");
            else notifBar.NotifyWarn(L"THROUGHPUT TEST did not start - see the log ([THROUGHPUT])");
            return;
        }
        const raduk::core::CameraInfo ci = cam.Describe();
        raduk::core::ThroughputPlanInput in;
        in.maxWidth = ci.maxWidth; in.maxHeight = ci.maxHeight;
        in.supports16 = ci.bitDepth > 8;
        const int secs = (int)GetPrivateProfileIntA("Rig", "ThroughputTestSec", 60,
                                                    raduk::core::RigConfig::PublicIniPath().c_str());
        in.seconds = secs > 0 ? secs : 60;
        const std::string text = tputTest.Arm(raduk::core::PlanThroughputTest(in), darkNow());
        if (tputTest.Armed()) notifBar.NotifyWarn(raduk::core::ToWide(text));
        else notifBar.NotifyInfo(raduk::core::ToWide(text));
    };
    window.SetThroughputHandler(runThroughputTest);

    // Phase 186.1: retro-record. rig.ini RetroSeconds > 0 keeps the last
    // seconds of every frame in RAM (sized in the render loop, below, from
    // RetroRamPercent of the RAM free); Ctrl+Shift+K saves them to a SER
    // named <target>_retro_<time>.ser in the captures folder, on a thread
    // of its own. While it saves, the ring holds still (no copy of several
    // GB): frames arriving meanwhile are not kept, and recording is not
    // touched at all.
    // Phase 186.1b: the save keeps phase 135's disk rules and writes an
    // observation record marked `capture = retro` (core/RetroSave.h), then
    // reads its own SER back through the drop audit and logs the result.
    static struct { int w = 0, h = 0, bits = 8; bool bayer = false; } retroFmt;
    static std::atomic<int> retroResult{0};          // 1 saved, -1 failed or in part
    static std::string retroResultText;
    static std::string retroAuditText;
    static std::mutex retroResultMx;
    // The rig's record, filled the way a recording's is (set below, once
    // the observation source exists).
    std::function<void(raduk::core::ObservationRecord&)> retroObsSource;
    auto saveRetro = [&]() {
        if (!g_retroOn.load() || g_retro.Count() == 0) {
            notifBar.NotifyInfo(raduk::core::RigConfig::Get().retroSeconds > 0
                ? L"RETRO: nothing kept yet - the camera has to be running"
                : L"RETRO: off - set RetroSeconds in rig.ini (for example 60) to keep the last seconds");
            return;
        }
        if (g_retroSaving.exchange(true)) { notifBar.NotifyInfo(L"RETRO: still saving the last one"); return; }
        auto view = g_retro.Freeze(0.0, 0.0);
        const int64_t unixAtFreeze = (int64_t)std::time(nullptr);
        const size_t bytes = g_retro.FrameBytes();
        const TargetProfile* rap = profiles.Active();
        std::string tgt = CurrentTargetName(gotoPanel.CurrentTarget(),
                                            rap ? rap->name : std::string(),
                                            gotoPanel.PlanetAtMount());
        for (char& c : tgt) if (!(isalnum((unsigned char)c) || c == '-')) c = '_';
        if (tgt.empty()) tgt = "Capture";
        SYSTEMTIME st; GetLocalTime(&st);
        char nm[96];
        snprintf(nm, sizeof nm, "%s_retro_%04d%02d%02d_%02d%02d%02d.ser", tgt.c_str(),
                 st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
        std::string dir = controls.GetOutputDir();
        if (dir.empty()) dir = raduk::core::Paths::Captures();
        CreateDirectoryA(dir.c_str(), nullptr);
        const std::string path = dir + "\\" + nm;
        raduk::core::RetroSaveRequest rq;
        rq.path = path;
        rq.width = retroFmt.w; rq.height = retroFmt.h; rq.bitDepth = retroFmt.bits; rq.bayer = retroFmt.bayer;
        rq.frameBytes = bytes;
        rq.record.frameType = "Light";
        if (retroObsSource) retroObsSource(rq.record);
        rq.unixAtFreeze = unixAtFreeze;
        rq.stampAtFreeze = view.empty() ? 0.0 : view.back().timestamp;
        Log("[RETRO] saving %zu frames (%.1f s) to %s\n", view.size(),
            view.size() > 1 ? view.back().timestamp - view.front().timestamp : 0.0, path.c_str());
        notifBar.NotifyInfo(L"RETRO: saving the last seconds...");
        const bool spawned = workers.Spawn([view = std::move(view), rq = std::move(rq), dir]() {   // debt C4: joined at close
            raduk::core::NameThisThread(L"Raduk retro save");   // phase 135.5
            struct SerSink : raduk::core::RetroSink {
                raduk::core::SERWriter w;
                bool Open(const std::string& p, int wd, int ht, int bits, bool bayer) override {
                    return w.Open(p, wd, ht, bits, bayer);
                }
                bool Write(const uint8_t* d, size_t n, uint64_t us) override { return w.WriteFrame(d, n, us); }
                bool Close() override { return w.IsOpen() ? w.Close() : false; }
            } sink;
            raduk::core::RetroSaveEnv env;
            env.freeBytes = [dir]() -> uint64_t {   // phase 135.1: the volume, as the writer asks it
                ULARGE_INTEGER avail{};
                if (!GetDiskFreeSpaceExA((dir + "\\").c_str(), &avail, nullptr, nullptr)) return UINT64_MAX;
                return avail.QuadPart;
            };
            const auto t0 = std::chrono::steady_clock::now();
            env.nowSec = [t0]() {
                return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
            };
            env.removeFile = [](const std::string& p) { return DeleteFileA(p.c_str()) != 0; };
            env.writeText = [](const std::string& p, const std::string& t) { return raduk::core::AtomicWriteText(p, t); };
            const raduk::core::RetroSaveResult res = raduk::core::SaveRetroWindow(view, rq, sink, env);
            g_retro.Thaw();
            {
                std::lock_guard<std::mutex> lk(retroResultMx);
                retroResultText = raduk::core::RetroSaveSummary(res, rq.path);
                if (res.framesWritten > 0) {
                    retroResultText += res.recordWritten ? "; record " + res.recordPath + " (capture = retro)"
                                                         : std::string("; no observation record");
                    retroAuditText = res.audit.ok
                        ? raduk::core::DropLine(res.audit.report, res.audit.camera)
                        : "cannot audit: " + res.audit.error;
                } else {
                    retroAuditText.clear();
                }
            }
            retroResult.store(res.ok ? 1 : -1);
            g_retroSaving.store(false);
        });
        if (!spawned) {   // the app is closing: nothing saved, the ring let go
            g_retro.Thaw();
            g_retroSaving.store(false);
            Log("[RETRO] not saved: the app is closing\n");
        }
    };
    window.SetRetroHandler(saveRetro);

    // Auto-stack hangs off the recording COMPLETING, not off the button.
    // A planned capture ends by reaching its frame limit inside
    // SubmitFrame, so a button hook would almost never fire. 'normal' is
    // false for an emergency stop or an ROI change, and neither should
    // launch minutes of CPU work.
    // Phase 156.2b: the sky run's recordings, as their completions arrive
    // (on the writer's thread, hence the lock). While the run is active
    // its recordings are never auto-stacked: minutes of CPU mid-run.
    struct SkyRec { std::mutex mx; int seq = 0; bool normal = false; std::string path;
                    std::atomic<bool> active{false}; double until = 0; };
    SkyRec skyRec;
    capturer.SetOnComplete([&](const std::string& path, bool normal) {
        { std::lock_guard<std::mutex> lk(skyRec.mx); skyRec.seq++; skyRec.normal = normal; skyRec.path = path; }
        // Phase 153.2: the decision is the controller's; Autorun and
        // AutoStakkert act on it here.
        const auto c = core.recCtl.Complete(path, normal,
                                            raduk::core::RigConfig::Get().autoStackOnStop,
                                            autorun.Running() || moonMap.runner.Running() || skyRec.active.load() ||
                                                darkRun.Running(),   // phase 173: never stack darks
                                            raduk::core::IsFitsCapture(path));
        // Phase 113: anything but a normal end stops a sequence, whoever
        // did it: Escape, a format change, the hardware going away.
        if (c.abortAutorun) autorun.Abort("a recording was stopped from outside");
        if (c.abortAutorun) moonMap.Stop("a recording was stopped from outside");   // phase 162
        // Phase 162: a hand recording of a section, credited from the
        // readout tick, on the UI thread.
        if (!moonRec.manual.empty()) {
            moonRec.donePending = true;
            moonRec.doneNormal  = normal;
            moonRec.donePath    = path;
        }
        // Phase 162h: a recording on the Moon goes on the map by where it was.
        {
            std::lock_guard<std::mutex> lk(moonFp.mx);
            if (moonFp.have) {
                moonFp.have = false;
                moonFp.donePending = true;
                moonFp.doneNormal  = normal;
                moonFp.donePath    = path;
            }
        }
        core.arCtl.SetLastPath(path);
        if (c.fitsNotice)
            notifBar.NotifyInfo(L"Auto-stack is SER only - press [STACK] "
                                L"to open this FITS in AutoStakkert");
        if (c.stack) doStackFile(path);
    });

    // ── Phase 48: what goes into the observation record ──────
    //
    // Everything here is read from the live rig, not from the panels:
    // the sliders write straight to the camera, so the camera is the
    // only place the settings in force are certain to be. A value that
    // cannot be read is left unknown and the record omits it -- it is
    // never filled with a plausible guess.
    // What the telescope is on, one answer for every place that says it:
    // the object panel, the share caption, the observation record, the
    // file name, the session summary and the assistant. Before
    // 2026-11-08 the record took the GoTo target alone, the file name
    // and the summary the profile, so the panel could say Uranus while
    // the files said Saturn.
    auto targetNow = [&]() -> std::string {
        const TargetProfile* ap = profiles.Active();
        return CurrentTargetName(gotoPanel.CurrentTarget(),
                                 ap ? ap->name : std::string(),
                                 gotoPanel.PlanetAtMount());
    };

    // The target as the FILES give it: the files, the observation record
    // and the session summary must agree with each other. A name only
    // carried over from an earlier session (rig.ini LastTarget) is good
    // enough for the panel after a restart, but not to file a run under:
    // the startup profile is always Jupiter, so a Jupiter night with no
    // GoTo would be filed as yesterday's planet. Then an object's own
    // profile is the better word; a generic one (Planet Focus) has
    // nothing to say, and the carried-over name is all there is.
    auto outputTarget = [&]() -> std::string {
        const std::string t = targetNow();
        if (g_targetChosenThisSession) return t;
        const TargetProfile* ap = profiles.Active();
        if (ap && !raduk::core::IsGenericProfileName(ap->name)) return ap->name;
        return t;
    };

    // Each run is named for its target (TargetNaming.h has the rule),
    // and a run on another object's profile is called out, since its
    // settings are that object's.
    capturer.SetPrefixSource([&](const std::string& configured) -> std::string {
        const TargetProfile* ap = profiles.Active();
        const std::string pname = ap ? ap->name : std::string();
        const std::string pdef  = ap ? (ap->filePrefix.empty() ? ap->name : ap->filePrefix)
                                     : std::string();
        const std::string target = outputTarget();
        const std::string shown  = targetNow();
        if (!g_targetChosenThisSession && !shown.empty() &&
            !raduk::core::SameNameIgnoreCase(shown, pname) &&
            !raduk::core::IsGenericProfileName(pname)) {
            // The panel says last session's target; the run is filed
            // under the profile. Say which, so it can be put right.
            Log("[CAPTURE] Filed as %s; the last target was %s (no GoTo or profile pick yet)\n",
                pname.c_str(), shown.c_str());
            notifBar.NotifyWarn(L"Filed as " + raduk::core::ToWide(pname) +
                                L": GoTo or pick the profile if this is " +
                                raduk::core::ToWide(shown));
        }
        const raduk::core::RecordingName n =
            raduk::core::NameRecording(configured, pname, pdef, target);
        if (n.renamed)
            Log("[CAPTURE] Named for the target: %s (profile %s)\n",
                n.prefix.c_str(), pname.c_str());
        if (n.settingsMismatch) {
            Log("[CAPTURE] Recording %s on the %s profile\n", target.c_str(), pname.c_str());
            slog.Capture("Recording %s on the %s profile", target.c_str(), pname.c_str());
            notifBar.NotifyWarn(L"Recording " + raduk::core::ToWide(target) + L" on the " +
                                raduk::core::ToWide(pname) + L" profile's settings");
        }
        return n.prefix;
    });

    // Phase 143: the clock check behind the next recording, when there is
    // one (set by the mutual-event recording, cleared after each start).
    struct { int confirmed = -1; double offsetMs = 0; } nextRecClock;
    // 2026-12-11: and behind every other recording. Before this only a
    // mutual-event recording was checked, so every other run's record and
    // submission line said "not checked" however good the PC clock was.
    // The app checks at start and every half hour (net/Sntp.h); a run
    // carries the latest result while it is under 45 minutes old.
    raduk::net::ClockCheck sessionClock;
    std::mutex sessionClockMutex;
    raduk::net::sntp::LastCheck sessionClockLast;   // under sessionClockMutex
    bool sessionClockOut = false;                    // a check started and not yet taken
    auto sessionClockDue = std::chrono::steady_clock::now();
    // Phase 144.1: what is on Jupiter's disc now, as words. Set once the
    // Red Spot model and the Horizons cache exist, further down.
    std::function<std::string()> jupiterDiscNow;
    // Phase 146.0: the SDK's cumulative dropped-frame count, so each run
    // is charged its own share in the drop ledger.
    capturer.SetSdkDropSource([&]() { return capture.Stats().droppedFrames.load(); });
    // Phase 186.1b: one filler for a recording's record and a retro save's.
    // A retro save leaves the next recording's clock check and the Moon
    // map's pending footprint alone: they belong to the next recording.
    auto fillObservation = [&](raduk::core::ObservationRecord& r, bool retro) {
        r.appVersion = RADUK_VERSION_A;
        r.filter = RigConfig::Get().filterName;
        {   // 2026-12-14: the optics this run was recorded with.
            const auto t = RigConfig::Get().Train();
            r.train = t.trainKey;
            r.focalLengthMm = t.EffectiveFocalMm();
            r.focalSource = t.FocalSourceWord();
        }
        r.clockConfirmed = retro ? -1 : nextRecClock.confirmed;
        if (r.clockConfirmed >= 0) {
            r.clockOffsetMs = nextRecClock.offsetMs;
        } else {
            raduk::net::sntp::LastCheck last;
            { std::lock_guard<std::mutex> lk(sessionClockMutex); last = sessionClockLast; }
            double off = 0;
            r.clockConfirmed = raduk::net::sntp::StampFor(last, raduk::net::PcClockUnixNow(),
                                                         raduk::net::sntp::kSessionCheckMaxAgeSec, off);
            if (r.clockConfirmed >= 0) r.clockOffsetMs = off;
        }
        if (!retro) nextRecClock.confirmed = -1;
        r.target = outputTarget();
        if (const TargetProfile* ap = profiles.Active()) r.profile = ap->name;
        // Phase 146.0: the camera's own name, so each camera keeps its own
        // drop figures (phase 149, rule 1: never a model name in code).
        if (cam.IsOpen()) r.camera = cam.Describe().name;
        {
            std::string t = r.target;
            for (auto& ch : t) ch = (char)tolower((unsigned char)ch);
            if (jupiterDiscNow && t.find("jupiter") != std::string::npos) r.jupiterDisc = jupiterDiscNow();
        }
        if (cam.IsOpen()) {
            r.exposureMs = cam.GetControlValue(ControlId::ExposureUs) / 1000.0;
            r.gain       = (double)cam.GetControlValue(ControlId::Gain);
            // Phase 112: the rest of what shapes the pixels. Only what
            // the camera lists, so a control it does not have is
            // omitted rather than recorded as 0.
            ControlRange caps;
            if (cam.GetControlRange(ControlId::Gamma, caps))
                r.gamma = (double)cam.GetControlValue(ControlId::Gamma);
            if (cam.GetControlRange(ControlId::WhiteBalanceRed, caps))
                r.wbRed = (double)cam.GetControlValue(ControlId::WhiteBalanceRed);
            if (cam.GetControlRange(ControlId::WhiteBalanceBlue, caps))
                r.wbBlue = (double)cam.GetControlValue(ControlId::WhiteBalanceBlue);
            r.usbBandwidth = (double)cam.GetControlValue(ControlId::UsbBandwidth);
            r.highSpeed = cam.GetControlValue(ControlId::HighSpeedMode) != 0 ? 1 : 0;
            r.aeMode = ae.IsEnabled() ? (ae.IsAuto() ? "auto" : "advisory") : "off";
            int w = 0, h = 0, bin = 0; ImageType it{};
            if (cam.GetRegion(w, h, bin, it)) r.bin = bin;
            int sx = -1, sy = -1;
            if (cam.GetStartPos(sx, sy)) { r.roiX = sx; r.roiY = sy; }
            const CameraInfo ci = cam.Describe();
            r.colour = BayerName(ci.bayer);
            if (ci.pixelSizeUm > 0.0) r.pixelUm = ci.pixelSizeUm;
        }
        if (focuser.IsOpen()) {
            r.focuserPos   = focuser.GetPosition();
            const float tc = focuser.GetTemperature();
            // The EAF reports -273 when it has no sensor reading.
            if (tc > -100.0f) r.focuserTempC = tc;
        }
        if (mount && mount->IsConnected()) {
            double ra = 0, dec = 0, alt = 0, az = 0;
            if (mount->GetRADec(ra, dec)) { r.raHours = ra; r.decDeg = dec; }
            if (mount->GetAltAz(alt, az)) { r.altDeg = alt; r.azDeg = az; }
        }
        // Phase 162h: a Light frame with any of the Moon in it says which
        // part, so a map can be put back together from the files. It is
        // the mount's own position, and the record says so.
        {
            std::lock_guard<std::mutex> lk(moonFp.mx);
            if (!retro) {
                moonFp.have = false;
                moonFp.donePending = false;
            }
            if (moonFootprintNow && r.frameType == "Light" &&
                raduk::core::ObsKnown(r.raHours) && raduk::core::ObsKnown(r.decDeg)) {
                int fw = roiWidth, fh = roiHeight, bin = 1;
                if (cam.IsOpen()) {
                    int w = 0, h = 0, b = 0; ImageType it{};
                    if (cam.GetRegion(w, h, b, it) && w > 0 && h > 0) { fw = w; fh = h; bin = b > 0 ? b : 1; }
                }
                raduk::sky::LunarFootprint f = moonFootprintNow(r.raHours, r.decDeg, fw, fh, bin);
                if (f.valid && (f.onDisc || f.limbPoints < raduk::sky::LUNAR_FOOTPRINT_POINTS)) {
                    f.section = moonRec.on ? moonMap.CurrentSection() : moonRec.manual;
                    if (const auto* s = moonMap.Active().Find(f.section)) {
                        f.aimLatDeg = s->latDeg;
                        f.aimLonDeg = s->lonDeg;
                    } else {
                        f.section.clear();
                    }
                    r.moonFootprint = raduk::sky::FootprintLines(f);
                    if (!retro) {
                        moonFp.fp = f;
                        moonFp.have = true;
                    }
                    Log("[MOONMAP] this %s is at %s\n", retro ? "retro save" : "recording",
                        raduk::sky::DescribeFootprint(f).c_str());
                }
            }
        }
        // Only while the tracker is running: with it off, the last
        // centroid is from whatever it last looked at, possibly
        // another target, and a framing recall would chase it.
        if (tracker.Stage() != raduk::core::AcquisitionStage::Off &&
            tracker.LastCentroidValid()) {
            r.targetXPx = tracker.LastCentroidX();
            r.targetYPx = tracker.LastCentroidY();
        }
        const auto& rigc = raduk::core::RigConfig::Get();
        if (rigc.SiteIsSet()) {
            r.siteLatDeg = rigc.siteLatDeg;
            r.siteLonDeg = rigc.siteLonDeg;
        }
        // Phase 189.1: the tube's thermal state as the run starts, so the
        // forecast can be checked later against when the runs sharpened.
        {
            const auto th = tempWindow.Thermal();
            if (th.state != raduk::core::thermalfeed::State::NoFocuser) {
                r.thermal = raduk::core::thermalfeed::StateKey(th.state);
                if (th.v.fitted) {
                    r.mirrorMinusAirC = th.v.mirrorDeltaC;
                    r.tubeTauMin = th.v.tauMin;
                }
                const double readyIn = th.ReadyInMin();
                if (readyIn >= 0) r.thermalReadyMin = readyIn;
            }
        }
        // The sky at the start of the run (phase 165.2: from whichever
        // source WeatherSource picks) -- only when the reading is fresh,
        // and only the fields it gave; the rest stay unknown.
        {
            const int64_t nowU = (int64_t)std::time(nullptr);
            const wx::SiteWeather w = weatherNow(nowU);
            if (w.fresh) {
                r.wxSource = w.source;
                r.wxAgeMin = (nowU - w.fetchedUnix) / 60.0;
                if (w.cloudPct)    r.cloudPct    = *w.cloudPct;
                if (w.tempC)       r.airTempC    = *w.tempC;
                if (w.humidityPct) r.humidityPct = *w.humidityPct;
                if (w.windMs)      r.windMs      = *w.windMs;
                if (w.gustMs)      r.gustMs      = *w.gustMs;
                if (w.dewPointC)   r.dewPointC   = *w.dewPointC;
                if (auto st = w.StationHpa(rigc.siteElevationM)) r.pressureHpa = *st;
                if (w.imagingScore >= 0) r.imagingScore = w.imagingScore;
                r.wxVerdict = w.verdict;
            }
        }
    };
    capturer.SetObservationSource([&](raduk::core::ObservationRecord& r) { fillObservation(r, false); });
    retroObsSource = [&](raduk::core::ObservationRecord& r) { fillObservation(r, true); };

    // 2026-11-15: is it in focus? Judged against the live sharpness just
    // after the last good autofocus on this target (core/FocusVerdict.h).
    raduk::core::FocusReference focusRef;
    std::string focusRefTarget;   // the profile the reference belongs to

    // ── Phase 9: Autofocus ────────────────────────────────────
    // Completion callback — fires from scan thread, no Win32 UI calls here
    // Phase 153.1: autofocus's wiring is AppCore's AutofocusController;
    // the panel and the session log are its hooks.
    // Phase 156.2b: each autofocus result, numbered, for the sky run.
    std::atomic<int> skyAfSeq{0};
    std::atomic<bool> skyAfOk{false};
    std::atomic<int>  collimateAfPos{0};   // phase 187.1: the last good sweep's best position
    {
        raduk::app::AutofocusHooks h;
        h.running = [&](bool r) { controls.SetAutofocusRunning(r); };
        h.status = [&](const std::string& u8) {
            wchar_t w[320];
            MultiByteToWideChar(CP_UTF8, 0, u8.c_str(), -1, w, 320);
            controls.SetAutofocusStatus(w);
        };
        h.showAutoExposure = [&]() {
            controls.ShowCameraSection();
            controls.SetAEState(2);
            controls.SetAEStatus(L"AE: auto");
        };
        // 2026-12-12 (the owner): exposure dialled in first, not refined.
        // The target's standard exposure and gain go on the camera and
        // the sliders; AE's hands are off until focus ends.
        h.focusExposure = [&](std::string& said) -> bool {
            const auto& rig = raduk::core::RigConfig::Get();
            if (rig.autofocusExposure == "auto") { said = "AutofocusExposure=auto"; return false; }
            const TargetProfile* p = profiles.Active();
            if (!p) { said = "no target profile loaded"; return false; }
            const auto fp = raduk::profiles::FocusPresetFor(p->name, p->targetType, rig.focusPresets);
            if (!fp.note.empty()) Log("[AF] focus preset for %s: %s\n", p->name.c_str(), fp.note.c_str());
            if (!fp.known) { said = p->name + " has no standard exposure"; return false; }
            cam.SetGain(fp.gain);
            cam.SetExposure(fp.exposureMs);
            controls.UpdateSlider(false, fp.gain);
            controls.UpdateSlider(true, (int)(fp.exposureMs * 1000.0));
            controls.ShowCameraSection();
            controls.SetAEState(1);
            controls.SetAEStatus(L"AE: held for autofocus");
            char b[240];
            std::snprintf(b, sizeof(b), "%s %.3g ms, gain %d (%s)", p->name.c_str(), fp.exposureMs, fp.gain,
                          fp.basis.c_str());
            said = b;
            return true;
        };
        // 2026-12-19: the owner's exposure and gain, saved at the press and
        // put back when a run at the standard ends; and the standard's fit.
        h.readExposure = [&](double& ms, int& gain) -> bool {
            if (!cam.IsOpen()) return false;
            ms   = cam.GetControlValue(ControlId::ExposureUs) / 1000.0;
            gain = (int)cam.GetControlValue(ControlId::Gain);
            return ms > 0.0;
        };
        h.setExposure = [&](double ms, int gain) {
            if (!cam.IsOpen()) return;
            cam.SetGain(gain);
            cam.SetExposure(ms);
            controls.UpdateSlider(false, gain);
            controls.UpdateSlider(true, (int)(ms * 1000.0));
        };
        h.showAeState = [&](int st) {
            controls.SetAEState(st);
            controls.SetAEStatus(st == 2 ? L"AE: auto" : st == 1 ? L"AE: advisory" : L"AE: off");
        };
        h.session = [&](const std::string& t) { slog.Focuser("%s", t.c_str()); };
        h.failed  = [&]() { core.arCtl.NoteFocusFailed(); skyAfOk = false; ++skyAfSeq; };
        // 2026-11-24: every sweep's ending, judged against the RUNS baseline.
        h.outcome = [&](bool ok, int pos) {
            core.arCtl.NoteFocusResult(ok, pos);
            if (ok && pos > 0) collimateAfPos = pos;   // phase 187.1: COLLIMATE defocuses from here
        };
        h.succeeded = [&]() {
            skyAfOk = true; ++skyAfSeq;   // phase 156.2b: the sky run reads each sweep's result
            // Phase 167.5 (2026-11-22): a sweep that kept its fit after the
            // sky changed is no reference. Armed from it, the readout called
            // a focused Saturn "OUT 28% of AF". Keep the reference there was.
            if (autofocus.Diagnostics().skyChanged) {
                Log("[FOCUS] autofocus kept a fit after the sky changed: the focus reference "
                    "is left as it was\n");
                return;
            }
            focusRef.ArmAfterAutofocus();
            Log("[FOCUS] autofocus succeeded: the next %d readings are the reference\n",
                raduk::core::FocusReference::kRefSamples);
        };
        // Phase 161.3: a calibration run's figures. The optics come from
        // rig.ini; the block is appended to focus_calibration.ini in the
        // data root and never rewritten, because the figures move with
        // altitude and temperature and the history is the point.
        h.calibrated = [&](const raduk::core::FocusCalibration& cal) {
            const auto& rig = raduk::core::RigConfig::Get();
            const double fRatio = rig.Train().FocalRatio(rig.apertureMm);
            Log("[FOCAL] the focus calibration uses f/%.2f: %s\n", fRatio, rig.Train().FocalLine().c_str());
            const raduk::core::FocusScale sc =
                raduk::core::ScaleFrom(cal, rig.cameraPixelUm, fRatio, rig.centralObstruction);
            const std::string line = raduk::core::CalibrationSummary(cal, sc);
            Log("[CAL] %s\n", line.c_str());
            slog.Focuser("%s", line.c_str());
            controls.SetAutofocusStatus(raduk::core::ToWide(line).c_str());
            double alt = -99.0, az = 0.0;
            if (mount && mount->IsConnected()) mount->GetAltAz(alt, az);
            float tempC = 0.0f; bool haveTemp = false;
            if (focuser.IsOpen()) { tempC = focuser.GetTemperature(); haveTemp = true; }
            const std::string block = raduk::core::FormatCalibration(
                cal, sc, raduk::core::FormatUtcIso((int64_t)std::time(nullptr)), tempC, haveTemp, alt,
                profiles.Active() ? profiles.Active()->name : std::string(),
                rig.cameraPixelUm, fRatio, rig.centralObstruction);
            const std::string path = raduk::core::Paths::Root() + "\\focus_calibration.ini";
            FILE* fp = nullptr;
            if (fopen_s(&fp, path.c_str(), "ab") == 0 && fp) {
                fwrite(block.data(), 1, block.size(), fp);
                fclose(fp);
                Log("[CAL] appended to %s\n", path.c_str());
            } else {
                Log("[CAL] could not write %s\n", path.c_str());
                notifBar.NotifyWarn(L"Focuser calibration: the result could not be saved");
            }
            if (cal.ok && sc.zoneSteps > 0.0) {
                wchar_t w[200];
                swprintf(w, 200, L"Focuser calibrated: the focus zone is %.0f steps", sc.zoneSteps);
                notifBar.NotifyInfo(w);
            }
        };
        core.afCtl.SetHooks(std::move(h));
    }
    // ── Phase 174.0: the focus history ─────────────────────────
    // The owner, 2026-11-22, imaging through cloud: "capture the meta data
    // in a way that I can build a history of focusing so that my
    // autofocuser starts to learn." Every sweep, whole, with the conditions
    // before it, and then where the owner took the focuser by hand, one JSON
    // line each in <logs>\focus_history.jsonl (core/FocusHistory.h).
    struct FocusCtx { std::mutex mx; raduk::core::focushist::Conditions at; };
    static FocusCtx focusCtx;
    static raduk::core::focushist::FollowupTracker focusFollow;   // under focusCtx.mx
    static std::mutex focusFileMx;
    auto appendFocusLine = [](const std::string& line) {
        std::lock_guard<std::mutex> lk(focusFileMx);
        const std::string path = raduk::core::Paths::Logs() + "\\focus_history.jsonl";
        if (FILE* f = fopen(path.c_str(), "ab")) { fputs(line.c_str(), f); fputc('\n', f); fclose(f); }
        else Log("[FOCUSHIST] could not write %s\n", path.c_str());
    };
    auto readFocusHistory = []() {
        std::string text;
        std::lock_guard<std::mutex> lk(focusFileMx);
        const std::string path = raduk::core::Paths::Logs() + "\\focus_history.jsonl";
        if (FILE* hf = fopen(path.c_str(), "rb")) {
            char buf[65536]; size_t n;
            while ((n = fread(buf, 1, sizeof(buf), hf)) > 0) text.append(buf, n);
            fclose(hf);
        }
        return text;
    };
    // Phase 174.4: the Focus and temperature window's right-hand chart, for
    // the target and filter in use. On a change of either, and after each
    // sweep is written; the autofocus thread and the readout loop both call it.
    // Phase 174.6: and every autofocus run on this rig and train, for the
    // window's run view; the model learns only from the runs it trusts.
    auto refreshFocusModel = [&](const std::string& target, const std::string& filter) {
        namespace ft = raduk::core::focustemp;
        const std::string text = readFocusHistory();
        const std::string train = FocusTrainNow();
        std::string rigTag;   // the readout loop sets it, by build (empty before its first tick: both)
        { std::lock_guard<std::mutex> lk(focusCtx.mx); rigTag = focusCtx.at.rig; }
        const auto pts = ft::PointsFromHistory(text, train);
        const ft::Fit f = ft::FitChecked(ft::KeyOf(target, filter), pts);   // 2026-12-19: checked against the other targets
        tempWindow.SetModel(target.empty() ? std::string() : target + (filter.empty() ? "" : ", " + filter),
                            f, raduk::core::focusenv::BuildScatter(pts, f));
        tempWindow.SetRuns(raduk::core::afrun::RunsFromHistory(text, rigTag, train), f.ok ? f.slope : NAN);
    };
    // Phase 198.6: before each REFINE, tonight's baseline for the target:
    // the newest autofocus result or hand correction tonight on this train
    // (a correction still being watched counts), at this temperature.
    {
        auto hk = core.afCtl.Hooks();
        hk.beforeRefine = [&](int pos) {
            namespace fx = raduk::core::focusexpect;
            namespace fh = raduk::core::focushist;
            std::string text = readFocusHistory();
            raduk::core::focushist::Conditions at;
            fh::Followup open;
            bool haveOpen;
            {
                std::lock_guard<std::mutex> lk(focusCtx.mx);
                at = focusCtx.at;
                haveOpen = focusFollow.Peek(open);
            }
            if (haveOpen) text += "\n" + fh::FollowupJson(open) + "\n";
            const fx::Expect e = fx::Find(text, at.target, at.filter, FocusTrainNow(), (int64_t)std::time(nullptr),
                                          at.focuserTempC);
            raduk::core::AutofocusRoutine::RefineBaseline b;
            b.ok = e.ok; b.pos = e.pos; b.sigma = e.sigma; b.source = e.source; b.why = e.why;
            autofocus.SetRefineBaseline(b);
            Log("[AF] REFINE from %d: tonight's baseline for %s: %s\n", pos, at.target.c_str(), e.why.c_str());
        };
        core.afCtl.SetHooks(hk);
    }
    autofocus.SetOnComplete([&](raduk::core::AFResult result) {
        // Phase 155.4: every autofocus result, on the sweep's own thread.
        {
            val::FocusRun fr;
            fr.unixSec = (int64_t)std::time(nullptr);
            {
                std::lock_guard<std::mutex> lk(valMu);
                fr.target = valTarget;   // targetNow() reads the UI: not from this thread
            }
            fr.success = result.success;
            fr.fineOnly = autofocus.FineOnly();
            fr.start = result.startPosition;
            fr.best = result.bestPosition;
            fr.bestSharp = result.bestSharpness;
            fr.improvement = result.improvement;
            // 155.4b: this sweep's own figures. MeasuredBacklash() keeps the
            // last sweep that measured one, so a sweep that did not would
            // have repeated it; the diagnostics are cleared every sweep.
            const raduk::core::AFDiagnostics& d = autofocus.Diagnostics();
            fr.backlashMeasured = d.backlashThisSweep;
            fr.backlashInUse = autofocus.BacklashInUse();
            fr.message = result.message;
            fr.coarsePeak = d.coarsePeak;
            fr.finePeak = d.finePeak;
            fr.fineUsed = d.fineUsed;
            fr.finePasses = d.finePasses;
            fr.fadesCorrected = d.fadesCorrected;
            fr.fadeRatio = d.fadeRatio;
            fr.fadeAction = d.fadeAction;
            fr.finePos = d.finePos;
            fr.fineScore.assign(d.fineScore.begin(), d.fineScore.end());
            fr.fineSpread.assign(d.fineSpread.begin(), d.fineSpread.end());
            std::lock_guard<std::mutex> lk(valMu);
            valLog.AddFocus(fr);
        }
        // Phase 174.0: the whole sweep, and its conditions, as one line.
        {
            namespace fh = raduk::core::focushist;
            const raduk::core::AFDiagnostics& d = autofocus.Diagnostics();
            fh::Sweep sw;
            { std::lock_guard<std::mutex> lk(focusCtx.mx); sw.at = focusCtx.at; }
            sw.unixSec = (int64_t)std::time(nullptr);
            sw.id = std::to_string(sw.unixSec) + "-" + std::to_string(result.startPosition);
            sw.appVersion = RADUK_VERSION_A;
            sw.success = result.success; sw.fineOnly = autofocus.FineOnly();
            sw.start = result.startPosition; sw.result = result.bestPosition;
            sw.resultSharp = result.bestSharpness; sw.improvement = result.improvement;
            sw.message = result.message;
            sw.backlashMeasured = d.backlashThisSweep; sw.backlashInUse = autofocus.BacklashInUse();
            sw.coarsePos = d.coarsePos;
            sw.coarseOut.assign(d.coarseOut.begin(), d.coarseOut.end());
            sw.coarseBack.assign(d.coarseBack.begin(), d.coarseBack.end());
            sw.coarsePeakOut = d.coarsePeakOut; sw.coarsePeakBack = d.coarsePeakBack;
            sw.coarsePeak = d.coarsePeak; sw.sweepRatio = d.sweepRatio;
            sw.fineUsed = d.fineUsed; sw.finePeak = d.finePeak; sw.finePasses = d.finePasses;
            sw.finePos = d.finePos;
            sw.fineScore.assign(d.fineScore.begin(), d.fineScore.end());
            sw.fineSpread.assign(d.fineSpread.begin(), d.fineSpread.end());
            sw.fadeRatio = d.fadeRatio; sw.fadeAction = d.fadeAction;
            sw.abRan = d.abRan; sw.abStartBefore = d.abStartBefore; sw.abStartNow = d.abStartNow;
            sw.abFit = d.abFit; sw.abEdgeStart = d.abEdgeStart; sw.abEdgeFit = d.abEdgeFit;
            sw.abVerdict = d.abVerdict; sw.skyChanged = d.skyChanged;
            sw.startSharp = d.abRan ? d.abStartBefore : NAN;
            // Phase 174.6: the run's kind, length and settings, and the robust
            // fit the Focus and temperature window shows, read back from the
            // line by the same code (core/AfRun.h), so the file says what the
            // window says.
            sw.runKind = d.runKind;
            if (d.startedMs > 0)
                sw.durationS = (double)((int64_t)std::chrono::duration_cast<std::chrono::milliseconds>(
                                   std::chrono::system_clock::now().time_since_epoch()).count() - d.startedMs) / 1000.0;
            {
                const raduk::core::AutofocusParams& P = autofocus.RunParams();
                const int ov = autofocus.OvershootInUse();
                char b[512];
                snprintf(b, sizeof(b),
                         "{\"step\":%d,\"points\":%d,\"range\":%d,\"frames_per_point\":%d,\"settle_ms\":%d,"
                         "\"backlash\":%d,\"overshoot\":%d,\"backlash_method\":\"%s\",\"final_dir\":%d,"
                         "\"driver_backlash\":%d,\"fine_points\":%d,\"fine_frames\":%d,\"min_r2\":%.2f}",
                         P.nSteps > 1 ? P.scanRange / (P.nSteps - 1) : P.scanRange, P.nSteps, P.scanRange,
                         P.framesPerStep, P.settleMs, P.backlash, ov, ov > 0 ? "overshoot" : "none", P.finalDir,
                         focuser.IsOpen() ? focuser.GetBacklash() : -1, P.finePoints, P.fineFrames,
                         raduk::core::afrun::kMinR2);
                sw.settingsJson = b;
            }
            {
                raduk::core::replay::J j;
                if (raduk::core::replay::Reader(fh::SweepJson(sw)).Parse(j)) {
                    const auto run = raduk::core::afrun::RunFrom(j);
                    sw.fitJson = raduk::core::afrun::FitJson(run.fit);
                    if (run.fit.ok)
                        Log("[AF] Run fit: %s, minimum %.0f, R2 %.3f (left %.2f, right %.2f), %d of %d samples, %d set aside: %s%s%s\n",
                            run.fit.method.c_str(), run.fit.vertexPos, run.fit.r2, run.fit.left.r2, run.fit.right.r2,
                            run.fit.used, (int)run.curve.size(), run.fit.dropped, run.fit.verdict.c_str(),
                            run.fit.why.empty() ? "" : ": ", run.fit.why.c_str());
                    else
                        Log("[AF] Run fit: %s%s%s\n", run.fit.verdict.c_str(),
                            run.fit.why.empty() ? "" : ": ", run.fit.why.c_str());
                }
            }
            {
                const std::string swJson = fh::SweepJson(sw);
                appendFocusLine(swJson);
                tel::Emit(tel::FocusSweepRow(sw, swJson, tel::SessionId()));   // phase 196.1
            }
            // Phase 198.3: REFINE's probes and the REFINE / keeper decision,
            // each with why, keyed to this sweep row.
            {
                const auto& rr = autofocus.LastRefine();
                const auto& kr = autofocus.LastKeep();
                const auto& ar = autofocus.LastApproach();   // 198.5
                const long long tMs = (long long)sw.unixSec * 1000;
                if (ar.ran) {
                    // Focus from far: one decision row, from where it began
                    // to where it handed over (its points are in the log).
                    tel::FocusDecisionIn fd;
                    fd.refineId = sw.id; fd.target = sw.at.target;
                    fd.kind = "approach";
                    fd.posBefore = ar.start; fd.posAfter = ar.handover;
                    fd.zoneSteps = ar.zone; fd.zoneSource = ar.zoneSource;
                    fd.fitPos = ar.fitPos; fd.fitSigma = ar.fitSigma;
                    fd.focuserTempC = sw.at.focuserTempC; fd.cameraTempC = sw.at.sensorTempC;
                    fd.exposureMs = sw.at.exposureMs; fd.gain = sw.at.gain;
                    fd.decision = ar.decision;
                    char hb[96];
                    std::snprintf(hb, sizeof hb, " (%d points, HFD at the handover %.1f px, the fit said %.1f)",
                                  (int)ar.points.size(), ar.measuredHfd, ar.predictedHfd);
                    fd.why = ar.why + hb;
                    tel::Emit(tel::FocusDecisionRow(fd, tMs, tel::SessionId()));
                }
                if (rr.ran) {
                    for (const auto& p : rr.points) {
                        tel::FocusPointIn fp;
                        fp.refineId = sw.id; fp.target = sw.at.target;
                        fp.pos = p.pos; fp.offset = p.pos - rr.start; fp.dir = p.dir;
                        fp.exposureMs = sw.at.exposureMs; fp.gain = sw.at.gain; fp.peak = p.peak;
                        fp.score = p.score; fp.spread = p.spread; fp.snr = p.snr; fp.weight = p.weight;
                        fp.frames = p.frames; fp.spikes = p.dropped; fp.kept = p.kept; fp.why = p.why;
                        tel::Emit(tel::FocusPointRow(fp, tMs, tel::SessionId()));
                    }
                }
                if (rr.ran || kr.ran) {
                    tel::FocusDecisionIn fd;
                    fd.refineId = sw.id; fd.target = sw.at.target;
                    fd.kind = kr.ran ? "keep" : "refine";
                    fd.posBefore = (rr.ran && ar.ran) ? rr.start : result.startPosition;   // 198.5: REFINE began at the handover
                    fd.posAfter = result.bestPosition;
                    fd.zoneSteps = kr.ran ? kr.zone : rr.zone; fd.zoneSource = rr.zoneSource;
                    fd.fitPos = rr.ran ? rr.fitPos : NAN; fd.fitSigma = rr.ran ? rr.fitSigma : NAN;
                    fd.focuserTempC = (kr.ran && std::isfinite(kr.tempC)) ? kr.tempC : sw.at.focuserTempC;
                    fd.cameraTempC = sw.at.sensorTempC;
                    fd.exposureMs = sw.at.exposureMs; fd.gain = sw.at.gain;
                    if (kr.ran) {
                        fd.baselinePos = kr.baselinePos;
                        fd.predicted = kr.predicted; fd.applied = kr.applied; fd.variance = kr.variance;
                        fd.scoreRatio = kr.scoreRatio; fd.peakRatio = kr.peakRatio;
                        fd.decision = kr.kind; fd.why = kr.why;
                    } else {
                        fd.decision = rr.decision; fd.why = rr.why;
                    }
                    tel::Emit(tel::FocusDecisionRow(fd, tMs, tel::SessionId()));
                }
            }
            // Phase 174.4: on the Focus and temperature window, where it happened.
            {
                raduk::core::focusenv::Marker mk;
                mk.unixMs = (int64_t)sw.unixSec * 1000;
                mk.kind = autofocus.LastKeep().ran ? raduk::core::focusenv::MarkKind::Keep
                                                   : raduk::core::focusenv::MarkKind::Sweep;
                mk.from = result.startPosition; mk.to = result.bestPosition;
                mk.ok = result.success; mk.focC = sw.at.focuserTempC;
                tempWindow.AddMarker(mk);
                refreshFocusModel(sw.at.target, sw.at.filter);
            }
            {
                // Phase 198.6: the followup knows what run it follows and what
                // that run decided, so a hand move after it is a correction OF it.
                const auto& rr6 = autofocus.LastRefine();
                const std::string decision = rr6.ran ? rr6.decision : (result.success ? "moved" : "failed");
                std::lock_guard<std::mutex> lk(focusCtx.mx);
                focusFollow.SweepEnded(sw.id, sw.unixSec, result.bestPosition, sw.runKind, decision);
            }
            Log("[FOCUSHIST] sweep %s written (%s, %d -> %d)\n", sw.id.c_str(),
                result.success ? "ok" : "failed", result.startPosition, result.bestPosition);
            // Phase 174.1: what the temperature model would have said, beside
            // what the sweep found. Logged only; nothing acts on it yet.
            if (std::isfinite(sw.at.focuserTempC)) {
                namespace ft = raduk::core::focustemp;
                const std::string text = readFocusHistory();
                const ft::Fit tf = ft::FitChecked(ft::KeyOf(sw.at.target, sw.at.filter), ft::PointsFromHistory(text, FocusTrainNow()));
                // 2026-12-12: the line is per night (an SCT's absolute focus moves
                // between nights), so a position is predicted only from tonight's points.
                if (tf.ok && tf.latestNight == ft::NightOf(sw.unixSec))
                    Log("[FOCUSTEMP] %s at %.1f C: tonight's line predicts %.0f (%.1f steps/C, scatter %.0f, %d points, %d nights with a change, %s); the sweep found %d\n",
                        sw.at.target.c_str(), sw.at.focuserTempC, tf.Predict(sw.at.focuserTempC), tf.slope, tf.scatter,
                        tf.points, tf.nights, tf.confident ? "confident" : ("not yet: " + tf.why).c_str(), result.bestPosition);
                else if (tf.ok)
                    Log("[FOCUSTEMP] %s at %.1f C: %.1f steps/C (scatter %.0f, %d points, %d nights with a change, %s); no earlier point tonight to place it; the sweep found %d\n",
                        sw.at.target.c_str(), sw.at.focuserTempC, tf.slope, tf.scatter,
                        tf.points, tf.nights, tf.confident ? "confident" : ("not yet: " + tf.why).c_str(), result.bestPosition);
                else
                    Log("[FOCUSTEMP] %s: no model yet (%s)\n", sw.at.target.c_str(), tf.why.c_str());
            }
        }
        core.afCtl.OnComplete(result);
    });

    // ── Phase 112: autofocus runs with auto-exposure, visibly ──
    //
    // The owner's call: focus is judged by measurement, and the user
    // should see that happening. So every way of starting autofocus
    // comes through here. AE goes to AUTO on the panel, CAMERA opens so
    // the sliders can be watched, and the sweep starts once AE has
    // nothing left to do. AE then holds for the sweep (SetHold), because
    // the sharpness score goes as the square of the signal, and resumes
    // afterwards. It stays on: the sharper disc is brighter, and that
    // correction is the point of leaving it running.
    auto startAutofocus = [&]() { core.afCtl.Start(); };   // phase 153.1
    auto abortAutofocus = [&]() { core.afCtl.Abort(); };

    // Button callback — toggles start/abort
    // Phase 139.3's NOT NOW / press-twice lives in the controller.
    controls.SetAutofocusCallback([&](bool start) {
        if (start && !core.afCtl.Busy()) askFocuserTrust();   // 157.0e; refused with the reason if not answered
        core.afCtl.Press(start, afReady.ready, afReady.why);
    });
    // Phase 161.3: Ctrl+click on AUTO FOCUS, or the remote command.
    auto calibrateFocus = [&]() {
        if (core.afCtl.Busy()) return;
        if (capturer.IsRecording()) {
            controls.SetAutofocusStatus(L"Not while recording: the calibration moves the focuser a long way");
            return;
        }
        Log("[CAL] Focuser calibration asked for\n");
        core.afCtl.StartCalibration();
    };
    controls.SetCalibrateFocusCallback([&]() {
        if (!core.afCtl.Busy()) askFocuserTrust();   // 157.0e
        calibrateFocus();
    });
    // Phase 198.5: Shift+click on AUTO FOCUS, focus from far out.
    controls.SetFocusFromFarCallback([&]() {
        if (core.afCtl.Busy()) return;
        if (capturer.IsRecording()) {
            controls.SetAutofocusStatus(L"Not while recording: focus from far moves the focuser a long way");
            return;
        }
        askFocuserTrust();   // 157.0e
        Log("[AF] Focus from far asked for (Shift+click)\n");
        core.afCtl.StartFromFar();
    });

    // MOUNT CTRL button in panel - shows floating controller at default position
    controls.SetMountCtrlCallback([&]() {
        mountCtrl.ShowAtDefault();
        Log("[INIT] Mount controller repositioned\n");
    });

    // ── Phase 12: Auto-Exposure Assistant ─────────────────────
    capturer.SetLogCallback([](const std::string& s) { Log("%s\n", s.c_str()); });

    // Its running commentary was printf, which a GUI build throws away.
    // Needed on the night: AE deciding something odd is only debuggable
    // if it says what it decided and what it saw.
    ae.SetLogCallback([](const std::string& m) { Log("%s\n", m.c_str()); });
    {
        raduk::core::AutoExposureAssistant::Config aeCfg;
        // ── Phase 100: from the rail, not a fourth literal ─────
        //
        // These two lines said 0.5 and 40.0, and enforcing the rails
        // turned up how many copies of the planet ceiling existed:
        // EXP_PLANET_MAX_MS said 50, the assistant's Config default
        // said 50, a comment in ControlPanel.cpp said 50, and THIS
        // said 40 -- so the documented figure was contradicted by the
        // only one that ran.
        //
        // Derived from CameraRails::RailsFor now, and re-derived on
        // every profile change, so a DSO profile lets the assistant
        // reach seconds instead of being capped at a planetary
        // ceiling it has no business near.
        const auto planetRail =
            raduk::profiles::CameraRails::RailsFor("planet");
        aeCfg.expMinMs  = planetRail.minMs;
        aeCfg.expMaxMs  = planetRail.maxMs;
        aeCfg.expKneeMs = planetRail.expKneeMs;
        aeCfg.gainMin   = planetRail.gainFloor;
        aeCfg.gainKnee  = planetRail.gainKnee;
        aeCfg.gainMax   = planetRail.gainMax;
        ae.SetConfig(aeCfg);
    }
    // ── Phase 100: the assistant's clamp follows the target ────
    //
    // Re-derived from CameraRails::RailsFor on every profile apply, so
    // the rail and the clamp cannot drift -- which they had, four
    // ways, before this phase. A planetary rail caps the assistant at
    // 50 ms; a deep-sky one lets it reach five minutes, and without
    // this a DSO profile would hand it a 50 ms ceiling and it could
    // never expose a sub at all.
    profileHooks.setAERails = [&](const TargetProfile& p) {
        auto cfg = ae.Config_();
        // Phase 140.2: the profile's exposure band narrows the type's rail.
        const auto rail = p.AERail();
        if (cfg.expMinMs == rail.minMs && cfg.expMaxMs == rail.maxMs &&
            cfg.expKneeMs == rail.expKneeMs && cfg.gainKnee == rail.gainKnee &&
            cfg.gainMin == rail.gainFloor && cfg.gainMax == rail.gainMax) return;
        cfg.expMinMs  = rail.minMs;
        cfg.expMaxMs  = rail.maxMs;
        cfg.expKneeMs = rail.expKneeMs;
        cfg.gainMin   = rail.gainFloor;
        cfg.gainKnee  = rail.gainKnee;
        cfg.gainMax   = rail.gainMax;
        ae.SetConfig(cfg);
        const auto range = p.Range();   // phase 198.0b
        Log("[AE] ladder now %.3g-%.3g ms, knee %.3g ms, gain %d/%d/%d for "
            "a '%s' target%s%s%s\n", rail.minMs, rail.maxMs, rail.expKneeMs,
            rail.gainFloor, rail.gainKnee, rail.gainMax, p.targetType.c_str(),
            p.HasBand() ? " (the profile's exposure band)" : "",
            range.known ? "; held to the target's range: " : "", range.known ? range.basis : "");
    };

    controls.SetAECallback([&](bool enabled, bool autoApply) {
        ae.SetEnabled(enabled);
        if (enabled) ae.SetAuto(autoApply);
        const wchar_t* msg = !enabled    ? L"AE: off"
                           : !autoApply  ? L"AE: advisory"
                           :               L"AE: auto";
        controls.SetAEStatus(msg);
        Log("[AE] %s\n", !enabled ? "off" : (autoApply ? "AUTO" : "advisory"));
    });
    Log("[INIT] Auto-exposure assistant ready\n");
    // Stage buttons live in the frame bar. Main thread owns all transitions.
    // Jog suspend: corrections pause during mount jog + 500ms settle.
    // ESC: Reset() wired in emergency stop handler below.

    // Phase 6.6: frame snapshot for auto-solve on Stage 3 lock.
    // Declared here so the ROILock lambda (below) can capture by reference.
    // Updated every render tick to hold the latest RAW8 frame.
    std::vector<uint8_t> lastFrameForSolve;
    uint32_t lastFrameSolveW = 0, lastFrameSolveH = 0;
    // Phase 209.0: when that copy was taken (GetTickCount64), so a solve
    // can refuse a frame from before the camera stopped.
    uint64_t lastFrameSolveMs = 0;

    // lastAnalysis also captured by ROILock lambda — must be declared before it
    AnalysisResult lastAnalysis{};

    // ── Phase 217.0: the profile's frame after a full-frame slew ──
    // A GoTo to a planet opened the full sensor (profileForTarget); the
    // profile's frame comes back on the planet once it is locked, or when
    // a recording starts with it in view (core/SlewFrame.h). Here, after
    // lastAnalysis, because a recording without a lock is centred on the
    // analyser's centroid.
    auto slewIn = [&]() {
        raduk::core::SlewFrameHold::In in;
        in.focusing   = core.afCtl.Busy();
        in.locateBusy = locate.Active() || locateFrame.saved || locateFrame.restoreOnLock;
        in.locked     = tracker.Stage() == raduk::core::AcquisitionStage::Locked;
        in.roiW = roiWidth; in.roiH = roiHeight;
        if (in.locked && tracker.LastCentroidValid()) {
            in.centroidValid = true;
            in.centroidX = roiStartX + (int)tracker.LastCentroidX();   // ROI-relative to sensor
            in.centroidY = roiStartY + (int)tracker.LastCentroidY();
        } else if (lastAnalysis.valid && lastAnalysis.centroidValid && !lastAnalysis.surfaceTracked &&
                   (int)lastAnalysis.width == roiWidth && (int)lastAnalysis.height == roiHeight) {
            in.centroidValid = true;
            in.centroidX = roiStartX + (int)lastAnalysis.centroidX;
            in.centroidY = roiStartY + (int)lastAnalysis.centroidY;
        }
        return in;
    };
    auto applySlew = [&](const raduk::core::SlewFrameHold::Out& o) {
        using Act = raduk::core::SlewFrameHold::Act;
        if (o.act == Act::None) return;
        if (o.act == Act::Forget) {
            Log("[SLEWFRAME] %s\n", o.why);
            if (o.warn) {
                slog.System("Recording the full frame: no planet in view to centre the profile's frame on");
                notifBar.NotifyWarn(L"Recording the full frame: no planet in view to centre the "
                                    L"profile's frame on");
            }
            return;
        }
        const int fromW = roiWidth, fromH = roiHeight;
        applyFormat(o.w, o.h, roiBits, o.cx, o.cy, "the profile's frame after the slew");
        Log("[SLEWFRAME] %s: %dx%d -> %dx%d at sensor (%d,%d)\n", o.why, fromW, fromH,
            roiWidth, roiHeight, o.cx, o.cy);
        slog.System("Slew frame: %s (%dx%d)", o.why, roiWidth, roiHeight);
        wchar_t msg[96] = {};
        swprintf(msg, 96, L"The profile's %dx%d frame, on the planet", roiWidth, roiHeight);
        notifBar.NotifyInfo(msg);
    };
    auto stepSlewFrame = [&]() { applySlew(slewHold.Step(slewIn())); };
    {
        // The wide-acquire restore (phase 157.0c) first, then this one.
        auto wideRestore = restoreBeforeRecording;
        restoreBeforeRecording = [&, wideRestore]() {
            wideRestore();
            applySlew(slewHold.BeforeRecording(slewIn()));
        };
    }
    // Phase 145.2's fine-pass feed lives in AppCore (phase 153.0).

    // Phase 13: Survey frame delivery — wired here so lastFrameForSolve/lastAnalysis are in scope
    gotoPanel.SetSurveyFrameCallback([&]() {
        if (lastFrameForSolve.empty() || lastFrameSolveW == 0) {
            Log("[SURVEY] Frame not ready for solve\n");
            return;
        }
        gotoPanel.SurveyProvideFrame(
            lastFrameForSolve.data(),
            lastFrameSolveW, lastFrameSolveH,
            cam.IsOpen() ? cam.GetTemperatureC() : 0.0f,
            lastAnalysis.valid ? lastAnalysis.seeingScore : 0.0f);
    });

    // [CENTROID] button — toggles searching on/off
    // Centroid/Lock/ROI callbacks now wired to toolbar buttons above.

    // doROILock — named lambda so it can be called from:
    //   a) [ROI] frame bar button press
    //   b) Auto-advance in the render loop (post-GoTo flow)
    //   c) Remote APEX command
    auto doROILock = [&]() {
        // Phase 61: this is acquisition stage 3, not a manual ROI tool --
        // it crops to the planet only after Centering has held it inside
        // CENTRE_THRESHOLD_PX for DWELL_FRAMES. It used to do nothing at
        // all otherwise, which reads as "the ROI button is broken".
        // To draw an ROI by hand, drag a box on the preview instead.
        if (tracker.Stage() != raduk::core::AcquisitionStage::Centering ||
            !tracker.IsDwellMet()) {
            const char* why =
                (tracker.Stage() != raduk::core::AcquisitionStage::Centering)
                    ? "not in Centering (run CENTROID, then LOCK)"
                    : "planet not yet steady on centre";
            Log("[ACQ] ROI crop refused - %s\n", why);
            notifBar.NotifyWarn(L"ROI crop needs a centred, locked planet - drag a box to set one by hand");
            return;
        }
        {
            Log("[ACQ] Stage 3: LOCKED\n");
            slog.Mount("Acquisition: Locked");
            tracker.StartLocked();

            // Show SKYMAP LOCKED indicator with current target name
            {
                const TargetProfile* active = profiles.Active();
                std::wstring tgt;
                if (active && !active->name.empty()) {
                    tgt.assign(active->name.begin(), active->name.end());
                }
                controls.SetSkyMapLocked(true, tgt);
            }

            float cx = tracker.LastCentroidX();
            float cy = tracker.LastCentroidY();
            if (tracker.LastCentroidValid() && cx > 0 && cy > 0) {
                const int newW = 1280, newH = 960;
                // The centroid is ROI-relative, so the tracked origin has
                // to be added back to get a sensor-absolute position.
                // applyFormat does the alignment, clamping, read-back and
                // restart from there. This used to be a hand-copied
                // duplicate of that sequence, and the copy kept bit depth
                // pinned to 8 whatever the toolbar said -- so a 16-bit
                // session silently dropped to 8-bit the moment the planet
                // locked.
                slog.System("ROI: %dx%d centred on planet", newW, newH);
                applyFormat(newW, newH, roiBits,
                            roiStartX + (int)cx, roiStartY + (int)cy,
                            "[ROI] crop on planet");

                if (!lastFrameForSolve.empty() && lastFrameSolveW > 0) {
                    const TargetProfile* active = profiles.Active();
                    std::string target = active ? active->name : "Unknown";
                    float camTemp   = cam.GetTemperatureC();
                    float seeingScr = lastAnalysis.valid ? lastAnalysis.seeingScore : 0.0f;
                    gotoPanel.AutoSolveOnLock(
                        lastFrameForSolve.data(),
                        lastFrameSolveW, lastFrameSolveH,
                        target, camTemp, seeingScr);
                    slog.Mount("AutoSync: triggered for '%s'", target.c_str());
                }
            }
        }
    };

    // Wire [ROI] button to the shared lambda
    // ROI lock callback now wired to toolbar.SetROICallback above.

    // Centroid lost callback — reset all stages, restore full frame
    tracker.SetLostCallback([&]() {
        Log("[ACQ] Centroid lost — resetting to Off\n");
        slog.Mount("Acquisition: Centroid lost — reset");
        tracker.Reset();
        controls.SetSkyMapLocked(false);
        // Phase 102: and the PLANET LOCK button, which would otherwise
        // stay lit over a tracker that has gone back to Off.
        controls.SetPlanetLockState(false);
        // Note: ROI is NOT automatically restored here — keeps last crop.
    });

    // Dwell met callback — just log; UI already reflects IsDwellMet()
    tracker.SetDwellCallback([&]() {
        Log("[ACQ] Dwell condition met - planet is centred\n");
        slog.Mount("Acquisition: Planet centred");
    });
    // Phase 65: auto-acquire finished. Guiding is live; the ROI crop is
    // left to the user because it changes capture resolution.
    tracker.SetAutoLockedCallback([&]() {
        Log("[ACQ] Auto-acquire complete - LOCKED, guiding active\n");
        // Phase 176.0: centred on a known target, the mount's readout against
        // where the target really is: the true pointing error.
        if (lastGoTo.valid) recordPointing("locked", lastGoTo.name, lastGoTo.raH, lastGoTo.decDeg);
        // Phase 176.2: and a point for the model. Only a named target the
        // GoTo went to; a lock on whatever was in the frame proves nothing.
        if (lastGoTo.valid) altAzQueuePoint(lastGoTo.raH, lastGoTo.decDeg, "lock", lastGoTo.name);
        slog.Mount("Acquisition: Locked (auto) - guiding active");
        notifBar.NotifyInfo(L"Planet locked - guiding active. [ROI] to crop.");
    });

    // Phase 51: calibration result — success auto-advances to Centering
    // inside the tracker; failure drops back to Searching.
    // Phase 156.2a: the sky run reads each calibration's result, numbered.
    int skyCalSeq = 0; bool skyCalOk = false; std::string skyCalMsg;
    // Phase 172 finding 11: a lock after ALIGN keeps the response and
    // re-measures only the rates (rig.ini QuickRecalibrate, 1; 0 = full).
    tracker.SetQuickRecalibrate(GetPrivateProfileIntA("Rig", "QuickRecalibrate", 1,
                                                      raduk::core::RigConfig::PublicIniPath().c_str()) != 0);
    // Phase 175.0: the lock's base rates from the sky model. 0 measures
    // them once at calibration, as before.
    tracker.SetFeedForward(GetPrivateProfileIntA("Rig", "LockFeedForward", 1,
                               raduk::core::RigConfig::PublicIniPath().c_str()) != 0 &&
                               raduk::core::RigConfig::Get().SiteIsSet(),   // no site, no model
                           raduk::core::RigConfig::Get().siteLatDeg);
    Log("[GUIDE] base rates: %s\n", tracker.FeedForward() ? "from the sky model (LockFeedForward=1)"
                                                           : "measured at calibration (LockFeedForward=0)");
    // Phase 211: on the Moon the base rates also carry the Moon's own
    // motion (rig.ini MoonLockMotion, 1), and a loss holds them for
    // MoonLostGraceSec (45) before handing tracking back.
    const bool moonLockMotion = GetPrivateProfileIntA("Rig", "MoonLockMotion", 1,
                                    raduk::core::RigConfig::PublicIniPath().c_str()) != 0;
    const int moonLostGraceMs = 1000 * (std::max)(8, (int)GetPrivateProfileIntA("Rig", "MoonLostGraceSec", 45,
                                    raduk::core::RigConfig::PublicIniPath().c_str()));
    {
        // Phase 175.2/175.3: the reversal hold and the zenith lockout.
        auto iniF = [](const char* key, float def) {
            char b[32] = {};
            GetPrivateProfileStringA("Rig", key, "", b, sizeof(b),
                                     raduk::core::RigConfig::PublicIniPath().c_str());
            const float v = b[0] ? (float)atof(b) : def;
            return std::isfinite(v) ? v : def;
        };
        tracker.SetReversalHoldSec(iniF("LockReversalHoldSec", 3.0f));
        // Phase 218.0 (core/AltCatchup.h).
        tracker.SetAltCatchup(GetPrivateProfileIntA("Rig", "LockAltCatchup", 1,
                              raduk::core::RigConfig::PublicIniPath().c_str()) != 0);
        tracker.SetAltSlackTakeUpAs(iniF("LockAltSlackTakeUpAs", 0.0f));
        tracker.SetAltPreloadMs((int)iniF("LockAltPreloadMs", 1500.0f));
        tracker.SetZenithLockoutDeg(iniF("LockZenithLockoutDeg", 87.0f));
    }
    tracker.SetCalibrationCallback([&](bool ok, const std::string& msg) {
        ++skyCalSeq; skyCalOk = ok; skyCalMsg = msg;
        if (ok) {
            Log("[ACQ] Calibration OK: %s — Stage 2: CENTERING\n", msg.c_str());
            slog.Mount("Calibration OK: %s", msg.c_str());
        } else {
            Log("[ACQ] Calibration FAILED: %s — back to SEARCHING\n", msg.c_str());
            slog.Mount("Calibration failed: %s", msg.c_str());
            // It used to say "mount stopped", which was never what
            // happened: the axes go back to the hand control's tracking.
            notifBar.NotifyWarn(L"Calibration failed: " + raduk::core::ToWide(msg) +
                                L". Tracking handed back to the mount - "
                                L"press PLANET LOCK to try again.");
        }
    });
    tracker.SetAbortCallback([&](const std::string& msg) {
        // Phase 218.0: an altitude motor that fell behind keeps the calibration.
        const bool kept = tracker.LastAbortKeptCalibration();
        Log("[ACQ] Guiding abandoned: %s — axes stopped and tracking handed back, "
            "calibration %s, back to SEARCHING\n", msg.c_str(), kept ? "kept" : "discarded");
        slog.Mount("Guiding abandoned: %s - tracking handed back, calibration %s",
                   msg.c_str(), kept ? "kept" : "discarded");
        // Phase 202.2: the lock is tried again by itself (RelockPolicy.h).
        relock.OnAbandon(std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(),
                         kept);
        if (relock.tries < raduk::core::kRelockMaxTries)
            notifBar.NotifyWarn(kept
                ? L"Guiding stopped: the altitude motor fell behind. The lock takes the planet back in a few seconds "
                  L"on the calibration it kept."
                : L"Guiding stopped: the planet was moving away. Tracking handed back to the mount; "
                  L"the lock tries again once the planet is steady and no run is recording. "
                  L"If it leaves the frame, LOCATE chases it.");
    });

    // Phase 209.0: what every solve says, on the notification bar and in the log.
    auto solveSay = [&](bool warn, const std::string& line) {
        Log("[SOLVE] %s\n", line.c_str());
        const std::wstring w(line.begin(), line.end());
        if (warn) notifBar.NotifyWarn(w); else notifBar.NotifyInfo(w);
    };
    // Phase 209.0: every solve from the GoTo window or the control panel
    // takes the newest frame from here, and says what happened on the
    // notification bar, so the answer is seen with the GoTo window closed.
    gotoPanel.SetFrameProvider([&](std::vector<uint8_t>& mono8, uint32_t& w, uint32_t& h,
                                   uint64_t& takenMs, double& exposureMs) -> bool {
        exposureMs = cam.GetControlValue(ControlId::ExposureUs) / 1000.0;
        if (lastFrameForSolve.empty() || lastFrameSolveW == 0 || lastFrameSolveH == 0)
            return false;
        mono8 = lastFrameForSolve;
        w = lastFrameSolveW;
        h = lastFrameSolveH;
        takenMs = lastFrameSolveMs;
        Log("[SOLVE] frame %ux%u from the live stream, %.1f s old, exposure %.2f ms\n",
            w, h, (double)(GetTickCount64() - takenMs) / 1000.0, exposureMs);
        return true;
    });
    gotoPanel.SetSolveOutcomeCallback([&](raduk::gui::GoToPanel::SolveOutcome o,
                                          const std::string& line) {
        using O = raduk::gui::GoToPanel::SolveOutcome;
        solveSay(o == O::Refused || o == O::Failed, line);
    });

    // Phase 209.1: POINT SOLVE's own frame (the owner, 2026-12-20: "Build
    // it now"). One frame on the full sensor at rig.ini SolveExposureMs and
    // SolveGain, guiding held; then his frame, ROI centre, bit depth,
    // exposure, gain and AE come back before the frame is solved.
    int  solveShotCx = 0, solveShotCy = 0;   // the ROI's centre at the press
    bool solveShotHeldGuiding = false;
    raduk::app::SolveShotHooks shotHooks;
    shotHooks.capture = [&] {
        solveShotCx = roiStartX + roiWidth / 2;
        solveShotCy = roiStartY + roiHeight / 2;
        return darkHooks.capture();
    };
    shotHooks.applyFormat = [&](int w, int h, int bits) {
        if (w == roiWidth && h == roiHeight && bits == roiBits) return true;
        return applyFormat(w, h, bits, cam.MaxWidth() / 2, cam.MaxHeight() / 2, "solve frame");
    };
    shotHooks.setExposure = [&](double ms) { darkHooks.setExposure(ms); };
    shotHooks.setGain = [&](double g) {
        ControlRange r;
        if (cam.GetControlRange(ControlId::Gain, r)) g = std::max((double)r.min, std::min((double)r.max, g));
        darkHooks.setGain(g);
    };
    shotHooks.setAeAuto = [&](bool on) {
        ae.SetEnabled(on);
        if (!on) { controls.SetAEState(0); controls.SetAEStatus(L"AE: off for the solve frame"); }
    };
    shotHooks.restore = [&](const raduk::app::DarkCameraState& st) {
        if (st.width > 0 && (st.width != roiWidth || st.height != roiHeight || st.bitDepth != roiBits))
            applyFormat(st.width, st.height, st.bitDepth, solveShotCx, solveShotCy, "solve frame done");
        cam.SetControlValue(ControlId::ExposureUs, (long)std::lround(st.exposureMs * 1000.0));
        cam.SetControlValue(ControlId::Gain, (long)std::lround(st.gain));
        controls.UpdateSlider(false, (int)std::lround(st.gain));
        ae.SetEnabled(st.aeEnabled);
        if (st.aeEnabled) ae.SetAuto(st.aeAuto);
        controls.SetAEState(!st.aeEnabled ? 0 : (st.aeAuto ? 2 : 1));
    };
    shotHooks.holdGuiding = [&](bool hold) {
        if (hold) {
            if (tracker.IsRunning()) { tracker.SuspendCorrections(); solveShotHeldGuiding = true; }
        } else if (solveShotHeldGuiding) {
            tracker.ResumeCorrections();
            solveShotHeldGuiding = false;
        }
    };
    shotHooks.solve = [&](std::vector<uint8_t>&& px, uint32_t w, uint32_t h, double expMs) {
        gotoPanel.PlateSolveAndSyncWith(std::move(px), w, h, expMs);
    };
    shotHooks.say = solveSay;
    raduk::app::SolveShotController solveShot(shotHooks);
    gotoPanel.SetSolveShotRequest([&]() -> bool {
        const auto& rc = raduk::core::RigConfig::Get();
        if (!(rc.solveExposureMs > 0) || !cam.IsOpen()) return false;   // the live frame, as before
        raduk::app::SolveShotSettings ss;
        ss.exposureMs = rc.solveExposureMs;
        ss.gain = rc.solveGain;
        ss.fullWidth = cam.MaxWidth();
        ss.fullHeight = cam.MaxHeight();
        solveShot.Start(ss, darkNow(), capturer.IsRecording() || darkRun.Running(),
                        autofocus.IsRunning(), gotoPanel.GoToInFlight(), gotoPanel.SolveRunning());
        return true;   // taken, or refused and said
    });

    // Phase 6.6: auto-solve callback — fires from worker thread after Stage 3 lock
    // Updates session log and the sidebar status flash (thread-safe string write)
    gotoPanel.SetAutoSolveCallback([&](bool success, const std::string& obj,
                                       double errArcsec, const std::string& msg) {
        if (success) {
            slog.Mount("AutoSync: %s  error=%.0f\"  syncs=%d",
                       obj.c_str(), errArcsec, gotoPanel.AutoSyncCount());
            Log("[ACQ] AutoSync OK: %s  %.0f\"  model=%d entries\n",
                obj.c_str(), errArcsec, gotoPanel.PointingModelSize());
            // Flash the status message on the GoTo panel if visible
            if (gotoPanel.IsVisible()) {
                wchar_t wmsg[64];
                MultiByteToWideChar(CP_UTF8, 0, msg.c_str(), -1, wmsg, 64);
                // Post to main thread — SetWindowTextW is not worker-thread safe
                PostMessageW(window.Handle(), WM_USER + 2,
                             (WPARAM)0, (LPARAM)0);
            }
        } else {
            slog.Mount("AutoSync: %s  solve failed", obj.c_str());
            Log("[ACQ] AutoSync failed for %s\n", obj.c_str());
        }
    });

    // Phase 156.2a: park, as the owner chose. The mount has none of its
    // own, so it is a GoTo to rig.ini SkyParkAltAz for this moment, then
    // tracking off. The PARK button, Dash's park and the sky run all use
    // this one controller.
    raduk::app::ParkHooks parkHooks;
    parkHooks.parkText  = [] { return raduk::core::RigConfig::Get().skyParkAltAz; };
    parkHooks.limits    = [](raduk::core::skyrun::Limits& l, std::string& why) {
        const auto& rc = raduk::core::RigConfig::Get();
        if (!raduk::core::skyrun::ParseSlewBounds(rc.skySlewAltMax, rc.skySlewAz, l, why)) return false;
        std::string hw;   // the horizon is not needed to park; kept when it parses
        raduk::core::skyrun::ParseHorizon(rc.skyHorizon, l.horizon, hw);
        return true;
    };
    parkHooks.connected = [&] { return mount && mount->IsConnected(); };
    parkHooks.aligned   = [&] { return mount && mount->IsAligned(); };
    parkHooks.toRADec   = [](double alt, double az, double& ra, double& dec) {
        if (!raduk::core::RigConfig::Get().SiteIsSet()) return false;
        raduk::core::AltAzToRADecNow(alt, az, ra, dec);
        return true;
    };
    parkHooks.beforeSlew = [&] {
        // What would fight the slew, or follow the target away from it.
        gotoPanel.StopSatellite("park");
        autorun.Abort("park");
        moonMap.Stop("park");
        nightPlan.Stop("park");
        tracker.Reset();
        controls.SetSkyMapLocked(false);
        controls.SetPlanetLockState(false);
    };
    parkHooks.gotoRADec  = [&](double ra, double dec) { return mount && mount->GoToRADec(ra, dec); };
    parkHooks.slewing    = [&] { return mount && mount->IsSlewing(); };
    parkHooks.cancelSlew = [&] { if (mount) mount->CancelGoTo(); };
    parkHooks.trackingOff = [&] { return mount && mount->SetTrackingMode(IMount::OFF); };
    parkHooks.log = [&](const std::string& line) {
        Log("%s\n", line.c_str());
        slog.Mount("%s", line.c_str());
    };
    raduk::app::ParkController park(parkHooks);
    auto requestPark = [&](const char* from) {
        std::string why;
        const double nowS = core.Clock().Now();
        if (park.Request(nowS, why)) {
            notifBar.NotifyInfo(L"Parking: slewing to the park position");
        } else {
            notifBar.NotifyWarn(L"Park refused: " + std::wstring(why.begin(), why.end()));
        }
        Log("[PARK] requested from %s\n", from);
    };
    mountCtrl.SetParkCallback([&] { requestPark("the mount window"); });

    // ── Phase 199.0: HOME and SET HOME ─────────────────────────
    // The owner's request (2026-12-11): HOME returns the mount to where
    // Quick Align left it, unwinding the cables the way it came, so the
    // app and the mount agree on where it points; SET HOME is the fix
    // when they do not. The count and the drive are declared beside the
    // cord wrap; this is the app's side: the record on disk, the
    // alignment watch, the buttons and what they say.
    const std::string homeFile = raduk::core::Paths::Data() + "\\mount_home.txt";
    auto homeSave = [&]() {   // homeMx held
        const std::string rec = homeKeeper.Save();
        if (rec.empty()) return;
        std::ofstream f(homeFile, std::ios::binary | std::ios::trunc);
        if (f) f << rec;
    };
    auto homeLoadText = [&]() -> std::string {
        std::ifstream f(homeFile, std::ios::binary);
        if (!f) return {};
        std::stringstream ss; ss << f.rdbuf();
        return ss.str();
    };
    struct HomeWatch {
        unsigned seen = 0;
        int  votes = 0;           // readings before the frame was chosen
        bool frameChosen = false;
        int  alignedPrev = -1;
        std::string droppedSaid;
        double savedUnw = 1e18, savedAt = -1e18;
        bool dirty = false;
        bool inferSaid = false;   // 199.2: the "waiting to work home out" line, once
    } homeWatch;
    // ── Phase 199.1: each step after alignment, to telemetry.db ──
    // One row per move (or HOME event), in the count's frame. Emit only
    // queues (the store's writer thread does the disk, and spools when the
    // database cannot be written), so a slow or failed write never holds
    // up the drive or a STOP. The emulator has no store: the [HOME] log
    // line is its record. homeMx held.
    auto homeRow = [&](const char* kind, const std::string& detail, const raduk::core::MoveLog::Move* m) {
        namespace tel = raduk::core::telemetry;
        tel::MountMoveIn in;
        in.kind = kind;
        in.frame = homeKeeper.Frame();
        in.detail = detail;
        const long long nowMs = tel::UtcMsNow();
        if (m) {
            in.cause = m->cause;
            if (in.cause.empty() && m->kind == "move" && tracker.IsAppDriving()) in.cause = "planet lock";
            in.startUtcMs = nowMs - (long long)std::llround((homeSteadyS() - m->startS) * 1000.0);
            in.fromAz = m->fromAz; in.fromAlt = m->fromAlt; in.toAz = m->toAz; in.toAlt = m->toAlt;
        } else if (homeKeeper.HasSample()) {
            in.toAz = homeKeeper.UnwrappedAz(); in.toAlt = homeKeeper.LastAlt();
        }
        if (homeKeeper.HasHome()) {
            in.homeAz = homeKeeper.UnwrappedAz() + homeKeeper.AzToHomeDeg();
            in.homeAlt = homeKeeper.HomeAlt();
            in.homeSource = raduk::core::HomeKeeper::SourceName(homeKeeper.GetSource());
        }
        {
            std::lock_guard<std::mutex> fl(homeFeed.mx);
            if (homeFeed.zOk) { in.hcAlt = homeFeed.zAlt; in.hcAz = homeFeed.zAz; }
        }
        tel::Emit(tel::MountMoveRow(in, nowMs, tel::SessionId()));
        if (m) {
            Log("[HOME] %s%s%s: az %.2f -> %.2f, alt %.2f -> %.2f in %.0f s; %s\n",
                kind, in.cause.empty() ? "" : " by ", in.cause.c_str(), m->fromAz, m->toAz, m->fromAlt, m->toAlt,
                m->endS - m->startS,
                homeKeeper.HasHome()
                    ? ("home is " + std::to_string((int)std::lround(homeKeeper.AzToHomeDeg())) + " deg of azimuth back").c_str()
                    : "no home set");
        } else {
            Log("[HOME] %s%s%s\n", kind, detail.empty() ? "" : ": ", detail.c_str());
        }
    };
    homeAfterSample = [&]() {
        raduk::core::MoveLog::Move m;
        if (homeMoves.Feed(homeSteadyS(), homeKeeper.UnwrappedAz(), homeKeeper.LastAlt(), m))
            homeRow(m.kind.c_str(), "", &m);
    };

    // From the 2 s mount poll, on this thread.
    auto homePoll = [&]() {
        HomeFeed s;   // a copy of the readings
        {
            std::lock_guard<std::mutex> lk(homeFeed.mx);
            s.seq = homeFeed.seq; s.eOk = homeFeed.eOk; s.zOk = homeFeed.zOk;
            s.eAz = homeFeed.eAz; s.eAlt = homeFeed.eAlt; s.zAlt = homeFeed.zAlt; s.zAz = homeFeed.zAz;
        }
        if (s.seq == homeWatch.seen) return;
        // The drive holds the lock while it reads, and feeds the count itself.
        std::unique_lock<std::mutex> lk(homeMx, std::try_to_lock);
        if (!lk.owns_lock() || homeCtl.moving()) return;
        homeWatch.seen = s.seq;
        // Disconnected is not unaligned: the watch waits, and judges the
        // alignment again when the mount is back.
        if (!mount || !mount->IsConnected()) return;
        const bool aligned = mount->IsAligned();
        if (!homeWatch.frameChosen) {
            // Motor counts if the mount gives them; the hand control's
            // alt/az only after three rounds without.
            if (s.eOk) homeKeeper.SetFrame("encoder");
            else if (++homeWatch.votes >= 3) homeKeeper.SetFrame("altaz");
            else return;
            homeWatch.frameChosen = true;
            homeMoves.Reset();
            pointDrift.Reset();   // phase 201: the counts' ratios belong to this frame
            Log("[HOME] counting in the %s frame%s\n", homeKeeper.Frame().c_str(),
                homeKeeper.Frame() == "altaz" ? " (no motor counts from this mount; a sync moves this frame)" : "");
            if (aligned) {
                std::string why;
                if (homeKeeper.Restore(homeLoadText(), why)) {
                    Log("[HOME] restored the home and turn count saved when the app last ran\n");
                    homeRow("home_restored", "from mount_home.txt", nullptr);
                }
                else
                    Log("[HOME] nothing restored: %s\n", why.c_str());
            } else {
                Log("[HOME] the mount is not aligned, so a saved home is from before and is not used\n");
            }
        }
        const bool enc = homeKeeper.Frame() == "encoder";
        if (!(enc ? s.eOk : s.zOk)) return;
        if (!homeKeeper.Sample(enc ? s.eAz : s.zAz, enc ? s.eAlt : s.zAlt)) return;
        homeAfterSample();
        if (!homeKeeper.Dropped().empty() && homeKeeper.Dropped() != homeWatch.droppedSaid) {
            homeWatch.droppedSaid = homeKeeper.Dropped();
            homeWatch.inferSaid = false;
            homeRow("home_dropped", homeWatch.droppedSaid, nullptr);
            slog.Mount("Home dropped: %s", homeWatch.droppedSaid.c_str());
            notifBar.NotifyWarn(L"Home dropped: " + raduk::core::ToWide(homeWatch.droppedSaid) +
                                L". Run Quick Align, or press SET HOME with the tube level and pointing north.");
            homeWatch.dirty = true;
        }
        // The alignment: lost means the counts' zero may have moved with a
        // power cycle; gained at the Quick Align position means home.
        if (homeWatch.alignedPrev == 1 && !aligned && homeKeeper.HasHome())
            homeKeeper.ClearHome("the mount lost its alignment (power-cycled, or being re-aligned)");
        if (aligned && !homeKeeper.HasHome() && s.zOk &&
            raduk::core::mounthome::AtQuickAlignPosition(s.zAlt, s.zAz)) {
            homeKeeper.SetHome(raduk::core::HomeKeeper::Source::QuickAlign, true, s.zAlt, s.zAz);
            homeWatch.dirty = true;
            homeRow("home_set", "where Quick Align left the mount", nullptr);
            slog.Mount("Home recorded at the Quick Align position");
            notifBar.NotifyInfo(L"Home recorded where Quick Align left the mount");
        } else if (aligned && !homeKeeper.HasHome() && s.zOk) {
            // Phase 199.2: aligned, but not watched at the Quick Align
            // position (Quick Align before launch, then a slew; or home
            // dropped). Home is where the hand control reads alt 0 az 0,
            // put into the counts once their direction on each axis is
            // measured (phase 201). Always doubted: HOME asks first.
            using PDAxis = raduk::core::PointingDrift::Axis;
            using PDRatio = raduk::core::PointingDrift::Ratio;
            double rAz = 1.0, rAlt = 1.0;
            bool ready = true;
            if (enc) {
                ready = pointDrift.AxisRatio(PDAxis::Az) == PDRatio::Sound &&
                        pointDrift.AxisRatio(PDAxis::Alt) == PDRatio::Sound;
                rAz = pointDrift.AxisRatioValue(PDAxis::Az);
                rAlt = pointDrift.AxisRatioValue(PDAxis::Alt);
                if (pointDrift.AxisRatio(PDAxis::Az) == PDRatio::NotDegrees ||
                    pointDrift.AxisRatio(PDAxis::Alt) == PDRatio::NotDegrees) {
                    if (!homeWatch.inferSaid) {
                        homeWatch.inferSaid = true;
                        Log("[HOME] home cannot be worked out: the motor counts are not degrees on this mount; "
                            "press SET HOME with the tube level and pointing north\n");
                        notifBar.NotifyWarn(L"Home could not be worked out from the hand control on this mount. "
                                            L"Put the tube level and pointing north and press SET HOME.");
                    }
                    ready = false;
                }
            }
            double hAz = 0, hAlt = 0;
            if (ready && raduk::core::mounthome::InferHome(homeKeeper.UnwrappedAz(), homeKeeper.LastAlt(),
                                                          s.zAlt, s.zAz, rAz, rAlt, hAz, hAlt)) {
                homeKeeper.SetHomeAt(raduk::core::HomeKeeper::Source::Inferred, hAz, hAlt, true, 0.0, 0.0,
                    "home was worked out from the hand control's reading, because Quick Align happened "
                    "before the app was watching; a sync since Quick Align, or turns the mount made before "
                    "the app started, would put it off");
                homeWatch.dirty = true;
                char d[200];
                std::snprintf(d, sizeof d, "worked out from the hand control (alt %.2f az %.2f now): %.1f deg of "
                              "azimuth and %.1f of altitude away", s.zAlt, s.zAz, hAz - homeKeeper.UnwrappedAz(),
                              hAlt - homeKeeper.LastAlt());
                homeRow("home_set", d, nullptr);
                slog.Mount("Home worked out from the hand control");
                notifBar.NotifyInfo(L"Home worked out from the hand control's reading. HOME will ask before its "
                                    L"first move; if it stops off level and north, press SET HOME there.");
            } else if (ready == false && !homeWatch.inferSaid && enc) {
                homeWatch.inferSaid = true;
                Log("[HOME] aligned away from the Quick Align position (hand control alt %.1f az %.1f): home will "
                    "be worked out from the hand control once the mount has moved 2 degrees on each axis\n",
                    s.zAlt, s.zAz);
            }
        }
        homeWatch.alignedPrev = aligned ? 1 : 0;
        // Phase 201: the same round's readings, for where it points and drift.
        {
            raduk::core::PointingDrift::Sample ps;
            ps.countsOk = enc;
            ps.countAz = homeKeeper.UnwrappedAz(); ps.countAlt = homeKeeper.LastAlt();
            ps.hcOk = s.zOk; ps.hcAlt = s.zAlt; ps.hcAz = s.zAz;
            if (homeKeeper.HasHome()) {
                ps.homeSet = true;
                ps.homeAz = homeKeeper.UnwrappedAz() + homeKeeper.AzToHomeDeg();
                ps.homeAlt = homeKeeper.HomeAlt();
                ps.homeHcOk = homeKeeper.HomeZ(ps.homeHcAlt, ps.homeHcAz);
            }
            const bool edge = pointDrift.Update(ps);
            const std::string note = pointDrift.TakeRatioNote();
            if (!note.empty()) Log("[DRIFT] %s\n", note.c_str());
            if (edge) {
                Log("[DRIFT] %s\n", pointDrift.Warning().c_str());
                slog.Mount("Drift: %s", pointDrift.Warning().c_str());
                notifBar.NotifyWarn(L"The hand control and the motor counts disagree about where the scope points. "
                                    L"If you did not sync it, the hand control may have lost its alignment: "
                                    L"check the target, then HOME or re-align.");
            }
        }
        // Saved when home changes, and as the count moves (at most every 10 s).
        const double now = homeSteadyS();
        if (homeWatch.dirty ||
            (std::fabs(homeKeeper.UnwrappedAz() - homeWatch.savedUnw) > 1.0 && now - homeWatch.savedAt > 10.0)) {
            homeSave();
            homeWatch.dirty = false;
            homeWatch.savedUnw = homeKeeper.UnwrappedAz();
            homeWatch.savedAt = now;
        }
    };

    auto requestHome = [&](const char* from) {
        Log("[HOME] requested from %s\n", from);
        bool moving = false;
        { std::lock_guard<std::mutex> lk(homeMx); moving = homeCtl.moving(); }
        if (moving) {   // pressed again: stop
            homeAbort("HOME pressed again");
            notifBar.NotifyInfo(L"HOME stopped");
            return;
        }
        if (!mount || !mount->IsConnected()) { notifBar.NotifyWarn(L"Home refused: the mount is not connected"); return; }
        bool has = false, doubt = false, zHome = false;
        double azToGo = 0, homeZAlt = 0, homeZAz = 0;
        std::string doubtWhy;
        {
            std::lock_guard<std::mutex> lk(homeMx);
            has = homeKeeper.HasHome();
            doubt = homeKeeper.Doubtful();
            doubtWhy = homeKeeper.Doubt();
            azToGo = homeKeeper.AzToHomeDeg();
            zHome = homeKeeper.HomeZ(homeZAlt, homeZAz);
        }
        if (!has) {
            if (mount->IsAligned())   // 199.2: it is worked out once the counts' direction is known
                notifBar.NotifyWarn(L"Home is not set yet. It is worked out from the hand control once the mount "
                                    L"has moved a couple of degrees on each axis, or put the tube level and "
                                    L"pointing north and press SET HOME.");
            else
                notifBar.NotifyWarn(L"Home is not set. Run Quick Align on the hand control with the tube level and "
                                    L"pointing north (the app records it), or put it there and press SET HOME.");
            return;
        }
        // The Sun: the turn home can sweep any bearing at the altitudes between
        // here and home, so in daylight it is refused unless a solar session is on.
        bool sunCheck = !solarSession.Active();
#ifdef RADUK_EMULATOR
        if (emuSunGuardOff) sunCheck = false;
#endif
        if (sunCheck) {
            if (!raduk::core::RigConfig::Get().SiteIsSet()) {
                notifBar.NotifyWarn(L"Home refused: with no site set the app cannot tell whether the Sun is up");
                return;
            }
            double sRa = 0, sDec = 0, sAlt = 0, sAz = 0;
            raduk::sky::SunRADec(raduk::core::CurrentJulianDate(), sRa, sDec);
            raduk::core::RADecToAltAzNow(sRa, sDec, sAlt, sAz);
            double curAlt = 90.0;
            { std::lock_guard<std::mutex> lk(homeFeed.mx); if (homeFeed.zOk) curAlt = homeFeed.zAlt; }
            const raduk::core::SunGuardConfig sg;
            if (raduk::core::mounthome::SunRisk(sAlt > sg.sunUpAltDeg, sAlt, curAlt, zHome ? homeZAlt : 0.0,
                                                sg.keepOutDeg)) {
                Log("[HOME] refused: the Sun is up at alt %.1f and the turn home could pass it\n", sAlt);
                notifBar.NotifyWarn(L"Home refused: the Sun is up and the turn home could sweep the tube past it. "
                                    L"Cap the scope and start a solar session at the GoTo panel, or wait for sunset.");
                return;
            }
        }
        if (doubt) {
            wchar_t msg[900];
            swprintf(msg, 900,
                L"Home may not be exactly right: %hs.\n\n"
                L"HOME will turn the mount %.0f degrees in azimuth, back the way the count says it came. "
                L"Watch the cables and press STOP if they tighten.\n\nGo home?",
                doubtWhy.c_str(), std::fabs(azToGo));
            if (MessageBoxW(window.Handle(), msg, L"HOME", MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES) {
                Log("[HOME] cancelled at the turn-count question\n");
                return;
            }
            { std::lock_guard<std::mutex> lk(homeMx); homeKeeper.ConfirmCount(); }
            Log("[HOME] the turn count was accepted at the question\n");
        }
        // What would fight the drive, or follow a target away from home.
        gotoPanel.StopSatellite("home");
        locate.Abort("home");
        chaseRec.Clear(); chaseRun.on = false; locateCentre.on = false;   // 208.0
        autorun.Abort("home");
        moonMap.Stop("home");
        nightPlan.Stop("home");
        park.Unpark("home");
        tracker.Reset();
        controls.SetSkyMapLocked(false);
        controls.SetPlanetLockState(false);
        if (mount->IsSlewing()) mount->CancelGoTo();
        // The hand control's tracking would send its own rates to the motors.
        if (!mount->SetTrackingMode(IMount::OFF)) {
            notifBar.NotifyWarn(L"Home refused: the mount did not turn tracking off");
            Log("[HOME] refused: tracking off was refused\n");
            return;
        }
        bool started = false, nowMoving = false;
        std::string why;
        {
            std::lock_guard<std::mutex> lk(homeMx);
            if (homeKeeper.Frame() == "altaz") mount->DriveAltAzAxes(true);
            homeMoves.SetCause("home");
            started = homeCtl.Start(homeSteadyS(), why);
            nowMoving = homeCtl.moving();
            homeRow("home_start", started ? (nowMoving ? std::string("moving") : std::string("already home"))
                                          : "refused: " + why, nullptr);
            if (!nowMoving) homeMoves.SetCause("");
            // No runner to switch the app's axis drive off again when nothing moves.
            if (!nowMoving && homeKeeper.Frame() == "altaz") mount->DriveAltAzAxes(false);
        }
        if (!started) {
            notifBar.NotifyWarn(L"Home refused: " + raduk::core::ToWide(why));
            return;
        }
        if (nowMoving) {
            homeStartRunner();
            wchar_t m[160];
            swprintf(m, 160, L"HOME: unwinding %.0f degrees of azimuth the way it came", std::fabs(azToGo));
            notifBar.NotifyInfo(m);
        }
    };
    mountCtrl.SetHomeCallback([&] { requestHome("the mount window"); });

    mountCtrl.SetSetHomeCallback([&] {
        if (!mount || !mount->IsConnected()) { notifBar.NotifyWarn(L"SET HOME: the mount is not connected"); return; }
        {
            std::lock_guard<std::mutex> lk(homeMx);
            if (homeCtl.moving()) { notifBar.NotifyWarn(L"SET HOME: HOME is moving the mount"); return; }
            if (!homeKeeper.HasSample()) { notifBar.NotifyWarn(L"SET HOME: no position read from the mount yet"); return; }
        }
        if (MessageBoxW(window.Handle(),
                L"Make where the mount points now its home?\n\n"
                L"Do this with the tube level and pointing north and the cables slack: "
                L"HOME will come back to exactly here, unwinding to this point.",
                L"SET HOME", MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) != IDYES) return;
        bool zOk = false; double zAlt = 0, zAz = 0;
        { std::lock_guard<std::mutex> lk(homeFeed.mx); zOk = homeFeed.zOk; zAlt = homeFeed.zAlt; zAz = homeFeed.zAz; }
        {
            std::lock_guard<std::mutex> lk(homeMx);
            double ra = 0, rl = 0;   // a fresh reading, not the poll's
            if (homeRead(ra, rl) && homeKeeper.Sample(ra, rl)) homeAfterSample();
            homeKeeper.SetHome(raduk::core::HomeKeeper::Source::SetByHand, zOk, zAlt, zAz);
            homeRow("home_set", "SET HOME", nullptr);
            homeSave();
            homeWatch.droppedSaid.clear();
        }
        slog.Mount("Home set by hand");
        notifBar.NotifyInfo(L"Home set here");
    });

    // The button's state, and what an ending says. From the half-second tick.
    auto homeUi = [&]() {
        using HS = raduk::app::HomeController::State;
        static HS last = HS::Idle;
        std::unique_lock<std::mutex> lk(homeMx, std::try_to_lock);
        if (!lk.owns_lock()) { mountCtrl.SetHomeLabel(L"HOMING..."); return; }
        const HS st = homeCtl.state();
        const bool has = homeKeeper.HasHome();
        const bool atHomeNow = has && std::fabs(homeKeeper.AzToHomeDeg()) < 0.1 && std::fabs(homeKeeper.AltToHomeDeg()) < 0.1;
        const wchar_t* label = st == HS::Moving ? L"HOMING..."
                             : !has ? L"HOME (unset)"
                             : homeKeeper.Doubtful() ? L"HOME ?"
                             : atHomeNow ? L"AT HOME"
                             : st == HS::Failed ? L"HOME FAILED" : L"HOME";
        mountCtrl.SetHomeLabel(label);
        // Phase 201: the pointing lines, in the mount window and the panel's drift row.
        {
            const std::wstring dl = pointDrift.DriftLine();
            mountCtrl.SetPointingLines(pointDrift.PositionLine(), dl, pointDrift.Warned());
            controls.SetMountDrift(dl.rfind(L"Drift: ", 0) == 0 ? dl.substr(7) : dl, pointDrift.Warned());
        }
        if (st != last) {
            if (last == HS::Moving)
                homeRow("home_end", std::string(raduk::app::HomeController::Name(st)) +
                                    (homeCtl.reason().empty() ? "" : ": " + homeCtl.reason()), nullptr);
            if (st == HS::Failed)
                notifBar.NotifyWarn(L"Home failed: " + raduk::core::ToWide(homeCtl.reason()));
            if (st == HS::AtHome) {
                // The counts say home; the hand control may disagree (a sync since,
                // a slipped clutch, a knock). Only an eye can say which is right.
                double hzAlt = 0, hzAz = 0, zAlt = 0, zAz = 0;
                bool zOk = false;
                { std::lock_guard<std::mutex> fl(homeFeed.mx); zOk = homeFeed.zOk; zAlt = homeFeed.zAlt; zAz = homeFeed.zAz; }
                if (homeKeeper.Frame() == "encoder" && homeKeeper.HomeZ(hzAlt, hzAz) && zOk) {
                    const double d = std::hypot(raduk::core::mounthome::ShortTurn(hzAlt, zAlt),
                                                raduk::core::mounthome::ShortTurn(hzAz, zAz));
                    Log("[HOME] the hand control reads alt %.2f az %.2f at home (%.2f when home was set; %.2f deg apart)\n",
                        zAlt, zAz, hzAlt, d);
                    if (d > 2.0) {
                        wchar_t m[300];
                        swprintf(m, 300, L"At home by the motor counts, but the hand control's position is %.1f "
                                         L"degrees from when home was set (a sync, a slipped clutch or a knock). If the "
                                         L"tube is not level and pointing north, put it there and press SET HOME.", d);
                        notifBar.NotifyWarn(m);
                    } else {
                        notifBar.NotifyInfo(L"At home. If the tube is not level and pointing north, put it there and press SET HOME.");
                    }
                } else {
                    notifBar.NotifyInfo(L"At home. If the tube is not level and pointing north, put it there and press SET HOME.");
                }
            }
            last = st;
        }
    };

    // Phase 156.2a: the unattended sky run (docs/Phase156-Design-Run.md).
    // The rules are core/SkyRun.h, the steps app/SkyRunController.h; these
    // hooks are the app's own paths for each step, nothing new: the GoTo
    // panel's GoTo, PLANET LOCK's auto-acquire, applyFormat for the box,
    // the recentre pulses for a jog, and the park above.
    namespace sr = raduk::core::skyrun;
    raduk::app::SkyRunController skyRun;
    auto skyLimits = [](sr::Limits& l) {
        const auto& rc = raduk::core::RigConfig::Get();
        l = sr::Limits{};
        std::string w;
        sr::ParseHorizon(rc.skyHorizon, l.horizon, w);
        if (!sr::ParseSlewBounds(rc.skySlewAltMax, rc.skySlewAz, l, w)) l.slewSet = false;
    };
    // A jog by pixels on the frame: the recentre path's pulses (they
    // suspend the tracker as a hand jog does), aimed so the target moves
    // by (dx, dy). Needs the calibration a lock has just made.
    auto skyJogPx = [&](double dx, double dy) -> bool {
        if (!mount || !mount->IsConnected() || !tracker.HasCalibration()) return false;
        const int W = preview.FrameWidthPx(), H = preview.FrameHeightPx();
        if (W <= 0 || H <= 0) return false;
        const raduk::core::GuideCalibration cal = tracker.Calibration();
        raduk::core::GuideResponse resp{ cal.exPerMs, cal.eyPerMs, cal.nxPerMs, cal.nyPerMs };
        double altNow = -1.0, azNow = 0.0;
        if (mount->GetAltAz(altNow, azNow))
            resp = raduk::core::RescaleForAltitude(resp, cal.altDeg, (float)altNow);
        const raduk::core::RecentrePlan plan = raduk::core::PlanRecentre(
            (float)(W / 2.0 - dx), (float)(H / 2.0 - dy), W, H, resp, cal.arcsecPerPx, 10000);
        if (!plan.valid) { Log("[SKYRUN] jog refused: %s\n", plan.why); return false; }
        sendRecentrePulses(plan.eastMs, plan.northMs);
        return true;
    };
    struct SkyWatch { double camFaultSince = -1, lostSince = -1; bool focuserAtStart = false; double focuserGoneSince = -1; };
    SkyWatch skyWatch;
    raduk::app::SkyRunHooks skyHooks;
    skyHooks.preflight = [&](sr::PreFlightIn& in) {
        const auto& rc = raduk::core::RigConfig::Get();
        in.siteSet = rc.SiteIsSet();
        skyLimits(in.limits);
        std::string w;
        sr::ParsePark(rc.skyParkAltAz, in.park, w);
        in.mountConnected = mount && mount->IsConnected();
        in.mountAligned   = in.mountConnected && mount->IsAligned();
        in.cameraOk  = cam.IsOpen();
        in.focuserOk = focuser.IsOpen();
        in.solverOk  = gotoPanel.SolverAvailable();
        ULARGE_INTEGER freeB{};
        const std::string& outDir = capturer.Config().outputDir;
        if (GetDiskFreeSpaceExW(std::wstring(outDir.begin(), outDir.end()).c_str(), &freeB, nullptr, nullptr))
            in.freeGB = (double)freeB.QuadPart / 1e9;
        in.plannedGB = 0;   // the tracking group records nothing; the planet group (156.2b) will
        skyWatch = SkyWatch{};
        skyWatch.focuserAtStart = in.focuserOk;
    };
    skyHooks.sunAltDeg = [] {
        double ra = 0, dec = 0, alt = 0, az = 0;
        raduk::sky::SunRADec(raduk::core::CurrentJulianDate(), ra, dec);
        raduk::core::RADecToAltAzNow(ra, dec, alt, az);
        return alt;
    };
    skyHooks.targets = [&] {
        std::vector<sr::Target> out;
        sr::Limits lim; skyLimits(lim);
        auto add = [&](const std::string& name, const char* type) {
            double ra = 0, dec = 0;
            if (!gotoPanel.LookupNow(name, ra, dec)) return;
            sr::Target t; t.name = name; t.type = type;
            raduk::core::RADecToAltAzNow(ra, dec, t.altDeg, t.azDeg);
            // Later positions by the sky's turning alone (sidereal); a
            // planet's own motion in a few hours is far below a sample.
            t.setsInMin = sr::MinutesUntilBelow([&](double m, double& alt, double& az) {
                raduk::core::RADecToAltAzNow(ra - m / 60.0 * 1.00273791, dec, alt, az);
            }, lim.horizon);
            out.push_back(t);
        };
        for (const auto& p : raduk::sky::kPlanets) add(p.name, "planet");
        add("Moon", "moon");
        for (const auto& st : sr::ParseStarList(raduk::core::RigConfig::Get().skyStars)) add(st, "star");
        return out;
    };
    skyHooks.devices = [&] {
        unsigned d = 0;
        if (cam.IsOpen()) d |= sr::kCamera;
        if (focuser.IsOpen()) d |= sr::kFocuser;
        if (mount && mount->IsConnected()) d |= sr::kMount;
        if (gotoPanel.SolverAvailable()) d |= sr::kSolver;
        return d;
    };
    skyHooks.sensorSize = [&](int& w, int& h) { w = cam.MaxWidth(); h = cam.MaxHeight(); };
    // Clouds, as the camera sees them: locked, and the target not seen
    // for 60 s. A forecast is never acted on alone.
    skyHooks.cloudy = [&] {
        const double now = core.Clock().Now();
        const auto st = tracker.Stage();
        const bool watching = st == raduk::core::AcquisitionStage::Locked ||
                              st == raduk::core::AcquisitionStage::Centering;
        if (!watching || tracker.LastCentroidValid()) { skyWatch.lostSince = -1; return false; }
        if (skyWatch.lostSince < 0) skyWatch.lostSince = now;
        return now - skyWatch.lostSince >= 60.0;
    };
    // A device past its watchdog: the camera faulted and not recovered in
    // 2 minutes (CaptureThread retries itself until then), the mount gone,
    // or a focuser that was there at the start gone for 2 minutes.
    skyHooks.stalled = [&]() -> std::string {
        const double now = core.Clock().Now();
        if (!mount || !mount->IsConnected()) return "the mount is not answering";
        if (capture.Stats().cameraFault.load()) {
            if (skyWatch.camFaultSince < 0) skyWatch.camFaultSince = now;
            if (now - skyWatch.camFaultSince >= 120.0) return "the camera stopped and did not recover in 2 minutes";
        } else skyWatch.camFaultSince = -1;
        if (skyWatch.focuserAtStart && !focuser.IsOpen()) {
            if (skyWatch.focuserGoneSince < 0) skyWatch.focuserGoneSince = now;
            if (now - skyWatch.focuserGoneSince >= 120.0) return "the focuser was lost and did not come back in 2 minutes";
        } else skyWatch.focuserGoneSince = -1;
        return {};
    };
    skyHooks.gotoTarget = [&](const sr::Target& t, std::string& why) {
        double ra = 0, dec = 0, alt = 0, az = 0;
        if (!gotoPanel.LookupNow(t.name, ra, dec)) { why = t.name + " is not in the catalog"; return false; }
        raduk::core::RADecToAltAzNow(ra, dec, alt, az);
        sr::Limits lim; skyLimits(lim);
        if (!sr::WithinLimits(lim, alt, az, &why)) return false;   // at the moment of the slew
        // Phase 195.2: the Sun guard (184) asked here too, so a refusal is
        // the test's said reason rather than a slew that silently never
        // starts. Strict: a solar session never lifts it for an unattended run.
        {
            bool guardOn = true;
#ifdef RADUK_EMULATOR
            guardOn = !emuSunGuardOff;
#endif
            const raduk::core::SunGuardVerdict v = sunGuardVerdict(ra, dec);
            if (guardOn && !v.allowed) { why = "the Sun guard refused it: " + v.why; return false; }
        }
        park.Unpark("the sky run's GoTo");
        if (!gotoPanel.GoToNow(t.name)) { why = "the GoTo was refused"; return false; }
        return true;
    };
    skyHooks.slewing = [&] { return mount && mount->IsSlewing(); };
    skyHooks.startLock = [&](std::string& why) {
        if (tracker.Stage() != raduk::core::AcquisitionStage::Off) return true;
        tracker.SetMount(mount);
        if (!tracker.StartAutoAcquire(why)) return false;
        stepWide();   // phase 157.0c, as PLANET LOCK does
        return true;
    };
    skyHooks.lockState = [&] {
        using LS = raduk::app::LockState;
        switch (tracker.Stage()) {
            case raduk::core::AcquisitionStage::Off:    return LS::None;
            case raduk::core::AcquisitionStage::Locked: return LS::Locked;
            default:                                    return LS::Acquiring;
        }
    };
    skyHooks.setBox = [&](int w, int h) {
        return applyFormat(w, h, roiBits, roiStartX + roiWidth / 2, roiStartY + roiHeight / 2, "sky run box");
    };
    skyHooks.jog = [&](double dx, double dy) { return skyJogPx(dx, dy); };
    skyHooks.offCentrePx = [&]() -> double {
        if (!lastAnalysis.valid || !lastAnalysis.centroidValid) return 1e9;
        const double ex = lastAnalysis.centroidX - lastAnalysis.width / 2.0;
        const double ey = lastAnalysis.centroidY - lastAnalysis.height / 2.0;
        return std::sqrt(ex * ex + ey * ey);
    };
    skyHooks.resetTracker = [&] { tracker.Reset(); controls.SetPlanetLockState(false); };
    skyHooks.lastCalibration = [&](int& seq, bool& ok, std::string& msg) { seq = skyCalSeq; ok = skyCalOk; msg = skyCalMsg; };
    skyHooks.boxNow = [&](int& w, int& h) { w = roiWidth; h = roiHeight; };
    skyHooks.nudgeToEdge = [&](double frac) {
        const int W = preview.FrameWidthPx();
        return skyJogPx(frac * W / 2.0, 0.0);
    };
    skyHooks.park = [&] { requestPark("the sky run"); };
    skyHooks.parked = [&] {
        // A park that failed or was refused still ends the run: waiting
        // for it would hold the night open forever. The reason is logged.
        const auto ps = park.state();
        return ps == raduk::app::ParkController::State::Parked ||
               ps == raduk::app::ParkController::State::Failed ||
               ps == raduk::app::ParkController::State::Idle;
    };
    skyHooks.log = [&](const std::string& line) {
        // The controller's lines already start "[SKYRUN] ".
        Log("%s\n", line.c_str());
        slog.Mount("Sky run: %s", line.c_str());
    };
    std::string skyNight;
    std::string selfTestStamp;
    struct LoopBeat { std::chrono::steady_clock::time_point last{}; double maxGapMs = 0; };
    LoopBeat loopBeat;   // phase 195.2: set by the main loop below   // phase 195.0: the run's stamp, for its evidence
    skyHooks.writeResults = [&](const std::string& json) {
        const std::string dir = raduk::core::Paths::EnsureSub("field-results") + "\\" + skyNight;
        CreateDirectoryA(dir.c_str(), nullptr);
        const std::string path = dir + "\\results.json";
        const std::string tmp = path + ".tmp";
        if (FILE* f = fopen(tmp.c_str(), "wb")) {
            fwrite(json.data(), 1, json.size(), f);
            fclose(f);
            MoveFileExA(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING);
            Log("[SKYRUN] results: %s\n", path.c_str());
            // Phase 156.4: the hand-off is the owner's to start (it pushes and
            // starts Claude Code), so the app says the exact command.
            Log("[SKYRUN] to hand off: python tools\\sky_handoff.py \"%s\" --log \"%s\" --logs \"%s\" --rig \"%s\"\n",
                dir.c_str(), raduk::core::Paths::LogFile().c_str(), raduk::core::Paths::Logs().c_str(),
                raduk::core::RigConfig::PublicIniPath().c_str());
        } else {
            Log("[SKYRUN] could not write %s\n", path.c_str());
        }
        // Phase 195.0: a self-test's evidence. Beside results.json, and for a
        // sky night (never the emulator) in the outbox, laid out as the pull
        // request will carry it (195.3 opens it; until then
        // tools/report_confirm.py folds confirmations.json by hand).
        const auto& sup = skyRun.Supervisor();
        namespace st = raduk::core::selftest;
        st::Mode mode;
        if (!st::ParseMode(sup.Mode(), mode)) return;
        const std::string date = st::IsoDate(skyNight);
        const auto confs = st::Confirmations(sup.Plan(), sup.Emulator());
        auto writeFile = [&](const std::string& p, const std::string& text) {
            const std::string t = p + ".tmp";
            FILE* f = fopen(t.c_str(), "wb");
            if (!f) { Log("[SKYRUN] could not write %s\n", p.c_str()); return false; }
            fwrite(text.data(), 1, text.size(), f);
            fclose(f);
            return MoveFileExA(t.c_str(), p.c_str(), MOVEFILE_REPLACE_EXISTING) != 0;
        };
        writeFile(dir + "\\confirmations.json", st::ConfirmationsJson(confs, selfTestStamp, RADUK_VERSION_A, date, mode));
        if (sup.Emulator()) { Log("[SKYRUN] self-test on the emulator: no confirmations, nothing for a pull request\n"); return; }
        const std::string box = raduk::core::Paths::EnsureSub("selftest-outbox") + "\\" + selfTestStamp;
        CreateDirectoryA(box.c_str(), nullptr);
        CreateDirectoryA((box + "\\sky_confirmations.d").c_str(), nullptr);
        CreateDirectoryA((box + "\\sky_sessions.d").c_str(), nullptr);
        bool ok = writeFile(box + "\\results.json", json);
        ok = writeFile(box + "\\confirmations.json", st::ConfirmationsJson(confs, selfTestStamp, RADUK_VERSION_A, date, mode)) && ok;
        ok = writeFile(box + "\\sky_confirmations.d\\" + selfTestStamp + ".jsonl",
                       st::ConfirmationsJsonl(confs, selfTestStamp, RADUK_VERSION_A, date)) && ok;
        ok = writeFile(box + "\\sky_sessions.d\\" + selfTestStamp + ".json", st::SessionJson(date, RADUK_VERSION_A, mode)) && ok;
        Log("[SKYRUN] self-test evidence %s: %s (%d confirmations)\n", ok ? "queued" : "only partly queued",
            box.c_str(), (int)confs.size());
    };
    // 156.2b, the planet group: the guarded focuser, the AUTO FOCUS path,
    // RECORD, and the camera's exposure and gain.
    skyHooks.focuserPos = [&] { return focuser.IsOpen() ? focuser.GetPosition() : 0; };
    skyHooks.moveFocuser = [&](int t, std::string& why) {
        if (!focuser.IsOpen()) { why = "no focuser"; return false; }
        if (focuser.MoveTo(t)) return true;   // the travel guard (161.0a) and the trust check (157.0e)
        why = focuser.LastRefusal();
        return false;
    };
    skyHooks.focuserMoving = [&] { return focuser.IsOpen() && focuser.IsMoving(); };
    skyHooks.startAutofocus = [&](std::string& why) {
        if (!focuser.IsOpen()) { why = "no focuser"; return false; }
        if (core.afCtl.Busy()) { why = "autofocus is already running"; return false; }
        core.afCtl.Start();   // AE settles first, as with the button
        return true;
    };
    skyHooks.lastAutofocus = [&](int& seq, bool& ok, int& pos, std::string& msg) {
        seq = skyAfSeq.load();
        ok  = skyAfOk.load();
        pos = focuser.IsOpen() ? focuser.GetPosition() : 0;
        msg = ok ? "best focus" : "the sweep failed (the [AF] lines in the log say why)";
    };
    skyHooks.startRecording = [&](double sec, std::string& why) {
        if (capturer.IsRecording()) { why = "a recording is already running"; return false; }
        skyRec.active = true;
        doRecord();
        if (!capturer.IsRecording()) { why = "the recording did not start"; return false; }
        skyRec.until = core.Clock().Now() + sec;
        return true;
    };
    skyHooks.recording = [&] { return capturer.IsRecording(); };
    skyHooks.stopRecording = [&] { if (capturer.IsRecording()) endRecording(false, "sky run stopped"); };
    skyHooks.lastRecording = [&](int& seq, raduk::app::RecordingOutcome& o) {
        std::lock_guard<std::mutex> lk(skyRec.mx);
        seq = skyRec.seq;
        const raduk::core::DropReport d = capturer.LastDropReport();
        o = raduk::app::RecordingOutcome{};
        o.ok = skyRec.normal;
        o.frames = d.framesWritten;
        o.unexplained = d.unexplained;
        o.droppedSdk = d.droppedSdk;
        o.droppedBuffer = d.droppedBuffer;
        o.effectiveFps = d.effectiveFps;
        // No profile states an expected rate yet, so the rate is judged
        // against the camera's own steady rate (the median interval):
        // time lost beyond the counted drops shows as a shortfall. Not
        // judged when the exposure sets the rate.
        o.expectedFps = d.exposureLimited ? 0.0 : d.nominalFps;
        o.file = skyRec.path;
        o.why = skyRec.normal ? "" : "stopped before its length";
    };
    struct SkyCam { long exp = 0, gain = 0; bool ae = false; };
    SkyCam skyCam;
    skyHooks.saveCamera = [&] {
        skyCam.exp  = cam.GetControlValue(ControlId::ExposureUs);
        skyCam.gain = cam.GetControlValue(ControlId::Gain);
        skyCam.ae   = ae.IsAuto();
    };
    skyHooks.restoreCamera = [&] {
        cam.SetControlValue(ControlId::ExposureUs, skyCam.exp);
        cam.SetControlValue(ControlId::Gain, skyCam.gain);
        ae.SetAuto(skyCam.ae);
        Log("[SKYRUN] camera put back: exposure %ld us, gain %ld, AE %s\n", skyCam.exp, skyCam.gain, skyCam.ae ? "auto" : "manual");
    };
    skyHooks.setExposureUs = [&](int us) { ae.SetAuto(false); return cam.SetControlValue(ControlId::ExposureUs, us); };
    // Phase 195.2, the self-test's own tests: each the app's own path.
    skyHooks.pressStop = [&]() -> double {   // RECORD's STOP, exactly as the button
        const auto t0 = std::chrono::steady_clock::now();
        if (capturer.IsRecording()) doRecord();
        controls.ForceRecordButtonUpdate(capturer.IsRecording());
        return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    };
    skyHooks.flushing = [&] { return capturer.Flushing(); };
    skyHooks.bufferFill = [&]() -> double {
        const uint64_t total = capturer.BufferTotal();
        return total ? (double)capturer.BufferPending() / (double)total : 0.0;
    };
    skyHooks.loopGapMs = [&](bool reset) -> double {
        const double g = loopBeat.maxGapMs;
        if (reset) loopBeat.maxGapMs = 0;
        return g;
    };
    skyHooks.alignOn = [&](const sr::Target& t, std::string& why) {
        double ra = 0, dec = 0;
        if (!gotoPanel.LookupNow(t.name, ra, dec)) { why = t.name + " is not in the catalog"; return false; }
        if (!mount || !mount->IsConnected()) { why = "the mount is not connected"; return false; }
        doAlign(ra, dec, t.name);
        return true;
    };
    skyHooks.viewHeld = [&] { return preview.ViewScaleHeld(); };
    skyHooks.setAeAuto = [&](bool on) { ae.SetAuto(on); };
    skyHooks.aeSettled = [&] { return ae.Settled(); };
    skyHooks.aeBand = [&](double& lo, double& hi) {
        lo = ae.Config_().targetLo / 255.0;
        hi = ae.Config_().targetHi / 255.0;
    };
    skyHooks.exposureUsNow = [&] { return (int)cam.GetControlValue(ControlId::ExposureUs); };
    skyHooks.seeingScore = [&]() -> double { return lastAnalysis.valid ? lastAnalysis.seeingScore : NAN; };
    skyHooks.sharpness = [&]() -> double { return lastAnalysis.valid ? lastAnalysis.sharpnessPct : NAN; };
    skyHooks.setGain = [&](int g) { ae.SetAuto(false); return cam.SetControlValue(ControlId::Gain, g); };
    skyHooks.gainRange = [&](int& lo, int& hi) {
        ControlRange r;
        if (cam.GetControlRange(ControlId::Gain, r)) { lo = (int)r.min; hi = (int)r.max; }
        else { lo = hi = (int)cam.GetControlValue(ControlId::Gain); }   // unknown: hold the gain it has
    };
    skyHooks.highlightFrac = [&]() -> double {
        if (!lastAnalysis.valid || !lastAnalysis.targetFound) return NAN;
        return lastAnalysis.targetHighlightDN / 255.0;   // phase 140.1: the target's own highlight
    };
    // Phase 183: the stack test. The live stack is the preview's STACK
    // mode; the replay runs core/StackReplay.h on its own thread, because a
    // 30 s recording is thousands of frames and the UI thread drives the run.
    skyHooks.setLiveStack = [&](int depth, int sharpen) {
        using raduk::gui::DisplayFX;
        preview.SetDisplayFX(depth <= 0 ? DisplayFX::Normal : depth <= 3 ? DisplayFX::Stack3
                             : depth <= 5 ? DisplayFX::Stack5 : DisplayFX::Stack10);
        while (preview.SharpenLevel() != (sharpen & 3)) preview.CycleSharpen();
        wchar_t wbuf[32]; swprintf(wbuf, 32, L"[FX] %s", preview.DisplayFXLabel());
        controls.SetFXLabel(wbuf);
        return true;
    };
    skyHooks.liveStackStats = [&](double& live, double& stack, int& filled, bool& learning) {
        live = preview.QuickLookLive(); stack = preview.QuickLookStack();
        filled = preview.LiveStackFrames(); learning = preview.QuickLookLearning();
    };
    skyHooks.saveLiveStack = [&](std::string& files, std::string& why) {
        SYSTEMTIME st; GetLocalTime(&st);
        char base[512];
        snprintf(base, sizeof base, "%s\\selftest_%04d%02d%02d_%02d%02d%02d", controls.GetOutputDir().c_str(),
                 st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
        const std::string fits = std::string(base) + "_stack.fits", png = std::string(base) + "_stack.png";
        if (!preview.SaveLiveStack(toWide(png), fits, why)) return false;
        files = png + ", " + fits;
        return true;
    };
    struct SkyReplay { std::mutex mx; bool running = false, done = false; raduk::app::StackReplayOutcome out; };
    static SkyReplay skyReplay;   // static: the worker may outlive a stopped run
    skyHooks.startStackReplay = [&](const std::string& ser, std::string& why) {
        {
            std::lock_guard<std::mutex> lk(skyReplay.mx);
            if (skyReplay.running) { why = "a replay is already running"; return false; }
            skyReplay.running = true; skyReplay.done = false; skyReplay.out = {};
        }
        workers.Spawn([ser] {
            namespace sr = raduk::core::stackreplay;
            const sr::Options opt;
            const sr::Result r = sr::Run(ser, opt);
            raduk::app::StackReplayOutcome o;
            o.ok = r.ok; o.why = r.error;
            o.medianSingle = r.medianSingle; o.bestSingle = r.bestSingle;
            o.livePeak = r.livePeak; o.global = r.global;
            o.frames = (long long)r.frames; o.admitted = (long long)r.admitted;
            o.report = sr::Report(r, ser, opt);
            if (r.ok) {
                std::string base = ser;
                if (base.size() > 4) base.erase(base.size() - 4);
                std::ofstream(base + ".replay.csv") << sr::Csv(r);
                sr::WritePpm(base + ".replay-global-stack.ppm", r.globalRgb, r.width, r.height);
            }
            std::lock_guard<std::mutex> lk(skyReplay.mx);
            skyReplay.out = o; skyReplay.done = true; skyReplay.running = false;
        });
        return true;
    };
    skyHooks.stackReplayResult = [&](bool& done, raduk::app::StackReplayOutcome& out) {
        std::lock_guard<std::mutex> lk(skyReplay.mx);
        done = skyReplay.done; out = skyReplay.out;
    };
    skyRun.SetHooks(skyHooks);

    // Phase 187.1: the COLLIMATE tool (TOOLS > COLLIMATE...). The focuser
    // goes out from the last autofocus so a star is a ring, the shadow's
    // offset is measured live and drawn on the image, three eighth turns
    // teach the coach this scope's screws, then it says which to turn and
    // by how much until the shadow is within 0.05 of the radius. STOP or
    // DONE puts the focuser back. A ring off the middle is brought back by
    // PLANET LOCK's calibrated move, else by a GoTo back to the profile's
    // star through the sky run's guarded GoTo (limits and the Sun guard).
    raduk::gui::LinesWindow collimateWindow;
    collimateWindow.Create(window.Handle(), L"RadukCollimate", L"Collimate", 400, 300, 620, 380);
    raduk::app::CollimationHooks collHooks;
    collHooks.focuserPosition = [&](int& p) { return focuser.IsOpen() && focuser.TryGetPosition(p); };
    collHooks.moveFocuser = [&](int t) {
        if (!focuser.IsOpen()) return false;
        if (focuser.MoveTo(t)) return true;   // the travel guard (161.0a) and the trust check (157.0e)
        Log("[COLLIMATE] focuser move to %d refused: %s\n", t, focuser.LastRefusal().c_str());
        return false;
    };
    collHooks.focuserMoving = [&] { return focuser.IsOpen() && focuser.IsMoving(); };
    collHooks.lastFocus = [&](int& p) { p = collimateAfPos.load(); return p > 0; };
    collHooks.recentre = [&](double dx, double dy) -> std::string {
        if (skyJogPx(dx, dy)) return {};
        const auto* ap = profiles.Active();
        if (!ap || !TargetIsStar(ap->name) || !mount || !mount->IsConnected())
            return "no PLANET LOCK calibration and no star profile to GoTo";
        sr::Target t; t.name = ap->name; t.type = "star";
        std::string why;
        if (skyHooks.gotoTarget && skyHooks.gotoTarget(t, why)) return {};
        return why.empty() ? "the GoTo was refused" : why;
    };
    collHooks.log = [](const std::string& s) { Log("%s\n", s.c_str()); };
#ifdef RADUK_EMULATOR
    // The emulator's scope has three hidden screws; NEXT turns them as asked
    // (with a hand's error), and RADUK_EMU_COLLIMATION="hx,hy" sets the start.
    {
        char fb[48];
        float hx = 0.0f, hy = 0.0f;
        if (GetEnvironmentVariableA("RADUK_EMU_COLLIMATION", fb, sizeof(fb)) &&
            sscanf_s(fb, "%f,%f", &hx, &hy) == 2) {
            core.cam.SetCollimation(hx, hy);
            Log("[EMU] collimation: shadow starts %.3f,%.3f of the radius (RADUK_EMU_COLLIMATION)\n", hx, hy);
        }
        collHooks.hands = [&](int screw, double eighths) { core.cam.TurnCollimationScrew(screw, eighths); };
    }
#endif
    raduk::app::CollimationController collimate(collHooks);
    auto collimateSettings = [] {
        raduk::app::CollimationSettings s;
        s.defocusSteps = raduk::core::RigConfig::Get().collimateDefocusSteps;
        return s;
    };
    collimateWindow.SetButtonCallback([&](const std::string& id) {
        const double now = core.Clock().Now();
        Log("[COLLIMATE] %s\n", id.c_str());
        if (id == "START") { collimate.SetSettings(collimateSettings()); collimate.Start(now); }
        else if (id == "NEXT") collimate.Next(now);
        else if (id == "LEARN") collimate.LearnAgain(now);
        else if (id == "RECENTRE") collimate.Recentre(preview.FrameWidthPx(), preview.FrameHeightPx(), now);
        else if (id == "STOP") collimate.Stop(now);
        collimateWindow.Update(raduk::app::BuildCollimationView(collimate));
    });
    collimateWindow.Update(raduk::app::BuildCollimationView(collimate));
    // Phase 205.0: the rig model (TOOLS > RIG MODEL...). Read-only: it reads
    // telemetry.db on a read-only connection of its own, off the UI thread,
    // fits core/RigModel.h and shows each term with how much it rests on.
    // Nothing in the app acts on it.
    raduk::gui::LinesWindow rigModelWindow;
    rigModelWindow.Create(window.Handle(), L"RadukRigModel", L"Rig model", 420, 260, 760, 600);
    raduk::app::RigModelPanel::Io rigModelIo;
    rigModelIo.read = [](raduk::core::rigmodel::Inputs& in, std::string& why) {
        raduk::core::telemetry::SqliteReader reader(raduk::core::Paths::TelemetryDir() + "\\telemetry.db");
        if (!reader.Open(why)) return false;
        return raduk::core::rigmodel::Load(reader.AsQuery(), in, why);
    };
    rigModelIo.spawn = [&workers](std::function<void()> f) { return workers.Spawn(std::move(f)); };
    rigModelIo.clock = [] {
        const std::time_t t = std::time(nullptr);
        std::tm lt{};
        localtime_s(&lt, &t);
        char b[8];
        std::snprintf(b, sizeof b, "%02d:%02d", lt.tm_hour, lt.tm_min);
        return std::string(b);
    };
    raduk::app::RigModelPanel rigModel(rigModelIo);
    rigModelWindow.SetButtonCallback([&](const std::string& id) {
        if (rigModel.Press(id)) Log("[RIGMODEL] %s\n", id.c_str());
        rigModelWindow.Update(rigModel.View(raduk::core::CurrentTempUnit()));
    });
    // Phase 195.0: the sky self-test is the same run with a shape
    // (core/SelfTest.h): "hour", "night" or "one:<test>" from the window or
    // Dash. "all" or a group list is the sky run as before.
    int selfTestSel = 0;
    // 2026-12-06: what rig.ini's limits say now, for the self-test window's
    // setup lines and buttons (core/SkyRun.h SetupSteps).
    auto selfTestSetup = [&]() {
        const auto& rc = raduk::core::RigConfig::Get();
        sr::SetupState in;
        in.siteSet = rc.SiteIsSet();
        in.horizonText = rc.skyHorizon; in.slewAltMaxText = rc.skySlewAltMax;
        in.slewAzText = rc.skySlewAz;   in.parkText = rc.skyParkAltAz;
        return sr::SetupSteps(in);
    };
    auto startSkyRun = [&](const std::string& arg) {
        namespace st = raduk::core::selftest;
        {   // phase 200.0: never both at once
            std::lock_guard<std::mutex> lk(rigMx);
            if (rigCheck.phase() == raduk::app::RigCheckController::Phase::Running) {
                notifBar.NotifyWarn(L"Sky run not started: a rig check is running");
                Log("[SKYRUN] refused: a rig check is running\n");
                return;
            }
        }
        // 2026-12-06: a limit edited in rig.ini while the app runs counts now.
        raduk::core::RigConfig::RefreshSkyKeys();
        std::vector<std::string> groups;
        st::Mode mode = st::Mode::Hour;
        std::string oneId;
        const bool selfTest = st::ParseMode(arg, mode) || arg.rfind("one:", 0) == 0;
        if (arg.rfind("one:", 0) == 0) { mode = st::Mode::One; oneId = arg.substr(4); }
        if (selfTest) {
            const st::Schedule sch = st::MakeSchedule(mode, oneId,
                [](const std::string& id) { return raduk::app::SkyRunController::Built(id); });
            if (!sch.error.empty()) {
                notifBar.NotifyWarn(L"Self-test refused: " + std::wstring(sch.error.begin(), sch.error.end()));
                Log("[SKYRUN] self-test refused: %s\n", sch.error.c_str());
                return;
            }
            raduk::app::RunShape shape;
            shape.mode = st::ModeText(mode);
            shape.keepOrder = true;
            shape.parkAtEnd = mode != st::Mode::One;
            shape.loop = mode == st::Mode::Night;
            for (const auto& t : st::Catalog()) {
                shape.budgetSec.push_back({t.id, t.budgetMin * 60.0});
                shape.phases.push_back({t.id, st::PhasesOf(t)});
            }
            shape.notRun = st::NotRunEntries(sch);
            if (mode == st::Mode::Night)
                shape.nextCycle = [](const std::vector<std::string>& passed) {
                    const std::set<std::string> done(passed.begin(), passed.end());
                    return st::MakeSchedule(st::Mode::Night, "",
                        [](const std::string& id) { return raduk::app::SkyRunController::Built(id); },
                        st::kHourMin, done).run;
                };
            skyRun.SetShape(shape);
            groups = sch.run;
            Log("[SKYRUN] self-test %s: %d tests planned, about %d min\n", shape.mode.c_str(),
                (int)sch.run.size(), sch.plannedMin);
        } else {
            skyRun.ClearShape();
            if (arg.empty() || arg == "all") groups = { "planet", "jupiter", "moon", "solve", "tracking" };
            else groups = sr::ParseStarList(arg);   // a comma list, the same parser
        }
        SYSTEMTIME lt; GetLocalTime(&lt);
        {   char b[32];
            std::snprintf(b, sizeof(b), "%04d%02d%02d-%02d%02d%02d", lt.wYear, lt.wMonth, lt.wDay, lt.wHour, lt.wMinute, lt.wSecond);
            selfTestStamp = b; }
        skyNight = val::NightOf(lt.wYear, lt.wMonth, lt.wDay, lt.wHour);
#ifdef RADUK_EMULATOR
        const bool emulator = true;
#else
        const bool emulator = false;
#endif
        if (skyRun.Start(groups, raduk::core::RigConfig::Get().skyDarkSunAltDeg, emulator,
                         skyNight, RADUK_VERSION_A, core.Clock().Now())) {
            notifBar.NotifyInfo(L"Sky run started: waiting for the dark window");
        } else {
            std::string r;
            for (const auto& x : skyRun.Refusals()) r += (r.empty() ? "" : "; ") + x;
            // 2026-12-06: the toast was the whole list in one line and went
            // by; the window keeps every reason and says what to do.
            const size_t n = skyRun.Refusals().size();
            notifBar.NotifyWarn(L"Sky run not started: " + std::to_wstring(n) + (n == 1 ? L" thing" : L" things") +
                                L" to fix. The Sky self-test window lists what to do.");
            skyRunWindow.Show();
        }
    };
    // ── Phase 200.0: RIG CHECK, the gear with no sky ──────────
    // The owner (2026-12-12) watched the bench say it tested the EAF and
    // the mount while nothing on the scope moved: it runs simulators, by
    // design. RIG CHECK is the part that moves the real devices, from the
    // Sky self-test window, armed by the person at the scope. Each hook
    // is the path the app's own controls take: GO TO's guarded move, the
    // mount panel's jog, RECORD with its drop ledger. Results go to
    // field-results\<night>\rigcheck-<time>.json and never to the
    // self-test's outbox: a rig check confirms no sky item.
    namespace rcz = raduk::core::rigcheck;
    struct RigCam { long exp = 0, gain = 0; bool ae = false; };
    RigCam rigCam;
    std::string rigStamp, rigNight;
    bool rigJogging = false;
    raduk::app::RigCheckHooks rigHooks;
    rigHooks.devices = [&] {
        unsigned d = 0;
        if (cam.IsOpen()) d |= rcz::kCamera;
        if (focuser.IsOpen()) d |= rcz::kFocuser;
        if (mount && mount->IsConnected()) d |= rcz::kMount;
        return d;
    };
    rigHooks.cameraIdentity = [&] { return cam.IsOpen() ? raduk::core::DescribeIdentity(cam.Identity()) : std::string(); };
    rigHooks.framesSeen = [] { return g_rigFramesSeen.load(); };
    rigHooks.setExposureUs = [&](int us) { ae.SetAuto(false); return cam.SetControlValue(ControlId::ExposureUs, us); };
    rigHooks.exposureUs = [&] { return (long)cam.GetControlValue(ControlId::ExposureUs); };
    rigHooks.setGain = [&](long g) { ae.SetAuto(false); return cam.SetControlValue(ControlId::Gain, g); };
    rigHooks.gain = [&] { return (long)cam.GetControlValue(ControlId::Gain); };
    rigHooks.gainRange = [&](long& lo, long& hi) {
        ControlRange r;
        if (cam.GetControlRange(ControlId::Gain, r)) { lo = (long)r.min; hi = (long)r.max; }
        else lo = hi = 0;   // not known: the gain check says so
    };
    rigHooks.saveCamera = [&] {
        rigCam.exp  = cam.GetControlValue(ControlId::ExposureUs);
        rigCam.gain = cam.GetControlValue(ControlId::Gain);
        rigCam.ae   = ae.IsAuto();
    };
    rigHooks.restoreCamera = [&] {
        cam.SetControlValue(ControlId::ExposureUs, rigCam.exp);
        cam.SetControlValue(ControlId::Gain, rigCam.gain);
        ae.SetAuto(rigCam.ae);
        Log("[RIGCHECK] camera put back: exposure %ld us, gain %ld, AE %s\n", rigCam.exp, rigCam.gain, rigCam.ae ? "auto" : "manual");
    };
    rigHooks.sensorSize = [&](int& w, int& h) { w = cam.MaxWidth(); h = cam.MaxHeight(); };
    rigHooks.boxNow = [&](int& w, int& h) { w = roiWidth; h = roiHeight; };
    rigHooks.setBox = [&](int w, int h) {
        return applyFormat(w, h, roiBits, roiStartX + roiWidth / 2, roiStartY + roiHeight / 2, "rig check box");
    };
    // RECORD, ended at its length by the same watch as the sky run's
    // recordings (skyRec, in the readout block).
    rigHooks.startRecording = [&](double sec, std::string& why) {
        if (capturer.IsRecording()) { why = "a recording is already running"; return false; }
        skyRec.active = true;
        doRecord();
        if (!capturer.IsRecording()) { why = "the recording did not start"; return false; }
        skyRec.until = core.Clock().Now() + sec;
        return true;
    };
    rigHooks.recording = [&] { return capturer.IsRecording(); };
    rigHooks.stopRecording = [&] { if (capturer.IsRecording()) endRecording(false, "rig check stopped"); };
    rigHooks.lastRecording = [&](int& seq, raduk::app::RigRecording& o) {
        std::lock_guard<std::mutex> lk(skyRec.mx);
        seq = skyRec.seq;
        const raduk::core::DropReport d = capturer.LastDropReport();
        o = raduk::app::RigRecording{};
        o.ok = skyRec.normal;
        o.frames = d.framesWritten;
        o.unexplained = d.unexplained;
        o.file = skyRec.path;
        o.why = skyRec.normal ? "" : "stopped before its length";
    };
    rigHooks.cameraTempC = [&]() -> double { return cam.IsOpen() ? (double)cam.GetTemperatureC() : NAN; };
    rigHooks.focuserIdentity = [&] { return focuser.IsOpen() ? raduk::core::DescribeIdentity(focuser.Identity()) : std::string(); };
    rigHooks.focuserPos = [&] { return focuser.IsOpen() ? focuser.GetPosition() : 0; };
    rigHooks.focuserRangeMax = [&] { return focuser.IsOpen() ? focuser.GetMaxPosition() : 0; };
    rigHooks.focuserGuard = [&] { return focuser.IsOpen() ? focuser.MaxTravel() : 0; };
    rigHooks.moveFocuser = [&](int t, std::string& why) {   // GO TO's path: the travel guard and the trust check
        if (!focuser.IsOpen()) { why = "no focuser"; return false; }
        if (focuser.MoveTo(t)) return true;
        why = focuser.LastRefusal();
        return false;
    };
    rigHooks.focuserMoving = [&] { return focuser.IsOpen() && focuser.IsMoving(); };
    rigHooks.stopFocuser = [&] { if (focuser.IsOpen()) focuser.Stop(); };
    rigHooks.focuserTrusted = [&] { return focuser.PositionTrusted(); };
    rigHooks.mountIdentity = [&]() -> std::string {
        if (!mount) return {};
        std::string s = mount->ConnectionId();
        int ma = 0, mi = 0;
        if (mount->GetVersion(ma, mi)) s += "; firmware " + std::to_string(ma) + "." + std::to_string(mi);
        return s;
    };
    rigHooks.handControlWarning = [&] { return mount ? mount->HandControlWarning() : std::string(); };
    rigHooks.trackingMode = [&] {
        return mount && mount->TrackingModeKnown() ? std::string(IMount::TrackingModeName(mount->GetTrackingMode())) : std::string("unknown");
    };
    // The positions the readout block's poll thread reads (HOME's feed):
    // the motor counts where the mount has them, else its alt/az.
    rigHooks.axisRead = [&](double& az, double& alt, unsigned& seq) {
        std::lock_guard<std::mutex> lk(homeFeed.mx);
        seq = homeFeed.seq;
        if (homeFeed.eOk) { az = homeFeed.eAz; alt = homeFeed.eAlt; return true; }
        if (homeFeed.zOk) { az = homeFeed.zAz; alt = homeFeed.zAlt; return true; }
        return false;
    };
    // The mount panel's jog: SlewFixed at a preset, the tracker suspended
    // and the plate solve marked stale as for a hand jog.
    rigHooks.jog = [&](int axis, int dir, int preset) {
        if (!mount || !mount->IsConnected()) return false;
        { std::lock_guard<std::mutex> lk(homeMx); homeMoves.SetCause("rig check"); }
        if (!rigJogging) { suspendTrackerForJog(true); rigJogging = true; }
        slog.Mount("RIG CHECK: jog axis=%d dir=%d rate=%d", axis, dir, preset);
        return mount->SlewFixed(axis, dir > 0 ? 0 : 1, preset);
    };
    rigHooks.stopAxes = [&] {
        if (mount) mount->StopAxesAndWait(1500);
        if (rigJogging) { suspendTrackerForJog(false); rigJogging = false; }
    };
    rigHooks.degPerSec = [](int preset) { return raduk::core::JogRateArcsecPerSec(preset) / 3600.0; };
    rigHooks.cordWrapOver = [&] { return cordWrap.OverLimit(); };
    rigHooks.log = [&](const std::string& line) {
        Log("%s\n", line.c_str());
        slog.Mount("%s", line.c_str());
    };
    rigHooks.writeResults = [&](const std::string& json) {
        const std::string dir = raduk::core::Paths::EnsureSub("field-results") + "\\" + rigNight;
        CreateDirectoryA(dir.c_str(), nullptr);
        const std::string path = dir + "\\rigcheck-" + rigStamp + ".json";
        const std::string tmp = path + ".tmp";
        if (FILE* f = fopen(tmp.c_str(), "wb")) {
            fwrite(json.data(), 1, json.size(), f);
            fclose(f);
            MoveFileExA(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING);
            Log("[RIGCHECK] results: %s\n", path.c_str());
        } else {
            Log("[RIGCHECK] could not write %s\n", path.c_str());
        }
    };
    rigCheck.SetHooks(rigHooks);
    auto startRigCheck = [&]() {
        std::string busy;
        bool homeMoving = false;
        { std::lock_guard<std::mutex> lk(homeMx); homeMoving = homeCtl.moving(); }
        if (raduk::app::SkyRunActive(skyRun.phase())) busy = "a sky run is under way";
        else if (capturer.IsRecording()) busy = "a recording is running";
        else if (tracker.IsRunning()) busy = "PLANET LOCK is on; turn it off first";
        else if (core.afCtl.Busy()) busy = "autofocus is running";
        else if (homeMoving) busy = "HOME is moving the mount";
        else if (mount && mount->IsConnected() && mount->IsSlewing()) busy = "the mount is slewing";
        else if (autorun.Running() || moonMap.runner.Running() || darkRun.Running()) busy = "a sequence is running";
        if (!busy.empty()) {
            notifBar.NotifyWarn(L"RIG CHECK not started: " + raduk::core::ToWide(busy));
            Log("[RIGCHECK] refused: %s\n", busy.c_str());
            return;
        }
        SYSTEMTIME lt; GetLocalTime(&lt);
        {   char b[32];
            std::snprintf(b, sizeof(b), "%04d%02d%02d-%02d%02d%02d", lt.wYear, lt.wMonth, lt.wDay, lt.wHour, lt.wMinute, lt.wSecond);
            rigStamp = b; }
        rigNight = val::NightOf(lt.wYear, lt.wMonth, lt.wDay, lt.wHour);
#ifdef RADUK_EMULATOR
        const bool emulator = true;
#else
        const bool emulator = false;
#endif
        std::vector<std::string> ids;
        for (const auto& t : rcz::Catalog()) ids.push_back(t.id);
        std::lock_guard<std::mutex> lk(rigMx);
        if (rigCheck.Start(ids, emulator, rigStamp, rigNight, RADUK_VERSION_A, rcz::BenchSort(), core.Clock().Now())) {
            notifBar.NotifyInfo(L"RIG CHECK started: STOP or Esc halts it where it is");
        } else {
            std::string r;
            for (const auto& x : rigCheck.Refusals()) r += (r.empty() ? "" : "; ") + x;
            notifBar.NotifyWarn(L"RIG CHECK not started: " + raduk::core::ToWide(r));
        }
    };
    skyRunWindow.SetButtonCallback([&](const std::string& id) {
        if (id == "START") { Log("[SKYRUN] START from the app\n"); startSkyRun("all"); }
        if (id == "STOP")  { Log("[SKYRUN] STOP from the app\n"); rigAbort("STOP in the Sky self-test window"); skyRun.Stop(core.Clock().Now()); }
        // Phase 200.0: RIG CHECK's two buttons.
        if (id == "ARM") {
            std::lock_guard<std::mutex> lk(rigMx);
            const double now = core.Clock().Now();
            if (rigCheck.Armed(now)) { rigCheck.Disarm(); Log("[RIGCHECK] disarmed\n"); }
            else if (!raduk::app::SkyRunActive(skyRun.phase())) rigCheck.Arm(now);
        }
        if (id == "RIG") startRigCheck();
        // Phase 195.0: the self-test's buttons.
        if (id == "PREV")  selfTestSel = raduk::app::SelfTestWrap(selfTestSel - 1);
        if (id == "NEXT")  selfTestSel = raduk::app::SelfTestWrap(selfTestSel + 1);
        if (id == "ONE") {
            const std::string t = raduk::core::selftest::Catalog()[(size_t)raduk::app::SelfTestWrap(selfTestSel)].id;
            Log("[SKYRUN] ONE (%s) from the app\n", t.c_str());
            startSkyRun("one:" + t);
        }
        // 2026-12-06: the setup buttons. Each writes only what it says,
        // logs it, and says it on screen; rig.ini keeps the values.
        if (id == "LIMITS") {
            raduk::core::RigConfig::RefreshSkyKeys();
            auto& rc = raduk::core::RigConfig::Get();
            const std::string ini = raduk::core::RigConfig::PublicIniPath();
            std::string wrote;
            auto fill = [&](const char* key, std::string& field, const char* value) {
                if (!sr::IsBlank(field)) return;   // never replace a limit already set
                raduk::core::RigConfig::WriteOwn(key, value, ini);
                field = value;
                wrote += (wrote.empty() ? "" : ", ") + std::string(key) + "=" + value;
            };
            fill("SkyHorizon", rc.skyHorizon, sr::kStarterHorizon);
            fill("SkySlewAltMax", rc.skySlewAltMax, sr::kStarterSlewAltMax);
            fill("SkySlewAz", rc.skySlewAz, sr::kStarterSlewAz);
            if (wrote.empty()) {
                notifBar.NotifyInfo(L"LIMITS: the horizon and slew bounds are already set; change them in rig.ini");
            } else {
                Log("[SKYRUN] LIMITS wrote %s to %s\n", wrote.c_str(), ini.c_str());
                notifBar.NotifyInfo(L"LIMITS set in rig.ini: " + raduk::core::ToWide(wrote));
            }
        }
        if (id == "PARKHERE") {
            double alt = 0, az = 0;
            if (!mount || !mount->IsConnected() || !mount->GetAltAz(alt, az)) {
                notifBar.NotifyWarn(L"PARK HERE: the mount did not say where it points; connect it and try again");
                Log("[SKYRUN] PARK HERE: no position from the mount\n");
            } else {
                raduk::core::RigConfig::RefreshSkyKeys();
                char b[32];
                // Whole degrees; 359.6 rounds to 0, not to 360 (ParsePark refuses 360).
                const double azR = std::fmod(std::round(raduk::core::NormDeg360(az)), 360.0);
                std::snprintf(b, sizeof b, "%.0f:%.0f", azR, alt < 0 ? 0.0 : std::round(alt));
                sr::ParkPosition pp; std::string why;
                sr::Limits lim; skyLimits(lim);
                if (!sr::ParsePark(b, pp, why) || (lim.slewSet && !sr::ParkWithinBounds(pp, lim, &why))) {
                    notifBar.NotifyWarn(L"PARK HERE: not set, " + raduk::core::ToWide(why));
                    Log("[SKYRUN] PARK HERE refused at %s: %s\n", b, why.c_str());
                } else {
                    const std::string ini = raduk::core::RigConfig::PublicIniPath();
                    raduk::core::RigConfig::WriteOwn("SkyParkAltAz", b, ini);
                    raduk::core::RigConfig::Get().skyParkAltAz = b;
                    Log("[SKYRUN] PARK HERE wrote SkyParkAltAz=%s to %s\n", b, ini.c_str());
                    notifBar.NotifyInfo(L"PARK HERE: the park is now azimuth:altitude " + raduk::core::ToWide(b));
                }
            }
        }
        if (id == "HOUR")  { Log("[SKYRUN] HOUR from the app\n"); startSkyRun("hour"); }
        if (id == "NIGHT") { Log("[SKYRUN] NIGHT from the app\n"); startSkyRun("night"); }
    });

    // Shared by ESC and the MountController STOP button. Both must halt the
    // centroid-tracker correction thread, not just the active slews —
    // otherwise the guide loop restarts the mount within 250-500ms of the
    // user pressing STOP.
    auto doEmergencyStop = [&]() {
        raduk::gui::audio::Play(raduk::core::tone::Cue::Fault);   // 132.8
        homeAbort("emergency stop");   // phase 199.0: before anything else, so no rate follows the stop
        rigAbort("emergency stop");    // phase 200.0: halts where it is, nothing moves again
        // First, and it waits: anything below that stops the axes would
        // otherwise be undone by this thread's next rate.
        gotoPanel.StopSatellite("emergency stop");
        locate.Abort("emergency stop");   // phase 176.5
        chaseRun.on = false; locateCentre.on = false;   // 208.0: stays where STOP left it
        autorun.Abort("emergency stop");
        moonMap.Stop("emergency stop");   // phase 162
        darkRun.Stop("emergency stop");   // phase 173
        solveShot.Stop("emergency stop"); // phase 209.1: settings back, guiding released
        tputTest.Stop("emergency stop");  // phase 146.4
        nightPlan.Stop("emergency stop"); // phase 163
        park.Unpark("emergency stop");    // phase 156.2a: cancels a park slew
        // 2026-12-12: the survey and the mosaic issue their own GoTos from a
        // sequencer, so stopping the axes alone let the next GoTo start.
        gotoPanel.AbortSurvey();
        if (gotoPanel.MosaicRunning()) {
            gotoPanel.AbortMosaic();
            Log("[MOSAIC] stopped by the emergency stop\n");
        }
        skyRun.Abort("emergency stop", core.Clock().Now());   // and the run, without a park
        if (capturer.IsRecording()) {
            capturer.StopRecording(false);  // emergency stop - do not auto-stack
            usbMgr.SetCapturing(false);
        }
        core.afCtl.Cancel();                // Phase 9: stop any running AF scan
        controls.SetAutofocusRunning(false);
        tracker.Reset();  // stops all stages, joins correction thread
        controls.SetSkyMapLocked(false);
        // Phase 125, found by a scenario: the tracker stopped but PLANET
        // LOCK stayed lit, reading TRACKING over nothing. Phase 102 fixed
        // this for the panel's STOP and not for Escape.
        controls.SetPlanetLockState(false);
        controls.EmergencyStop();
        slog.Safety("EMERGENCY STOP");
        // Debt S5: STOP is also how a person lifts the mount's move lock (a
        // lost link or the watchdog), now that every automatic mover above
        // has been halted. Only while the mount answers again.
        if (mount && !mount->MoveLockReason().empty()) {
            if (mount->ClearMoveLock()) {
                Log("[SAFETY] Mount moves unlocked by STOP\n");
                notifBar.NotifyInfo(L"Mount moves unlocked. The mount answers again.");
            } else {
                Log("[SAFETY] Mount moves stay locked: the mount still does not answer\n");
                notifBar.NotifyWarn(L"Mount moves stay locked: the mount still does not answer. "
                                    L"Check its cable and power, then press Space or Esc again.");
            }
        }
    };
    window.SetEmergencyStopHandler(doEmergencyStop);

    // Re-register: the early wiring (before tracker callbacks existed) only
    // logged. MountController::EmergencyStop has already stopped both axes
    // by the time this fires; this adds the tracker/AF/recording shutdown.
    mountCtrl.SetEmergencyStopCallback([&]() {
        Log("[SAFETY] MountCtrl: STOP pressed\n");
        doEmergencyStop();
    });

    // ── Phase 176.5: LOCATE, and phase 208.0: CHASE ─────────────
    // Step-and-look at FULL resolution. Each step is a short GoTo to an
    // offset point (hand control's own slew, then tracking resumes): a fixed-
    // rate jog stopped by rate 0 switches that axis's tracking off on this
    // hand control (175.1), and a GoTo point is tied to the sky, so the
    // search does not drift while it settles and looks.
    //
    // 208.0 (the owner, 2026-12-19: "CHASE and LOCATE should work
    // together"): one button. After the planet has left the frame under
    // PLANET LOCK (a loss on record, no older than ChaseMaxAgeSec), LOCATE
    // chases it: the search starts where the last frames say it went and
    // runs along that path (core/ChaseSolve.h). Otherwise it searches round
    // the last GoTo's target, aimed by the last centred lock's offset when
    // one is fresh (208.1). Either way it goes back to the starting point and
    // looks there after every look (rig.ini LocateReturnHome: point, ring, off;
    // the owner, 2026-12-20: "After every look").
    locate.log = [&](const std::string& m) {
        Log("%s\n", m.c_str());
        slog.Mount("%s", m.c_str());
    };
    std::string locateRefusal;   // why moveTo last refused a point
    locate.lastRefusal = [&]() { return locateRefusal; };
    // Alt/az now -> J2000 for GoToRADec (NexStarMount takes J2000, 176.1).
    auto altAzToGoTo = [](double alt, double az, double& raJ, double& decJ) {
        double raD = 0, decD = 0, r = 0, d = 0;
        raduk::core::AltAzToRADecNow(alt, az, raD, decD);
        raduk::core::PrecessDateToJ2000(raD * 15.0, decD, raduk::core::CurrentJulianDate(), r, d);
        raJ = r / 15.0; decJ = d;
    };
    // The starting point's alt/az (where the hand control must point) now.
    auto locateCentreAltAz = [&](double& alt, double& az) -> bool {
        if (chaseRun.on && chaseRun.baseMount) {
            // The hand control's position near the loss, plus where the
            // planet was predicted to have gone from there.
            double a0 = 0, z0 = 0;
            altAzTrueNow(chaseRun.baseRa, chaseRun.baseDec, a0, z0);
            const auto P = raduk::core::PredictChase(chaseRun.loss, steadyNowS(), chaseRun.tune);
            const double c = std::cos(a0 * 3.14159265358979 / 180.0);
            alt = a0 + P.offY / 3600.0;
            az  = raduk::core::NormDeg360(z0 + P.offX / 3600.0 / (c > 0.05 ? c : 0.05));
            return true;
        }
        if (!lastGoTo.valid) return false;
        // The target where it really is now, aimed as a GoTo would be: the
        // alt-az model when it is applied, else the last centred lock's offset.
        double rJ = lastGoTo.raH, dJ = lastGoTo.decDeg;
        gotoPanel.LookupNow(lastGoTo.name, rJ, dJ);   // keeps the GoTo's own if not found
        double ta = 0, tz = 0;
        altAzTrueNow(rJ, dJ, ta, tz);
        alt = ta; az = tz;
        if (altAzModelOn) {
            std::lock_guard<std::mutex> lk(altAzMx);
            if (altAzModel.Active()) { altAzModel.MountForTrue(ta, tz, alt, az); return true; }
        }
        if (rigF("GoToLockOffset", 1.0) != 0.0) {
            std::lock_guard<std::mutex> lk(ptOffsetMx);
            ptOffset.Aim((double)std::time(nullptr), rigF("GoToLockOffsetMaxMin", 45.0) * 60.0, ta, tz, alt, az);
        }
        return true;
    };
    locate.moveTo = [&](double dx, double dy) -> bool {
        if (!mount || !mount->IsConnected()) return false;
        double alt0 = 0, az0 = 0;
        if (!locateCentreAltAz(alt0, az0)) return false;
        const double c = std::cos(alt0 * 3.14159265358979 / 180.0);
        const double alt = alt0 + dy;
        const double az  = raduk::core::NormDeg360(az0 + dx / (c > 0.05 ? c : 0.05));
        // The guards: horizon/altitude floor and slew bounds, and cord wrap.
        // 2026-12-06: with no horizon set, a flat floor (SkyRun.h
        // ForAttendedSearch); it refused every point before. The Sun guard
        // is in the mount proxy, for every GoTo.
        sr::Limits lim; skyLimits(lim);
        lim = sr::ForAttendedSearch(lim);
        std::string why;
        if (!sr::WithinLimits(lim, alt, az, &why)) { locateRefusal = why; return false; }
        const auto fc = cordWrap.ForecastSlewTo(az);
        if (fc.usable && fc.wouldExceed) { locateRefusal = "the cable would wrap past its limit"; return false; }
        double ra = 0, dec = 0;
        if (chaseRun.on && chaseRun.baseMount) {
            // In the hand control's own frame: its position near the loss,
            // moved by the change in alt/az (the round trip's error cancels).
            double a0 = 0, z0 = 0, r0 = 0, d0 = 0, r1 = 0, d1 = 0;
            altAzTrueNow(chaseRun.baseRa, chaseRun.baseDec, a0, z0);
            altAzToGoTo(a0, z0, r0, d0);
            altAzToGoTo(alt, az, r1, d1);
            double dra = r1 - r0;
            if (dra > 12.0) dra -= 24.0; else if (dra < -12.0) dra += 24.0;
            ra = std::fmod(chaseRun.baseRa + dra + 24.0, 24.0);
            dec = chaseRun.baseDec + (d1 - d0);
        } else {
            altAzToGoTo(alt, az, ra, dec);
        }
        if (!mount->GoToRADec(ra, dec)) { locateRefusal = "the mount did not take the GoTo"; return false; }
        cordWrap.NoteSlewTo(az);   // debt M4
        return true;
    };
    locate.moveDone = [&]() { return !mount || !mount->IsSlewing(); };
    // Phase 208.0: a frame that shows the planet while the mount slews (the
    // owner, 2026-12-20: "I saw Jupiter pass through a couple times on Locate
    // which is why I stopped it"). The move is cancelled, and the search goes
    // back to where the hand control says it points now, plus the planet's
    // offset in that frame when the lock's calibration is known.
    locate.cancelMove = [&]() { if (mount && mount->IsConnected()) mount->CancelGoTo(); };
    locate.seenWhileMoving = [&](raduk::core::LocatePoint& p) -> bool {
        if (!mount || !mount->IsConnected()) return false;
        double mr = 0, md = 0, a = 0, z = 0, a0 = 0, z0 = 0;
        if (!mount->GetRADec(mr, md) || !locateCentreAltAz(a0, z0)) return false;
        altAzTrueNow(mr, md, a, z);
        double dz = z - z0;
        if (dz > 180.0) dz -= 360.0; else if (dz < -180.0) dz += 360.0;
        p.dx = dz * std::cos(a0 * 3.14159265358979 / 180.0);
        p.dy = a - a0;
        p.ring = -1;
        const auto& ax = chaseRec.Axes();
        double sx = 0, sy = 0;
        bool withImage = false;
        if (lastAnalysis.valid && lastAnalysis.centroidValid && ax.valid) {
            const float ix = roiStartX + lastAnalysis.centroidX - cam.MaxWidth() * 0.5f;
            const float iy = roiStartY + lastAnalysis.centroidY - cam.MaxHeight() * 0.5f;
            if (ax.PlanetOffset(ix, iy, (float)a, sx, sy)) { p.dx += sx / 3600.0; p.dy += sy / 3600.0; withImage = true; }
        }
        Log("[LOCATE] planet in a frame mid-move: the hand control says alt %.3f az %.3f (%.2f, %.2f deg from the start)%s; "
            "centroid (%.0f, %.0f) SNR %.1f\n", a, z, p.dx - sx / 3600.0, p.dy - sy / 3600.0,
            withImage ? ", plus its place in the frame" : "", lastAnalysis.centroidX, lastAnalysis.centroidY, lastAnalysis.centroidSnr);
        return true;
    };
    // Phase 208.0: a loss fresh enough to chase, and how long ago.
    auto chaseReady = [&](double* ageSec) -> bool {
        double tLast = 0;
        const double now = steadyNowS();
        const bool lost = chaseRec.Lost(now, &tLast);
        if (ageSec) *ageSec = lost ? now - tLast : -1.0;
        return raduk::core::ChaseFresh(lost, lost ? now - tLast : -1.0, rigF("ChaseMaxAgeSec", raduk::core::kChaseMaxAgeSec));
    };
    auto locateCanStart = [&](std::string* why) -> bool {
        using G = raduk::core::LocateGate;
        G g;
        g.mountConnected = mount && mount->IsConnected();
        const bool chase = chaseReady(nullptr);
        g.haveTarget     = lastGoTo.valid || chase;
        if (g.mountConnected && lastGoTo.valid && !chase) {   // 2026-12-06: the target itself, through LOCATE's own guard
            double alt0 = 0, az0 = 0;
            altAzTrueNow(lastGoTo.raH, lastGoTo.decDeg, alt0, az0);
            sr::Limits lim; skyLimits(lim);
            std::string w;
            if (!sr::WithinLimits(sr::ForAttendedSearch(lim), alt0, az0, &w)) g.targetOutside = w;
        }
        g.slewing        = g.mountConnected && g.haveTarget && (locateCentre.on || mount->IsSlewing());   // a serial round-trip: only when it can matter
        g.runsWaiting    = runsBound.armed;
        const auto stg   = tracker.Stage();
        g.lockStage = stg == raduk::core::AcquisitionStage::Off ? G::Lock::Off
                    : (stg == raduk::core::AcquisitionStage::Searching && !tracker.AutoAdvancing())
                          ? G::Lock::PlainSearch : G::Lock::Busy;
        g.centroidInView = lastAnalysis.valid && lastAnalysis.centroidValid;
        g.recording      = capturer.IsRecording();
        g.autofocusBusy  = core.afCtl.Busy();
        return g.CanStart(why);
    };
    auto locateRestoreFrame = [&](const char* why) {
        if (!locateFrame.saved) return;
        locateFrame.saved = false;
        preview.HoldViewScale(0, 0);
        applyFormat(locateFrame.w, locateFrame.h, roiBits, locateFrame.cx, locateFrame.cy, why);
    };
    auto doLocate = [&]() {
        if (locate.Active()) { locate.Stop("LOCATE pressed again"); return; }   // 208.0: back to the start first
        std::string why;
        if (!locateCanStart(&why)) {
            notifBar.NotifyWarn(L"LOCATE: " + raduk::core::ToWide(why));
            return;
        }
        double lossAge = -1.0;
        const bool chase = chaseReady(&lossAge);
        raduk::core::ChaseLoss loss;
        double baseRa = 0, baseDec = 0;
        bool baseMount = false;
        if (chase) {
            loss = raduk::core::AnalyseLoss(chaseRec.Samples(), chaseRec.Axes(), chaseRec.Frame());
            baseMount = loss.ok && loss.axesKnown && chaseRec.MountNear(loss.tLast, 5.0, baseRa, baseDec);
            if (!baseMount && !lastGoTo.valid) {
                notifBar.NotifyWarn(L"LOCATE: the planet left the frame, but there is no calibration or hand control "
                                    L"position from then to chase it from - GoTo it first");
                return;
            }
        }
        if (tracker.Stage() != raduk::core::AcquisitionStage::Off) {
            // The post-GoTo search (or the one an abandon leaves) found
            // nothing; end it so Found can start the full acquisition from Off.
            Log("[LOCATE] ending the search PLANET LOCK left running (nothing in frame)\n");
            tracker.Reset();
            controls.SetSkyMapLocked(false);
        }
        // FULL first (the owner, 2026-11-28): the widest field per look.
        locateFrame.saved = true; locateFrame.restoreOnLock = false;
        locateFrame.w = roiWidth; locateFrame.h = roiHeight;
        locateFrame.cx = roiStartX + roiWidth / 2; locateFrame.cy = roiStartY + roiHeight / 2;
        preview.HoldViewScale(roiWidth, roiHeight);
        applyFormat(cam.MaxWidth(), cam.MaxHeight(), roiBits,
                    cam.MaxWidth() / 2, cam.MaxHeight() / 2, "LOCATE full");
        raduk::core::LocateSearch::Config c;
        const double asPx = raduk::core::RigConfig::Get().plateScaleArcsecPx;
        c.stepXDeg = 0.8 * cam.MaxWidth()  * asPx / 3600.0;
        c.stepYDeg = 0.8 * cam.MaxHeight() * asPx / 3600.0;
        c.timeLimitSec = rigF("LocateTimeLimitSec", 900.0);
        c.settleSec    = rigF("LocateSettleSec", 1.0);
        {
            const std::string h = rigS("LocateReturnHome", "point");
            c.returnHome = h == "ring"                ? raduk::core::LocateSearch::Config::Home::Ring
                         : (h == "off" || h == "0")      ? raduk::core::LocateSearch::Config::Home::Off
                                                         : raduk::core::LocateSearch::Config::Home::Point;
        }
        const double now = steadyNowS();
        std::vector<raduk::core::LocatePoint> pts;
        chaseRun.on = chase;
        locateCentre.on = false;
        if (chase) {
            chaseRun.baseMount = baseMount; chaseRun.baseRa = baseRa; chaseRun.baseDec = baseDec;
            chaseRun.loss = loss;
            chaseRun.tune.fallTauSec = rigF("ChaseFallTauSec", 3.0);
            const double maxDeg = rigF("ChaseMaxDeg", 1.5);
            c.maxRadiusDeg = maxDeg;
            raduk::core::ChasePrediction pr;
            double lastDx = 0, lastDy = 0;
            if (baseMount) {
                pr = raduk::core::PredictChase(loss, now, chaseRun.tune);
                lastDx = (loss.offX - pr.offX) / 3600.0; lastDy = (loss.offY - pr.offY) / 3600.0;
            } else {
                pr.sigAlongAs = pr.sigAcrossAs = 2.0 * chaseRun.tune.baseSigmaAs;   // round the target: no path to follow
            }
            pts = raduk::core::ChasePattern(pr, c.stepXDeg, c.stepYDeg, maxDeg, lastDx, lastDy, maxDeg);
            Log("[LOCATE] chase: the planet left %.0f s ago: %s\n", lossAge, loss.Summary().c_str());
            Log("[LOCATE] chase: %s; predicted %.2f, %.2f deg from where it was seen, %.0f\" x %.0f\" along x across "
                "the path; %zu look points within %.1f deg of the last sighting\n",
                baseMount ? "from the hand control's position at the loss" : "no position from then: round the GoTo's target",
                -lastDx, -lastDy, pr.sigAlongAs, pr.sigAcrossAs, pts.size(), maxDeg);
            notifBar.NotifyInfo(L"LOCATE: chasing the planet (" + raduk::core::ToWide(raduk::core::ChaseCauseName(loss.cause))
                                + L", left near the " + raduk::core::ToWide(loss.exitEdge) + L" edge)");
        } else {
            c.maxRadiusDeg = rigF("LocateMaxDeg", 1.0);
            // Nearest first, in rings, stretched along azimuth: on 2026-12-19
            // the hand control's azimuth crept ~0.015 deg a minute against the
            // sky all evening, so a miss is most often in azimuth.
            raduk::core::ChasePrediction rings;
            rings.dirX = 1.0; rings.dirY = 0.0;
            rings.sigAlongAs = 2.0 * c.stepXDeg * 3600.0; rings.sigAcrossAs = 0.0;
            pts = raduk::core::ChasePattern(rings, c.stepXDeg, c.stepYDeg, c.maxRadiusDeg, 0.0, 0.0,
                                            c.maxRadiusDeg * 1.4143);
            double a0 = 0, z0 = 0, ta = 0, tz = 0;
            locateCentreAltAz(a0, z0);
            altAzTrueNow(lastGoTo.raH, lastGoTo.decDeg, ta, tz);
            Log("[LOCATE] searching around %s: centre alt %.2f az %.2f (the target is at alt %.2f az %.2f), "
                "steps %.3f x %.3f deg, out to %.1f deg, %zu points, back to the centre %s, %.0f s at most\n",
                lastGoTo.name.c_str(), a0, z0, ta, tz, c.stepXDeg, c.stepYDeg, c.maxRadiusDeg, pts.size(),
                c.returnHome == raduk::core::LocateSearch::Config::Home::Ring ? "after each ring"
                : c.returnHome == raduk::core::LocateSearch::Config::Home::Off ? "never" : "after every look",
                c.timeLimitSec);
            notifBar.NotifyInfo(L"LOCATE: searching around " + raduk::core::ToWide(lastGoTo.name));
        }
        locate.StartPoints(c, std::move(pts), now);
    };
    mountCtrl.SetLocateCallback([&] { doLocate(); });
    window.SetReticleToggleHandler([&]()    { doReticle();          });
    window.SetClipToggleHandler([&]()       { preview.ToggleClip(); });
    window.SetQualityGraphToggleHandler([&]() { preview.ToggleQualityGraph(); });
    window.SetPauseHandler([&]() {
        if (!capturer.IsRecording()) return;
        capturer.TogglePause();
        bool paused = capturer.IsPaused();
        controls.SetPausedState(paused);
        slog.System(paused ? "Recording paused" : "Recording resumed");
        Log("[REC] %s\n", paused ? "PAUSED" : "RESUMED");
    });

    // Phase 23 — RGB Align: V key or panel button toggles, slider sets manual offset
    window.SetRGBAlignHandler([&]() {
        preview.ToggleRGBAlign();
        bool on = preview.RGBAlignEnabled();
        controls.SetRGBAlignActive(on);
        Log("[RGB] Align %s\n", on ? "ON" : "OFF");
    });
    controls.SetRGBAlignCallback([&]() {
        preview.ToggleRGBAlign();
        bool on = preview.RGBAlignEnabled();
        controls.SetRGBAlignActive(on);
        Log("[RGB] Align %s\n", on ? "ON" : "OFF");
    });

    // Phase 25: B key and panel button cycle Display FX
    auto doFXCycle = [&]() {
        preview.CycleDisplayFX();
        const wchar_t* lbl = preview.DisplayFXLabel();
        wchar_t wbuf[32]; swprintf(wbuf, 32, L"[FX] %s", lbl);
        controls.SetFXLabel(wbuf);
        Log("[FX] %ls\n", lbl);
    };
    window.SetFXCycleHandler([&]() { doFXCycle(); });
    // Phase 183.1b: Shift+B steps the live stack's wavelet sharpening.
    window.SetSharpenCycleHandler([&]() {
        preview.CycleSharpen();
        Log("[FX] %ls\n", preview.SharpenLabel());
    });
    {
        // rig.ini: LiveStackExponential=1 weights new frames (SharpCap's
        // way) instead of a ring; LiveStackGains=g1,...,g6 is the HIGH step.
        const std::string ini = raduk::core::RigConfig::PublicIniPath();
        const bool expo = GetPrivateProfileIntA("Rig", "LiveStackExponential", 0, ini.c_str()) != 0;
        char gbuf[128] = {};
        GetPrivateProfileStringA("Rig", "LiveStackGains", "", gbuf, sizeof gbuf, ini.c_str());
        raduk::core::livestack::Gains g{};
        const bool custom = gbuf[0] && raduk::core::livestack::ParseGains(gbuf, g);
        if (gbuf[0] && !custom) Log("[FX] LiveStackGains=%s ignored: six numbers from 0 to 10, comma-separated\n", gbuf);
        preview.SetLiveStackOptions(expo, 0.1f, custom ? &g : nullptr);
    }

    // Phase 183.7: recordings move from the capture folder (fast tier) to
    // rig.ini's ArchiveFolder (slow tier), verified before the original
    // is freed, never while a recording runs or its buffer drains. The
    // retention is the owner's: ArchiveKeep=all (default) or best N, the
    // best N% of each SER plus a 16-bit stack. ArchiveAfterMinutes (30)
    // leaves a fresh recording where STACK, Shift+K and PLAY expect it.
    // Off when ArchiveFolder is empty. core/TierMover.h.
    raduk::core::tiermover::Worker archiveMover;
    {
        namespace tm = raduk::core::tiermover;
        const std::string ini = raduk::core::RigConfig::PublicIniPath();
        char abuf[MAX_PATH] = {}, kbuf[64] = {};
        GetPrivateProfileStringA("Rig", "ArchiveFolder", "", abuf, sizeof abuf, ini.c_str());
        GetPrivateProfileStringA("Rig", "ArchiveKeep", "all", kbuf, sizeof kbuf, ini.c_str());
        const int afterMin = GetPrivateProfileIntA("Rig", "ArchiveAfterMinutes", 30, ini.c_str());
        std::string slow = abuf;
        while (!slow.empty() && (slow.back() == ' ' || slow.back() == '\\' || slow.back() == '/')) slow.pop_back();
        while (!slow.empty() && slow.front() == ' ') slow.erase(slow.begin());
        tm::Config ac;
        ac.slowRoot = slow;
        ac.fastRoot = controls.GetOutputDir();
        ac.minAgeSec = std::max(2, afterMin) * 60;
        if (!tm::ParsePolicy(kbuf, ac.policy))
            Log("[ARCHIVE] ArchiveKeep=%s ignored: all, or best N with N from 1 to 90; keeping every raw frame\n", kbuf);
        if (!slow.empty()) {
            if (tm::SameDrive(ac.fastRoot, slow)) {
                Log("[ARCHIVE] off: ArchiveFolder %s is on the capture drive %s\n", slow.c_str(),
                    raduk::core::VolumeOf(slow).c_str());
                notifBar.NotifyWarn(L"Archive mover off: the archive folder is on the same drive as the capture folder.");
            } else {
                archiveMover.Start(ac, 60);
                Log("[ARCHIVE] on: %s -> %s, %s, files older than %d min\n", ac.fastRoot.c_str(), slow.c_str(),
                    tm::PolicyText(ac.policy).c_str(), ac.minAgeSec / 60);
            }
        }
    }
    window.SetStackLastHandler([&]() { doStackFile(capturer.LastFilePath()); });
    toolbar.SetStackCallback([&]() { doStackFile(capturer.LastFilePath()); });

    // Phase 106: Shift+K, the last recording in whatever Windows opens
    // that kind of file with. The association is the configuration, so
    // the app needs no setting per viewer, and a FITS and a SER can go
    // to different programs without it knowing either.
    window.SetOpenLastHandler([&]() {
        const std::string path = capturer.LastFilePath();
        if (path.empty()) {
            notifBar.NotifyInfo(L"No finished recording to open yet");
            return;
        }
        const HINSTANCE r = ShellExecuteW(nullptr, L"open", toWide(path).c_str(),
                                          nullptr, nullptr, SW_SHOWNORMAL);
        if ((INT_PTR)r <= 32) {
            Log("[OPEN] ShellExecute %d: %s\n", (int)(INT_PTR)r, path.c_str());
            notifBar.NotifyWarn(L"Could not open it - no program is set for "
                                L"this file type in Windows");
            return;
        }
        Log("[OPEN] %s\n", path.c_str());
    });
    controls.SetFXCycleCallback([&]() { doFXCycle(); });

    // ── Phase 12b: the advisory loop ──────────────────────────
    // Watches and occasionally remarks, where the chat panel answers
    // when asked. It is handed text and gives back text: it holds no
    // reference to the camera, mount, focuser or capturer, so it cannot
    // act on the rig whatever the model says. Advice is surfaced in the
    // notification bar, which is already the place transient remarks go.
    static raduk::core::AdvisoryLoop advisory;
    advisory.SetIntervalSeconds(raduk::core::RigConfig::Get().advisoryIntervalS);
    advisory.SetEnabled(raduk::core::RigConfig::Get().advisoryEnabled);
    advisory.SetLogger([](const std::string& m) {
        Log("[ADVISORY] %s\n", m.c_str());
    });
    advisory.SetOnAdvice([&](const std::string& text) {
        std::wstring w(text.begin(), text.end());   // model output is ASCII
        notifBar.NotifyInfo(L"Advice: " + w);
        slog.System("Advisory: %s", text.c_str());
    });
    if (advisory.Enabled())
        Log("[ADVISORY] Enabled from rig.ini, every %ds\n",
            advisory.IntervalSeconds());

    auto doAdvisoryToggle = [&]() {
        const bool on = !advisory.Enabled();
        advisory.SetEnabled(on);
        auto& rg = raduk::core::RigConfig::Get();
        rg.advisoryEnabled = on;
        rg.Save();
        Log("[ADVISORY] %s (saved)\n", on ? "ON" : "OFF");
        if (on && !raduk::core::AIAssistant::IsOllamaRunning())
            notifBar.NotifyWarn(L"Advice on, but Ollama is not running");
        else
            notifBar.NotifyInfo(on ? L"Advice on - occasional suggestions"
                                   : L"Advice off");
    };
    window.SetAdvisoryToggleHandler([&]() { doAdvisoryToggle(); });

    // ── Phases 27 & 28: dark and flat frames ──────────
    // Masters are built here from the live camera rather than loaded
    // from a PNG as the specs suggested: a PNG is debayered 8-bit RGB,
    // which has already been through the pass this correction has to
    // happen before. See CalibrationFrames.h.
    static raduk::core::CalibrationFrames calib;
    preview.SetCalibration(&calib);

    // Kept beside the captures, so a master found next launch is the
    // one belonging to this rig rather than a stale file in AppData.
    auto calPath = [&](bool dark) {
        std::string d = controls.GetOutputDir();
        if (!d.empty() && d.back() != '\\' && d.back() != '/') d += "\\";
        return d + (dark ? "master_dark.cal" : "master_flat.cal");
    };

    auto calStatus = [&]() {
        wchar_t buf[160];
        if (calib.Building()) {
            swprintf(buf, 160, L"Cal: averaging %d/%d frames",
                     calib.BuildProgress(), calib.BuildTarget());
            controls.SetCalStatus(buf);
            return;
        }
        // Says which masters exist AND whether they are actually being
        // applied. A master that does not fit the current format is
        // loaded but doing nothing, and reporting that as "on" is the
        // one thing this label must never do.
        const char* dp = calib.DarkProblem(roiWidth, roiHeight, roiBits,
                                           (int)cam.GetControlValue(ControlId::Gain),
                                           cam.GetControlValue(ControlId::ExposureUs) / 1000.0);
        const char* fp = calib.FlatProblem(roiWidth, roiHeight, roiBits);
        if (!calib.HasDark() && !calib.HasFlat()) {
            controls.SetCalStatus(L"Cal: none - DARK or FLAT to build");
            return;
        }
        // "ON" means the correction is running; a reason in brackets is a
        // warning that it is running anyway. "off" means it is not. The
        // first version printed the warning alone, which read as off.
        const bool dOn = calib.DarkApplies(roiWidth, roiHeight, roiBits);
        const bool fOn = calib.FlatApplies(roiWidth, roiHeight, roiBits);
        auto part = [](const wchar_t* name, bool have, bool on,
                       const char* why) -> std::wstring {
            if (!have) return L"";
            std::wstring t = L" "; t += name;
            if (on) {
                t += L" ON";
                // Geometry fits, so it is applied, but something else
                // differs and the result will be imperfect.
                if (why) { t += L"("; t += std::wstring(why, why + strlen(why));
                           t += L")"; }
            } else {
                t += L" off(";
                t += why ? std::wstring(why, why + strlen(why)) : L"unusable";
                t += L")";
            }
            return t;
        };
        std::wstring t = L"Cal:";
        t += part(L"dark", calib.HasDark(), dOn, dp);
        t += part(L"flat", calib.HasFlat(), fOn, fp);
        controls.SetCalStatus(t);
        // Logged as well as shown: the label lives in a section that
        // starts collapsed, and "loaded but not applied" is the state
        // most worth knowing, because the picture is uncorrected while
        // a master exists.
        Log("[CAL] dark=%s%s%s flat=%s  (format %dx%d %d-bit)\n",
            !calib.HasDark() ? "none"
                : (dOn ? (dp ? "APPLIED-with-warning" : "APPLIED")
                       : "NOT-APPLIED"),
            dp ? " - " : "", dp ? dp : "",
            !calib.HasFlat() ? "none"
                : (fOn ? (fp ? "APPLIED-with-warning" : "APPLIED")
                       : "NOT-APPLIED"),
            roiWidth, roiHeight, roiBits);
    };

    // A dark needs the light blocked and a flat needs an evenly lit
    // field; neither can be checked from here, so both say what they
    // need rather than assuming the user knew.
    auto beginCal = [&](bool dark) {
        if (!cam.IsOpen()) return;
        if (capturer.IsRecording()) {
            notifBar.NotifyWarn(L"Finish the recording before building a master");
            return;
        }
        if (calib.Building()) { calib.Abort();
            notifBar.NotifyInfo(L"Master build cancelled"); calStatus(); return; }
        calib.Begin(dark, roiWidth, roiHeight, roiBits,
                    (int)cam.GetControlValue(ControlId::Gain),
                    cam.GetControlValue(ControlId::ExposureUs) / 1000.0,
                    cam.GetTemperatureC(), 32);
        notifBar.NotifyInfo(dark
            ? L"Building master dark - cover the telescope now (32 frames)"
            : L"Building master flat - point at an evenly lit surface (32 frames)");
        Log("[CAL] Building master %s: %dx%d %d-bit gain=%d exp=%.2fms\n",
            dark ? "dark" : "flat", roiWidth, roiHeight, roiBits,
            (int)cam.GetControlValue(ControlId::Gain),
            cam.GetControlValue(ControlId::ExposureUs) / 1000.0);
        calStatus();
    };
    controls.SetCaptureFormatIndex((int)capturer.Config().format);
    controls.SetCaptureFormatCallback([&](int index) {
        const CaptureFormat f = (index == 1) ? CaptureFormat::FITS
                              : (index == 2) ? CaptureFormat::AVI : CaptureFormat::SER;
        // Phase 147: say it now, not at RECORD, when the camera is in
        // 16-bit and AVI cannot hold it.
        {
            const std::string no = raduk::core::CaptureFormatRefusal(f, roiBits);
            if (!no.empty()) notifBar.NotifyWarn(raduk::core::ToWide(no));
        }
        auto& rig = raduk::core::RigConfig::Get();
        rig.captureFormat = raduk::core::CaptureFormatName(f);
        rig.SaveCaptureFormat();
        // A run under way keeps the format it opened with. The next one,
        // from any route into a recording, takes this.
        if (!capturer.IsRecording()) {
            CaptureConfig cfg = capturer.Config();
            cfg.format = f;
            capturer.SetConfig(cfg);
        }
    });

    // ── Phase 148: TAKE TIFF ─────────────────────────────────────
    // One picture: the first frame whose exposure midpoint is after the
    // press, written by core/TiffWriter.h when the main loop sees it.
    // Never while a video records (the owner, 2026-12-15): the button
    // greys out, and a request still waiting when a recording starts
    // is dropped. Written on this thread: a still is a few MB, taken
    // with no recording running, so the cost is one late preview frame.
    struct TiffRequest {
        bool      pending = false;
        uint64_t  afterUs = 0;       // the press, on the frames' clock
        ULONGLONG askedAt = 0;
        ULONGLONG waitMs  = 0;
    } tiffReq;
    controls.SetTiffMode(raduk::core::RigConfig::Get().stillMode == "rgb" ? 1 : 0);
    controls.SetTiffModeCallback([&](int mode) {
        auto& rig = raduk::core::RigConfig::Get();
        rig.stillMode = mode == 1 ? "rgb" : "raw";
        rig.SaveStillMode();
    });
    controls.SetTakeTiffCallback([&]() {
        if (capturer.IsRecording()) {
            notifBar.NotifyWarn(L"TAKE TIFF waits until the recording ends");
            return;
        }
        if (!cam.IsOpen()) {
            notifBar.NotifyWarn(L"TAKE TIFF needs the camera running");
            return;
        }
        const double expMs = cam.GetControlValue(ControlId::ExposureUs) / 1000.0;
        tiffReq.pending = true;
        tiffReq.afterUs = Timestamp::Now();
        tiffReq.askedAt = GetTickCount64();
        tiffReq.waitMs  = 5000 + (ULONGLONG)(3.0 * (expMs > 0 ? expMs : 0));
        controls.SetTiffLast(L"Taking the next frame...");
        Log("[TIFF] Taking the next frame (exposure %.2f ms)\n", expMs);
    });
    auto takeTiffFrom = [&](const FrameSlot& fr) {
        namespace tf = raduk::core::tiff;
        tf::Picture raw;
        const bool rgb24 = fr.imgType == ImageType::Rgb24;
        raw.width = (int)fr.width; raw.height = (int)fr.height;
        raw.bits = (!rgb24 && fr.bitDepth == 16) ? 16 : 8;
        raw.channels = rgb24 ? 3 : 1;
        if (!fr.data || fr.dataSize < raw.Bytes()) {
            notifBar.NotifyError(L"\u2716 TAKE TIFF: the frame was incomplete, nothing saved");
            controls.SetTiffLast(L"Not saved: the frame was incomplete");
            Log("[TIFF] Frame of %zu bytes is short of %zu, nothing saved\n", fr.dataSize, raw.Bytes());
            return;
        }
        raw.data.assign(fr.data, fr.data + raw.Bytes());
        if (rgb24)   // the camera sends B, G, R
            for (size_t i = 0; i + 2 < raw.data.size(); i += 3) std::swap(raw.data[i], raw.data[i + 2]);
        const CameraInfo ci = cam.Describe();
        tf::StillMode mode = controls.GetTiffMode() == 1 ? tf::StillMode::Rgb : tf::StillMode::Raw;
        tf::Picture pic;
        if (rgb24) {
            mode = tf::StillMode::Rgb;
            pic = std::move(raw);
        } else if (mode == tf::StillMode::Rgb && ci.bayer != BayerPattern::None) {
            pic = tf::DebayerBilinear(raw, ci.bayer);
        } else {
            if (mode == tf::StillMode::Rgb)
                notifBar.NotifyInfo(L"A mono camera has no colour to debayer: the TIFF is RAW");
            mode = tf::StillMode::Raw;
            pic = std::move(raw);
        }
        tf::StillInfo si;
        si.target     = outputTarget();
        si.exposureMs = cam.GetControlValue(ControlId::ExposureUs) / 1000.0;
        si.gain       = (double)cam.GetControlValue(ControlId::Gain);
        si.bayer      = BayerName(ci.bayer);
        si.mode       = mode;
        si.camera     = ci.name;
        si.utc        = time(nullptr);
        {
            const float t = cam.GetTemperatureC();
            if (std::isfinite(t) && t > -100.0f && t < 100.0f) si.sensorTempC = t;
        }
        std::string outDir = controls.GetOutputDir();
        std::string prefix = controls.GetFilePrefix();
        if (outDir.empty()) outDir = raduk::core::Paths::Captures();
        CreateDirectoryA(outDir.c_str(), nullptr);
        std::tm lt{};
        const time_t nowT = time(nullptr);
        localtime_s(&lt, &nowT);
        const std::string name = tf::StillFileName(prefix, lt, pic.width, pic.height, pic.bits, mode,
            [&](const std::string& n) {
                return GetFileAttributesA((outDir + "\\" + n).c_str()) != INVALID_FILE_ATTRIBUTES;
            });
        const std::string path = outDir + "\\" + name;
        std::string why;
        if (!name.empty() && tf::WriteFile(path, tf::Build(pic, si), why)) {
            const std::wstring wname = raduk::core::ToWide(name);
            notifBar.NotifyInfo(L"\u2714 TIFF saved: " + wname, raduk::core::ToWide(outDir));
            controls.SetTiffLast(L"Saved " + wname);
            slog.System("TIFF still: %s", path.c_str());
            Log("[TIFF] %s  %dx%d %d-bit %s\n", path.c_str(), pic.width, pic.height, pic.bits,
                tf::StillModeName(mode));
        } else {
            if (why.empty()) why = "no free file name";
            notifBar.NotifyError(L"\u2716 TAKE TIFF failed: " + raduk::core::ToWide(why));
            controls.SetTiffLast(L"Not saved: " + raduk::core::ToWide(why));
            Log("[TIFF] Not saved: %s\n", why.c_str());
        }
    };

    controls.SetCalDarkCallback([&]() { beginCal(true);  });
    controls.SetCalFlatCallback([&]() { beginCal(false); });
    controls.SetCalClearCallback([&]() {
        calib.Abort(); calib.ClearDark(); calib.ClearFlat();
        DeleteFileA(calPath(true).c_str());
        DeleteFileA(calPath(false).c_str());
        Log("[CAL] Cleared both masters\n");
        notifBar.NotifyInfo(L"Calibration cleared");
        calStatus();
    });

    // Whatever was built last night still applies tonight if the
    // format and settings match, and CalibrationFrames says so.
    if (calib.LoadMaster(calPath(true)))
        Log("[CAL] Loaded master dark (%d frames averaged)\n",
            calib.DarkMeta().averaged);
    if (calib.LoadMaster(calPath(false)))
        Log("[CAL] Loaded master flat (%d frames averaged)\n",
            calib.FlatMeta().averaged);
    calStatus();

    // ── Phase 37: display stretch ───────────────────
    // Black and white points on the DISPLAY. This is the control that
    // lets a faint target be seen without touching gain or exposure,
    // which would change what gets recorded.
    // Phase 140.3: the stretch chosen from the target, on by default.
    // Display only; the sliders, L, or turning it off hand it back.
    bool autoStretch = true;
    auto stretchStatus = [&]() {
        wchar_t b[96];
        if (autoStretch && preview.StretchEnabled())
            swprintf(b, 96, L"Stretch: auto %d-%d (Shift+L)", preview.StretchBlack(),
                     preview.StretchWhite());
        else if (!preview.StretchEnabled())
            swprintf(b, 96, L"Stretch: off (L)");
        else if (!preview.StretchActive())
            swprintf(b, 96, L"Stretch: on, 0-255 (no effect)");
        else
            swprintf(b, 96, L"Stretch: %d-%d", preview.StretchBlack(),
                     preview.StretchWhite());
        controls.SetStretchLabel(b);
    };
    controls.SetStretchCallback([&](int black, int white) {
        // A hand on the sliders takes the stretch back from 140.3's auto.
        autoStretch = false;
        preview.SetStretchAuto(false);
        preview.SetStretch(black, white);
        // Moving a slider implies wanting to see the effect; requiring a
        // separate switch-on would just look broken.
        if (!preview.StretchEnabled() && preview.StretchActive())
            preview.SetStretchEnabled(true);
        // Read back: SetStretch keeps the window at least 4 wide, so the
        // sliders must follow what it decided rather than what was asked.
        controls.SetStretchPoints(preview.StretchBlack(),
                                  preview.StretchWhite());
        stretchStatus();
    });
    auto doStretchToggle = [&]() {
        preview.SetStretchEnabled(!preview.StretchEnabled());
        if (!preview.StretchEnabled()) { autoStretch = false; preview.SetStretchAuto(false); }
        Log("[STRETCH] %s (%d-%d)\n",
            preview.StretchEnabled() ? "ON" : "OFF",
            preview.StretchBlack(), preview.StretchWhite());
        stretchStatus();
    };
    window.SetStretchToggleHandler([&]() { doStretchToggle(); });
    window.SetAutoStretchToggleHandler([&]() {
        autoStretch = !autoStretch;
        preview.SetStretchAuto(autoStretch);
        if (!autoStretch) preview.SetStretchEnabled(false);
        Log("[STRETCH] auto %s\n", autoStretch ? "ON" : "OFF");
        notifBar.NotifyInfo(autoStretch
            ? L"Display stretch from the planet: on (the recording is not changed)"
            : L"Display stretch from the planet: off");
        stretchStatus();
    });
    stretchStatus();

    // Phase 26: N key and panel button toggle Night Vision Mode
    auto doNightVision = [&]() {
        preview.ToggleNightVision();
        bool on = preview.NightVisionOn();
        // Phase 26: the chrome follows the preview. Theme holds the mode
        // as process state because the painting code is spread across
        // seventeen files; bumping it invalidates every cached brush and
        // pen, which is what makes a toggle actually repaint.
        raduk::gui::Theme::SetNightVision(on);
        controls.SetNightVisionActive(on);
        controls.ForceRepaint();
        // Every OTHER window as well, which is what was missing.
        //
        // Theme::NV is evaluated at paint time, so these windows had the
        // right colours available all along -- nobody ever told them to
        // paint. The control panel got a ForceRepaint and the rest were
        // left showing whatever they last drew, so on a multi-screen
        // desk an entire monitor of panels stayed in day colours while
        // the main screen went red.
        //
        // RDW_ALLCHILDREN matters: these panels are built from Win32
        // child controls whose colours come from WM_CTLCOLOR*, and
        // repainting only the parent would leave every edit box and
        // button behind.
        //
        // D3: every window we own, not every window in the layout
        // roster. The object info popup, the ADC tool and the share
        // view are all ours and none of them had a line in that list,
        // so each stayed in day colours until something else happened
        // to invalidate it.
        //
        // D2: re-tint the stock controls BEFORE the repaint, so the
        // list views and tab strips come back in the new mode rather
        // than a frame late. Title bars are not touched here -- they
        // are dark in either mode.
        styleChrome();
        for (HWND hwnd : ourWindows())
            RedrawWindow(hwnd, nullptr, nullptr,
                         RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN |
                         RDW_UPDATENOW);
        // Persist immediately rather than at shutdown: the app can be
        // killed at the mount, and losing this setting means the next
        // launch blinds you in the dark.
        auto& rg = raduk::core::RigConfig::Get();
        rg.nightVision = on;
        rg.Save();
        Log("[NIGHT] Night Vision %s (saved)\n", on ? "ON" : "OFF");
    };
    preview.SetShowOverlays(raduk::core::RigConfig::Get().overlayTelemetry);

    // Phase 132.4: interface motion, from rig.ini UiMotion.
    raduk::gui::Theme::Motion::SetOn(raduk::core::RigConfig::Get().uiMotion);
    // Phase 132.8: tones for record start, stop and fault. Off unless
    // rig.ini AudioCues=1. Faults are the bar's error level and the
    // emergency stop; start and stop are read off the recording state
    // below, so every route into a recording is covered.
    raduk::gui::audio::SetOn(raduk::core::RigConfig::Get().audioCues);
    notifBar.SetErrorCallback([]() {
        raduk::gui::audio::Play(raduk::core::tone::Cue::Fault);
    });

    // Restore it before the first frame is drawn.
    if (raduk::core::RigConfig::Get().nightVision) {
        preview.SetNightVision(true);
        raduk::gui::Theme::SetNightVision(true);
        controls.SetNightVisionActive(true);
        Log("[NIGHT] Night Vision restored ON from rig.ini\n");
    }
    window.SetNightVisionHandler([&]() { doNightVision(); });
    controls.SetNightVisionCallback([&]() { doNightVision(); });

    // Phase 38: V key and panel button cycle Single-Channel Display Mode
    auto doChannelCycle = [&]() {
        preview.CycleChannelMode();
        const wchar_t* lbl = preview.ChannelLabel();
        wchar_t wbuf[32]; swprintf(wbuf, 32, L"[H] %s", lbl);
        controls.SetChannelLabel(wbuf);
        Log("[CHANNEL] %ls\n", lbl);
    };
    window.SetChannelCycleHandler([&]() { doChannelCycle(); });
    controls.SetChannelCycleCallback([&]() { doChannelCycle(); });

    // Phase 24: X key toggles pixel value readout
    window.SetPixelReadoutHandler([&]() {
        preview.TogglePixelReadout();
        Log("[PIXEL] Readout %s\n", preview.PixelReadoutEnabled() ? "ON" : "OFF");
    });
 

    // Phase 22 — Snapshot: save current debayered frame as PNG
    static int snapCount = 0;
    auto doSnapshot = [&]() {
        if (!preview.HasFrame()) return;

        std::string outDir  = controls.GetOutputDir();
        std::string prefix  = controls.GetFilePrefix();
        if (outDir.empty())  outDir  = raduk::core::Paths::Captures();
        if (prefix.empty())  prefix  = "Capture";

        // Timestamp: YYYYMMDD_HHMMSS
        SYSTEMTIME st; GetLocalTime(&st);
        char timestamp[32];
        snprintf(timestamp, sizeof(timestamp), "%04d%02d%02d_%02d%02d%02d",
                 st.wYear, st.wMonth, st.wDay,
                 st.wHour, st.wMinute, st.wSecond);

        // Build path: outDir\prefix_YYYYMMDD_HHMMSS_snap_NNNN.png
        char filename[256];
        snprintf(filename, sizeof(filename), "%s\\%s_%s_snap_%04d.png",
                 outDir.c_str(), prefix.c_str(), timestamp, ++snapCount);

        // Convert to wstring for WIC
        wchar_t wpath[512];
        MultiByteToWideChar(CP_ACP, 0, filename, -1, wpath, 512);

        if (preview.SaveSnapshotPNG(wpath)) {
            // Show filename only (no path) in notification
            wchar_t* fname = wcsrchr(wpath, L'\\');
            std::wstring notif = std::wstring(L"SAVED: ") + (fname ? fname+1 : wpath);
            preview.SetSnapshotNotification(notif);
            // Notification bar — with folder link
            std::wstring folder = std::wstring(wpath, wcsrchr(wpath, L'\\') ? wcsrchr(wpath, L'\\') - wpath : 0);
            notifBar.NotifyInfo(std::wstring(L"\u2714 Snapshot saved: ") + (fname ? fname+1 : wpath), folder);
            slog.System("Snapshot: %s", filename);
            Log("[SNAP] %s\n", filename);
            // Phase 183.1b: with a live stack running, S saves it too:
            // _stack.png as shown, _stack.fits unsharpened in 16 bits.
            if (preview.LiveStackFrames() > 0) {
                std::string base = filename;
                if (base.size() > 4) base.erase(base.size() - 4);
                const std::string fits = base + "_stack.fits";
                const std::wstring png = toWide(base + "_stack.png");
                std::string why;
                if (preview.SaveLiveStack(png, fits, why)) {
                    notifBar.NotifyInfo(L"\u2714 Live stack saved beside it (_stack.png, _stack.fits)", folder);
                    slog.System("Live stack: %s (%d frames)", fits.c_str(), preview.LiveStackFrames());
                    Log("[SNAP] live stack %s (%d frames)\n", fits.c_str(), preview.LiveStackFrames());
                } else {
                    Log("[SNAP] live stack not saved: %s\n", why.c_str());
                }
            }
        } else {
            preview.SetSnapshotNotification(L"SNAPSHOT FAILED");
            notifBar.NotifyError(L"\u2716 Snapshot failed — check output directory");
            Log("[SNAP] Failed to save %s\n", filename);
        }
    };
    window.SetSnapshotHandler([&]() { doSnapshot(); });
    window.SetZoomCycleHandler([&]()        { doZoom();              });
    window.SetFullscreenToggleHandler([&]() { doFullscreen();        });
    window.SetGoToToggleHandler([&]()       { gotoPanel.ShowCentered(); });
    window.SetRecallFramingHandler(doRecallFraming);   // phase 48
    window.SetRecallOffsetHandler(doRecallOffset);
    window.SetSkyMapToggleHandler([&]()     { skyMap.Toggle();       });
    // Phase 176.6: the model layer on both maps, and clearing the model.
    window.SetSkyModelToggleHandler([&]() {
        const bool on = !skyMap.ModelLayerShown();
        for (auto* m : kMaps) m->SetModelLayerShown(on);
        notifBar.NotifyInfo(on ? L"Sky map: pointing-model points shown (Ctrl+M hides)"
                               : L"Sky map: pointing-model points hidden (Ctrl+M shows)");
    });
    window.SetModelClearHandler([&, armedAt = ULONGLONG(0)]() mutable {
        if (!altAzModelOn) { notifBar.NotifyInfo(L"The alt-az pointing model is off (rig.ini AltAzModel=0)"); return; }
        const ULONGLONG now = GetTickCount64();
        size_t n = 0;
        { std::lock_guard<std::mutex> lk(altAzMx); n = altAzModel.Points().size(); }
        if (n == 0) { notifBar.NotifyInfo(L"The pointing model has no points to clear"); return; }
        if (armedAt == 0 || now - armedAt > 5000) {
            armedAt = now;
            notifBar.NotifyWarn(L"Press Ctrl+Shift+X again within 5 s to clear the pointing model ("
                                + std::to_wstring(n) + L" points). GoTos go uncorrected until it relearns.");
            return;
        }
        armedAt = 0;
        // Kept beside it, so a clear by mistake can be put back by hand.
        CopyFileA(altAzPath.c_str(), (altAzPath + ".bak").c_str(), FALSE);
        {
            std::lock_guard<std::mutex> lk(altAzMx);
            altAzModel.Clear();
            altAzSave();
            altAzPushToMapsLocked(false);
        }
        Log("[POINT] model: cleared by the operator (%zu points; previous file kept as pointing_model.csv.bak)\n", n);
        slog.Mount("Pointing model cleared (%zu points)", n);
        notifBar.NotifyInfo(L"Pointing model cleared. The old points are in pointing_model.csv.bak.");
    });

    // ── Phase 128: near-Earth objects on both sky maps ─────────
    // Fetched off the UI thread (NeoDesk), refreshed every six hours;
    // positioned every ten seconds below; clicked to FOLLOW through
    // Horizons, as a typed target would be.
    raduk::core::NeoDesk neoDesk;
    raduk::core::LaunchDesk launchDesk;      // 213.0: asked only while a map is open
    raduk::core::RoadsterDesk roadsterDesk;  // 213.0
    neoDesk.Refresh(false);
    auto followNeo = [&](const std::string& target, const std::string& name) {
        Log("[NEO] Following %s (%s)\n", name.c_str(), target.c_str());
        gotoPanel.FollowJplTarget(target);
    };
    skyMap.SetFollowCallback(followNeo);
    skyMap2.SetFollowCallback(followNeo);
    // Phase 131: FOLLOW on a satellite flies its next pass.
    auto followSat = [&](const std::string& name) {
        Log("[SATMAP] Following %s\n", name.c_str());
        gotoPanel.FollowSatellite(name);
    };
    skyMap.SetSatFollowCallback(followSat);
    skyMap2.SetSatFollowCallback(followSat);
    auto lastNeoTick = std::chrono::steady_clock::now() - std::chrono::seconds(60);

    // ── Phase 141.0: Galilean mutual events, for IMCCE's PHEMU ──
    // The season's predictions, fetched from IMCCE off the UI thread and
    // cached; J lists what is coming at this site, and a reminder goes
    // up when an event's recording window is half an hour away. 141.1
    // adds the recording itself.
    raduk::core::PhemuDesk phemuDesk;
    phemuDesk.Load();
#ifdef RADUK_EMULATOR
    // 2026-12-15 (141.1b): the mutual-event scenario. RADUK_EMU_PHEMU_IN=S
    // puts a made-up event in place of IMCCE's, its one-minute recording
    // window opening S seconds after start and judged visible at any hour,
    // so J, Shift+J and the window can run on CI. RADUK_EMU_SNTP=OFFSET
    // answers the clock check from a time server on the loopback whose
    // clock is the PC's plus OFFSET seconds (net/SntpStandIn.h), so the
    // client's socket code runs too. Neither touches rig.ini.
    static raduk::net::SntpStandIn emuSntp;
    {
        char ev[32] = {};
        if (GetEnvironmentVariableA("RADUK_EMU_PHEMU_IN", ev, sizeof(ev))) {
            const double in = (std::max)(0.0, atof(ev));
            phemuDesk.UseStandIn({raduk::sky::phemu::StandInEvent(raduk::sky::PreciseJdNow(), in)});
            Log("[PHEMU] emulator stand-in event: its recording window opens in %.0f s (RADUK_EMU_PHEMU_IN)\n", in);
        }
        char off[32] = {};
        if (GetEnvironmentVariableA("RADUK_EMU_SNTP", off, sizeof(off))) {
            raduk::net::SntpStandIn::Options o;
            o.offsetSec = atof(off);
            const int port = emuSntp.Start(o);
            if (port > 0) {
                raduk::core::RigConfig::Get().timeServer = "127.0.0.1:" + std::to_string(port);   // not saved
                Log("[PHEMU] emulator time server on %s, %+.3f s from the PC clock (RADUK_EMU_SNTP)\n",
                    raduk::core::RigConfig::Get().timeServer.c_str(), o.offsetSec);
            } else {
                Log("[PHEMU] emulator time server could not start (RADUK_EMU_SNTP)\n");
            }
        }
    }
#endif
    phemuDesk.Refresh(false);
    auto lastPhemuTick = std::chrono::steady_clock::now() - std::chrono::seconds(120);
    std::vector<double> phemuReminded;   // greatest JDs already announced

    // ── Phase 137: Jupiter's moons, shadows and Red Spot ───────
    // The next three days of transits, shadow transits, occultations and
    // eclipses from JPL Horizons, cached; the central meridians and the
    // Red Spot's transits worked out here. Listed with the mutual events
    // on J, judged for the site.
    raduk::core::JupiterDesk jupiterDesk;
    jupiterDesk.Load();
    jupiterDesk.Refresh(false);
    auto grsModel = [&]() {
        const auto& rig = RigConfig::Get();
        raduk::sky::jupiter::GrsModel g;
        g.lonSysII = rig.grsLonSys2;
        g.driftDegPerMonth = rig.grsDriftDegPerMonth;
        const double e = raduk::sky::jupiter::JdFromIsoDate(rig.grsEpoch);
        if (e > 0) g.epochJd = e;
        return g;
    };
    // Phase 144: what is on Jupiter's disc at jd, from the same model and
    // cache J lists.
    auto jupiterDisc = [&](double jd) {
        return raduk::sky::jupiter::OnDisc(jd, grsModel(), jupiterDesk.Events(jd - 0.5, jd + 0.5));
    };
    // Phase 144: the assistant's view of the next eight hours of Jupiter.
    // Only when Jupiter is the target or the site is known to see it, so a
    // Saturn night is not padded with Red Spot times. Rebuilt once a
    // minute by the caller; the snapshot is filled every frame.
    auto jupiterSnapshot = [&](double jd) -> std::string {
        using namespace raduk::sky::jupiter;
        const auto site = raduk::gui::GoToPanel::SiteObserver();
        const bool onJupiter = _stricmp(targetNow().c_str(), "Jupiter") == 0;
        if (!onJupiter && !site.set) return {};
        std::function<bool(double)> up;
        if (site.set)
            up = [site](double t) {
                const auto sky = raduk::core::PhemuDesk::SkyAtSite(t, site);
                return sky.ok && sky.jupiterAltDeg > 15.0 && sky.sunAltDeg < -6.0;
            };
        const auto lines = TonightLines(jd, 8.0, grsModel(), jupiterDesk.Events(jd - 0.5, jd + 0.5), up);
        if (!onJupiter && lines.empty()) return {};
        std::string out = "  Now: ";
        if (up && !up(jd)) {
            out += "Jupiter is not up in a dark sky here\n";
        } else {
            const std::string d = DiscLine(jupiterDisc(jd));
            out += (d.empty() ? std::string("nothing on or behind the disc") : d) + "\n";
        }
        for (const auto& l : lines) out += "  " + l + "\n";
        if (lines.empty()) out += "  Nothing in the next 8 hours while Jupiter is up and the sky dark\n";
        if (jupiterDesk.CoverToJd() < jd + 8.0 / 24.0)
            out += "  (moon events not fetched yet: they come from JPL Horizons when online)\n";
        return out;
    };
    jupiterDiscNow = [&]() {
        return raduk::sky::jupiter::DiscLine(jupiterDisc(raduk::sky::PreciseJdNow()));
    };
    double jupiterSnapshotJd = 0.0;
    std::string jupiterSnapshotText;
    auto listJupiter = [&](double now, const raduk::sky::LunarObserver& site) {
        using namespace raduk::sky::jupiter;
        auto up = [&](double jd) {
            if (!site.set) return true;
            const auto s = raduk::core::PhemuDesk::SkyAtSite(jd, site);
            return s.ok && s.jupiterAltDeg > 15.0 && s.sunAltDeg < -6.0;
        };
        const Meridians m = CentralMeridians(now);
        Log("[JUPITER] Central meridian now: System I %.1f, II %.1f, III %.1f\n", m.sysI, m.sysII, m.sysIII);
        const GrsModel g = grsModel();
        if (g.AgeDays(now) > GrsModel::kStaleDays)
            Log("[JUPITER] Red Spot longitude (GrsLonSys2=%.1f on %s) is %.0f days old: transit times may be "
                "minutes out; set a recent ALPO, BAA or JUPOS figure in rig.ini\n",
                g.lonSysII, RigConfig::Get().grsEpoch.c_str(), g.AgeDays(now));
        int shown = 0;
        for (double t : GrsTransits(g, now, now + 2.0)) {
            if (!up(t)) continue;
            Log("[JUPITER]   Red Spot on the meridian %s UTC (%s, System II %.0f)\n",
                raduk::sky::phemu::IsoFromJd(t, 0).substr(5, 11).c_str(), site.set ? "Jupiter up" : "site not set",
                g.LongitudeAt(t));
            ++shown;
        }
        for (const auto& e : jupiterDesk.Events(now, now + 2.0)) {
            if (!up(e.startJd) && !up(e.endJd)) continue;
            Log("[JUPITER]   %s %s\n", raduk::sky::phemu::IsoFromJd(e.startJd, 0).substr(5, 5).c_str(),
                EventLine(e).c_str());
            ++shown;
        }
        if (jupiterDesk.CoverToJd() < now + 1.0) {
            Log("[JUPITER] moon events not fetched yet (JPL Horizons, when online)\n");
            if (!jupiterDesk.Busy()) jupiterDesk.Refresh(true);
        }
        return shown;
    };

    auto listMutualEvents = [&]() {
        const double now = raduk::sky::PreciseJdNow();
        bool siteKnown = false;
        const auto site = raduk::gui::GoToPanel::SiteObserver();
        const auto picks = phemuDesk.Picks(now, now + 7.0, site, &siteKnown);
        // Phase 137: the next two days of Jupiter, ahead of the mutual events.
        const int jup = listJupiter(now, site);
        if (jup > 0)
            notifBar.NotifyInfo(L"Jupiter: " + std::to_wstring(jup) +
                                L" Red Spot and moon events in the next 2 days (listed in the log)");
        if (phemuDesk.Count() == 0) {
            notifBar.NotifyWarn(phemuDesk.Busy()
                ? L"Mutual events: fetching IMCCE's predictions, try again in a minute"
                : L"Mutual events: no predictions yet. They are fetched from IMCCE when online");
            if (!phemuDesk.Busy()) phemuDesk.Refresh(true);
            return;
        }
        Log("[PHEMU] Mutual events in the next 7 days%s:\n",
            siteKnown ? " visible from this site" : " (no site set, so visibility is not judged)");
        for (const auto& p : picks) Log("[PHEMU]   %s\n", raduk::sky::phemu::PickLine(p).c_str());
        if (picks.empty()) {
            notifBar.NotifyInfo(L"Mutual events: none visible from this site in the next 7 days");
            return;
        }
        const auto& first = picks.front();
        notifBar.NotifyInfo(L"Mutual events: " + std::to_wstring(picks.size()) +
                            L" in 7 days (listed in the log). Next: " +
                            raduk::core::ToWide(raduk::sky::phemu::PickLine(first)));
    };
    window.SetMutualEventsHandler(listMutualEvents);

    // ── Phase 141.1: recording a mutual event for IMCCE ────────
    // Shift+J arms the next visible event. The PC clock is checked
    // against a time server, auto-exposure, autofocus and ROI-following
    // are switched off so nothing changes the photometry, and the
    // recording opens and closes on the event's window. The clock is
    // checked again afterwards and IMCCE's observation sheet is written
    // beside the SER as <ID>.txt. Shift+J again cancels.
    enum class PhemuStage { Idle, Waiting, Recording, CheckingAfter };
    struct PhemuRun {
        PhemuStage stage = PhemuStage::Idle;
        raduk::sky::phemu::Event ev;
        raduk::net::sntp::Sample before, after;
        bool   haveBefore = false;
        double recStartJd = 0, recEndJd = 0;
        double expMs = 0, gain = 0;
        std::string serPath;
        bool   prevRoiFollow = false;
        bool   prevAeEnabled = false, prevAeAuto = false;
    } phemuRun;
    raduk::net::ClockCheck phemuClock;
    auto lastPhemuRunTick = std::chrono::steady_clock::now();

    auto phemuRestore = [&](const char* why) {
        auto& rig = raduk::core::RigConfig::Get();
        rig.roiFollow = phemuRun.prevRoiFollow;   // not saved: it was never changed on disk
        toolbar.SetFollowOn(rig.roiFollow);
        ae.SetEnabled(phemuRun.prevAeEnabled);
        if (phemuRun.prevAeEnabled) ae.SetAuto(phemuRun.prevAeAuto);
        controls.SetAEState(!phemuRun.prevAeEnabled ? 0 : (phemuRun.prevAeAuto ? 2 : 1));
        phemuRun.stage = PhemuStage::Idle;
        Log("[PHEMU] settings restored (%s)\n", why);
    };

    window.SetMutualRecordHandler([&]() {
        if (phemuRun.stage != PhemuStage::Idle) {
            if (phemuRun.stage == PhemuStage::Recording) endRecording(true, "mutual event cancelled");
            phemuRestore("cancelled");
            notifBar.NotifyInfo(L"Mutual event recording cancelled - settings restored");
            return;
        }
        if (capturer.IsRecording()) { notifBar.NotifyWarn(L"Mutual event: a recording is already running"); return; }
        if (autorun.Running())      { notifBar.NotifyWarn(L"Mutual event: an Autorun sequence is running"); return; }
        const auto site = raduk::gui::GoToPanel::SiteObserver();
        if (!site.set) { notifBar.NotifyWarn(L"Mutual event: set the observing site first"); return; }
        const double now = raduk::sky::PreciseJdNow();
        bool siteKnown = false;
        const auto picks = phemuDesk.Picks(now, now + 0.75, site, &siteKnown);
        const raduk::sky::phemu::Pick* next = nullptr;
        for (const auto& p : picks)
            if (p.greatestVisible && raduk::sky::phemu::RecordEndJd(p.ev) > now) { next = &p; break; }
        if (!next) {
            notifBar.NotifyInfo(L"Mutual event: none visible from this site in the next 18 hours (J lists them)");
            return;
        }
        phemuRun = PhemuRun{};
        phemuRun.ev = next->ev;
        // Lock what would change the photometry, remembering it.
        auto& rig = raduk::core::RigConfig::Get();
        phemuRun.prevRoiFollow = rig.roiFollow;
        phemuRun.prevAeEnabled = ae.IsEnabled();
        phemuRun.prevAeAuto    = ae.IsAuto();
        if (core.afCtl.Busy()) abortAutofocus();
        ae.SetEnabled(false);
        controls.SetAEState(0);
        controls.SetAEStatus(L"AE: off for the mutual event");
        rig.roiFollow = false;
        toolbar.SetFollowOn(false);
        phemuClock.Start(rig.timeServer);
        phemuRun.stage = PhemuStage::Waiting;
        const double opens = raduk::sky::phemu::RecordStartJd(phemuRun.ev);
        Log("[PHEMU] armed: %s; clock check against %s\n",
            raduk::sky::phemu::PickLine(*next).c_str(), rig.timeServer.c_str());
        notifBar.NotifyInfo(L"Armed: " + raduk::core::ToWide(phemuRun.ev.Describe()) +
                            L". Recording opens " +
                            raduk::core::ToWide(raduk::sky::phemu::IsoFromJd(opens, 0).substr(11, 5)) +
                            L" UTC. Set gain and exposure now so no moon clips: they will not change");
    });

    // Called once a second from the main loop.
    auto phemuTick = [&]() {
        if (phemuRun.stage == PhemuStage::Idle) return;
        const double now = raduk::sky::PreciseJdNow();
        // The first check's result, whenever it lands.
        if (!phemuRun.haveBefore && phemuRun.stage != PhemuStage::CheckingAfter && phemuClock.Done()) {
            phemuRun.before = phemuClock.Result();
            phemuRun.haveBefore = true;
            Log("[PHEMU] clock before: %s\n", raduk::net::sntp::Describe(phemuRun.before).c_str());
            if (!raduk::net::sntp::Confirmed(phemuRun.before))
                notifBar.NotifyWarn(L"Mutual event: " + raduk::core::ToWide(raduk::net::sntp::Describe(phemuRun.before)));
        }
        if (phemuRun.stage == PhemuStage::Waiting) {
            if (now < raduk::sky::phemu::RecordStartJd(phemuRun.ev)) return;
            if (capturer.IsRecording()) {   // someone started one by hand meanwhile
                phemuRestore("a recording was already running at the window");
                notifBar.NotifyWarn(L"Mutual event skipped: a recording was already running");
                return;
            }
            const double endJd = raduk::sky::phemu::RecordEndJd(phemuRun.ev);
            // 2026-12-15 (141.1b): what was locked at arming may have been
            // turned back on while waiting -- the AE buttons, FOLLOW, a
            // profile applied on a GoTo. Lock it again as the window opens,
            // and say so, because a changing exposure ruins the light curve.
            {
                auto& rg = raduk::core::RigConfig::Get();
                const bool aeBack = ae.IsEnabled(), followBack = rg.roiFollow;
                if (aeBack || followBack)
                    Log("[PHEMU] %s%s%s turned back on while waiting: off again for the recording\n",
                        aeBack ? "auto-exposure" : "", aeBack && followBack ? " and " : "",
                        followBack ? "ROI-following" : "");
                if (core.afCtl.Busy()) abortAutofocus();
                ae.SetEnabled(false);
                controls.SetAEState(0);
                controls.SetAEStatus(L"AE: off for the mutual event");
                rg.roiFollow = false;
                toolbar.SetFollowOn(false);
            }
            CaptureConfig cfg = capturer.Config();
            cfg.filePrefix = "PHEMU_" + raduk::core::phemu_sheet::SafeName(phemuRun.ev.Describe());
            cfg.winJuposNames = false;   // 2026-12-15: an IMCCE run, named for the event, not for WinJUPOS
            cfg.outputDir  = controls.GetOutputDir();
            cfg.frameType  = "Light";
            cfg.format     = CaptureFormat::SER;
            cfg.limitType  = LimitType::Time;
            cfg.limitTimeSec = (std::max)(60.0, (endJd - now) * 86400.0);
            cfg.derotationStopSec = 0.0;   // photometry, not surface detail
            capturer.SetConfig(cfg);
            CreateDirectoryA(cfg.outputDir.c_str(), nullptr);
            // 2026-12-15: RUN DARKS covers this folder too (phase 173); the
            // light curve's photometry wants the darks as much as a planet.
            if (std::find(recordedDirs.begin(), recordedDirs.end(), cfg.outputDir) == recordedDirs.end())
                recordedDirs.push_back(cfg.outputDir);
            phemuRun.expMs = cam.GetControlValue(ControlId::ExposureUs) / 1000.0;
            phemuRun.gain  = (double)cam.GetControlValue(ControlId::Gain);
            if (phemuRun.haveBefore) {   // phase 143: into the observation record too
                nextRecClock.confirmed = raduk::net::sntp::Confirmed(phemuRun.before) ? 1 : 0;
                nextRecClock.offsetMs  = phemuRun.before.offsetSec * 1000.0;
            }
            restoreBeforeRecording();   // phase 157.0c
            if (!capturer.StartRecording(roiWidth, roiHeight, roiBits)) {
                phemuRestore("the recording would not start");
                notifBar.NotifyError(L"Mutual event: the recording would not start");
                return;
            }
            usbMgr.SetCapturing(true);
            phemuRun.recStartJd = now;
            phemuRun.stage = PhemuStage::Recording;
            Log("[PHEMU] recording %s for %.0f s\n", phemuRun.ev.Describe().c_str(), cfg.limitTimeSec);
            slog.Capture("Mutual event recording: %s", phemuRun.ev.Describe().c_str());
            notifBar.NotifyInfo(L"Recording the mutual event: " + raduk::core::ToWide(phemuRun.ev.Describe()));
            return;
        }
        if (phemuRun.stage == PhemuStage::Recording) {
            if (capturer.IsRecording() && now > raduk::sky::phemu::RecordEndJd(phemuRun.ev) + 60.0 / 86400.0)
                endRecording(true, "mutual event window ended");
            if (capturer.IsRecording()) return;
            usbMgr.SetCapturing(false);
            phemuRun.recEndJd = now;
            phemuRun.serPath = capturer.LastFilePath();
            // The second check waits for the first, if it is still out.
            if (!phemuClock.Busy()) {
                if (!phemuRun.haveBefore && phemuClock.Done()) { phemuRun.before = phemuClock.Result(); phemuRun.haveBefore = true; }
                phemuClock.Start(raduk::core::RigConfig::Get().timeServer);
                phemuRun.stage = PhemuStage::CheckingAfter;
            }
            return;
        }
        if (phemuRun.stage == PhemuStage::CheckingAfter) {
            if (!phemuClock.Done()) return;
            phemuRun.after = phemuClock.Result();
            Log("[PHEMU] clock after: %s\n", raduk::net::sntp::Describe(phemuRun.after).c_str());
            const auto& r = raduk::core::RigConfig::Get();
            raduk::core::phemu_sheet::Rig rig;
            rig.siteName  = r.phemuSite;
            rig.siteKnown = r.SiteIsSet();
            rig.latDeg = r.siteLatDeg; rig.lonDeg = r.siteLonDeg; rig.elevM = r.siteElevationM;
            rig.apertureMm = r.apertureMm;
            rig.filter = r.filterName;
            // Phase 149.0: the train as it is, not one camera typed in.
            rig.focalMm   = r.Train().EffectiveFocalMm();
            Log("[FOCAL] the PHEMU sheet uses %s\n", r.Train().FocalLine().c_str());
            rig.telescope = r.telescopeName;
            rig.camera    = r.cameraName;
            raduk::core::phemu_sheet::Run run;
            const size_t slash = phemuRun.serPath.find_last_of("\\/");
            run.serFile = slash == std::string::npos ? phemuRun.serPath : phemuRun.serPath.substr(slash + 1);
            run.startJd = phemuRun.recStartJd; run.endJd = phemuRun.recEndJd;
            run.before = phemuRun.before; run.after = phemuRun.after;
            run.exposureMs = phemuRun.expMs; run.gain = phemuRun.gain;
            const std::string id = raduk::core::phemu_sheet::PhenomenonId(phemuRun.ev, rig.siteName);
            const std::string dir = slash == std::string::npos ? std::string(".") : phemuRun.serPath.substr(0, slash);
            const std::string sheetPath = dir + "\\" + id + ".txt";
            bool wrote = false;
            if (FILE* f = fopen(sheetPath.c_str(), "w")) {
                const std::string text = raduk::core::phemu_sheet::Sheet(phemuRun.ev, rig, run);
                wrote = fwrite(text.data(), 1, text.size(), f) == text.size();
                fclose(f);
            }
            Log("[PHEMU] observation sheet %s: %s\n", wrote ? "written" : "NOT written", sheetPath.c_str());
            phemuRestore("event recorded");
            if (wrote) notifBar.NotifyInfo(L"Mutual event recorded. IMCCE sheet: " + raduk::core::ToWide(id) + L".txt", raduk::core::ToWide(dir));
            else       notifBar.NotifyError(L"Mutual event recorded, but the IMCCE sheet could not be written");
        }
    };

    // ── Phase 190.1: a satellite transit, armed from the Transits tab ──
    // A minute before, the mount goes to the body by the same path a
    // remote GoTo takes, so the Sun guard, keep-out sector, cord wrap and
    // altitude floor refuse rather than ask (nobody need be at the PC).
    // A Sun transit is armed only inside a solar session, and the Sun is
    // checked again at the slew. 15 s before, auto-exposure is locked; the
    // retro ring is held to at least 20 s from the slew on, and 5 s after
    // the crossing the last seconds are saved. ARM again disarms.
    struct TransitRun {
        raduk::core::TransitCountdown cd;
        raduk::core::TransitRow row;
        bool standIn = false;
        bool aeLocked = false, prevAeEnabled = false, prevAeAuto = false;
    } transitRun;
    bool transitGuardOffForEmu = false;   // set by RADUK_EMU_SUNGUARD=0, below
    std::vector<raduk::core::TransitRow> transitStandIns;   // the emulator's, below
    auto lastTransitTick = std::chrono::steady_clock::now();
    auto transitSunGuardOn = [&]() { return !solarSession.Active() && !transitGuardOffForEmu; };
    auto transitRestore = [&](const char* why) {
        if (transitRun.aeLocked) {
            ae.SetEnabled(transitRun.prevAeEnabled);
            if (transitRun.prevAeEnabled) ae.SetAuto(transitRun.prevAeAuto);
            controls.SetAEState(!transitRun.prevAeEnabled ? 0 : (transitRun.prevAeAuto ? 2 : 1));
            transitRun.aeLocked = false;
        }
        g_retroMinSec.store(0.0f);
        transitRun.cd.Cancel();
        gotoPanel.SetTransitState(false, std::string("Transit: ") + why);
        Log("[TRANSIT] settings restored (%s)\n", why);
    };
    gotoPanel.SetTransitHandlers(
        [&](const raduk::core::TransitRow& r) -> std::string {
            if (transitRun.cd.Active()) return "a transit is already armed";
            const double now = raduk::sky::PreciseJdNow();
            const std::string why = raduk::core::TransitArmWhyNot(r, now, raduk::gui::GoToPanel::SiteObserver(),
                                                                  transitSunGuardOn());
            if (!why.empty()) return why;
            transitRun = TransitRun{};
            transitRun.row = r;
            transitRun.standIn = r.catalog == 0;
            transitRun.cd.Arm(r.ev.jd);
            Log("[TRANSIT] armed: %s %s at JD %.6f, %.0f s from now\n", r.sat.c_str(),
                raduk::core::TransitWhatText(r).c_str(), r.ev.jd, transitRun.cd.SecondsTo(now));
            notifBar.NotifyInfo(raduk::core::ToWide("Transit armed: " + r.sat + " " +
                                raduk::core::TransitWhatText(r) +
                                ". The mount moves a minute before; ARM again disarms"));
            return "";
        },
        [&]() {
            if (!transitRun.cd.Active()) return;
            transitRestore("disarmed");
            notifBar.NotifyInfo(L"Transit disarmed - settings restored");
        },
        [&](const std::string& url) {
            Log("[TRANSIT] map: %s\n", url.c_str());
            if (g_scenario) return;   // nobody to look at a browser
            ShellExecuteW(nullptr, L"open", raduk::core::ToWide(url).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        });

    // Called once a second from the main loop.
    auto transitTick = [&]() {
        if (!transitRun.cd.Active()) return;
        const double now = raduk::sky::PreciseJdNow();
        const auto& r = transitRun.row;
        for (;;) {
            const raduk::core::TransitAction a = transitRun.cd.Tick(now);
            if (a == raduk::core::TransitAction::None) break;
            if (a == raduk::core::TransitAction::Missed) {
                Log("[TRANSIT] missed: the countdown was not run in time (the PC slept or stalled)\n");
                notifBar.NotifyWarn(L"Transit missed: the countdown was not run in time");
                transitRestore("missed");
                return;
            }
            if (a == raduk::core::TransitAction::Point) {
                if (transitRun.standIn) {
                    Log("[TRANSIT] point: the stand-in is made up, so nothing slews\n");
                } else {
                    // The Sun again: a solar session may have ended since arming.
                    raduk::core::TransitTiming late = transitRun.cd.tm;
                    late.minArmSec = 0.0;
                    const std::string no = raduk::core::TransitArmWhyNot(r, now, raduk::gui::GoToPanel::SiteObserver(),
                                                                         transitSunGuardOn(), late);
                    std::string why = no;
                    bool ok = no.empty();
                    if (ok) {
                        g_remoteGoTo = true;    // refuse, never ask: nobody need be here
                        ok = gotoPanel.RequestGoToNamed(r.ev.body, why);
                        g_remoteGoTo = false;
                    }
                    if (!ok) {
                        Log("[TRANSIT] point refused: %s\n", why.c_str());
                        notifBar.NotifyWarn(raduk::core::ToWide("Transit not pointed: " + why));
                        transitRestore("not pointed");
                        return;
                    }
                    Log("[TRANSIT] point: GoTo %s\n", r.ev.body.c_str());
                }
                const float keep = raduk::core::TransitRetroSeconds(raduk::core::RigConfig::Get().retroSeconds);
                g_retroMinSec.store(keep);
                Log("[TRANSIT] retro ring held to at least %.0f s until the save\n", keep);
            } else if (a == raduk::core::TransitAction::Lock) {
                transitRun.prevAeEnabled = ae.IsEnabled();
                transitRun.prevAeAuto    = ae.IsAuto();
                transitRun.aeLocked = true;
                if (core.afCtl.Busy()) abortAutofocus();
                ae.SetEnabled(false);
                controls.SetAEState(0);
                controls.SetAEStatus(L"AE: locked for the transit");
                Log("[TRANSIT] lock: auto-exposure off, %.0f s to go\n", transitRun.cd.SecondsTo(now));
            } else if (a == raduk::core::TransitAction::Save) {
                Log("[TRANSIT] save: the last seconds, %.0f s after the crossing\n", -transitRun.cd.SecondsTo(now));
                saveRetro();
                transitRestore("transit recorded");
                notifBar.NotifyInfo(raduk::core::ToWide("Transit: " + r.sat + " " +
                                    raduk::core::TransitWhatText(r) + " - retro clip saving"));
                return;
            }
        }
        char b[160];
        const double toGo = transitRun.cd.SecondsTo(now);
        snprintf(b, sizeof b, "Armed: %s %s, %s", r.sat.c_str(), raduk::core::TransitWhatText(r).c_str(),
                 raduk::core::TransitCountdownText(toGo).c_str());
        gotoPanel.SetTransitState(true, b);
    };
#ifdef RADUK_EMULATOR
    // Phase 190.1: the transit scenario. RADUK_EMU_TRANSIT_IN=S adds a
    // made-up Moon crossing S seconds after start to the Transits tab, so
    // arming, the countdown and the retro save can run on CI. It slews
    // nowhere (its satellite is invented); the real slew is a sky item.
    transitGuardOffForEmu = emuSunGuardOff;
    {
        char ev[32] = {};
        if (GetEnvironmentVariableA("RADUK_EMU_TRANSIT_IN", ev, sizeof(ev))) {
            const double in = (std::max)(0.0, atof(ev));
            raduk::core::TransitRow sr;
            sr.sat = "EMU TRANSIT";
            sr.catalog = 0;                 // marks the stand-in
            sr.ev.body = "Moon";
            sr.ev.jd = raduk::sky::PreciseJdNow() + in / 86400.0;
            sr.ev.crossing = true;
            sr.ev.durationSec = 0.6;
            sr.ev.radiusArcsec = 930.0;
            sr.ev.sepArcsec = 300.0;
            sr.ev.altDeg = 45.0; sr.ev.azDeg = 180.0;
            transitStandIns.push_back(sr);
            Log("[TRANSIT] emulator stand-in transit in %.0f s (RADUK_EMU_TRANSIT_IN)\n", in);
        }
    }
#endif
    for (const auto& sr : transitStandIns) gotoPanel.AddStandInTransit(sr);
    int lastNeoShown = -1;

    // ── Phase 130: satellites and rocket bodies on both maps ───
    // The same elements the pass list uses (satellites.tle, CelesTrak's
    // visual group, which the GoTo panel refreshes). Read again whenever
    // the file is rewritten, positioned every second.
    struct MapSat { raduk::sky::Sgp4 sgp; std::string name; bool rocket = false; };
    std::vector<MapSat> mapSats;
    double mapSatsAge = -1.0;
    auto lastSatTick = std::chrono::steady_clock::now() - std::chrono::seconds(60);
    int lastSatUp = -1;
    auto lastSatLog = lastSatTick;
    auto lastExtrasTick = lastSatTick;                       // 213.0
    auto lastSkyMapLog = std::chrono::steady_clock::now();   // 213.0
    auto loadMapSats = [&]() {
        const std::string path = raduk::core::SatDesk::CurrentElementsPath();
        const double age = raduk::core::SatDesk::FileAgeHours(path);
        if (age > 1.0e8) return;                            // no file yet
        if (mapSatsAge >= 0.0 && age >= mapSatsAge) { mapSatsAge = age; return; }
        mapSatsAge = age;
        mapSats.clear();
        for (const auto& t : raduk::core::SatDesk::ReadElements()) {   // phase 136: OMM
            MapSat m;
            if (!m.sgp.Init(t)) continue;
            m.name = t.name;
            while (!m.name.empty() && (m.name.back() == ' ' || m.name.back() == '\r')) m.name.pop_back();
            m.rocket = m.name.find("R/B") != std::string::npos;
            mapSats.push_back(std::move(m));
        }
        Log("[SATMAP] %d satellites and rocket bodies from %s\n", (int)mapSats.size(), path.c_str());
    };
    // Shift+M. The second map, for the control screen, so the first
    // can stay where people can see it.
    window.SetSkyMap2ToggleHandler([&]() {
        skyMap2.Toggle();
        if (skyMap2.IsVisible()) skyMap2.Tick();
        Log("[SKYMAP] second map %s\n", skyMap2.IsVisible() ? "on" : "off");
    });
    window.SetObjectPanelToggleHandler([&]() {
        objectPanel.Toggle();
        Log("[OBJECT] panel %s\n", objectPanel.IsVisible() ? "on" : "off");
    });
    window.SetObjectPanelFullscreenHandler([&]() {
        if (!objectPanel.IsVisible()) objectPanel.Show();
        objectPanel.ToggleFullscreen();
    });
    // ── Phase 97.5: Ctrl+Shift+M starts or stops a mosaic ─────
    //
    // The same chord does both, so whoever started an eight-minute
    // unattended sequence does not have to find a different key under
    // pressure. Escape, the emergency stop, ends the mosaic too (since
    // 2026-12-12) and stops the motion; this chord ends only the
    // sequence.
    window.SetMosaicToggleHandler([&]() {
        if (gotoPanel.MosaicRunning()) {
            gotoPanel.AbortMosaic();
            Log("[MOSAIC] stopped by the operator\n");
            return;
        }
        if (autorun.Running() || moonMap.runner.Running()) {
            notifBar.NotifyWarn(L"A sequence of runs is going - stop it first");
            return;
        }
        // Whatever the capture profile currently names, resolved the
        // same way everything else resolves it, so "Moon - Copernicus"
        // starts a lunar mosaic.
        std::string target = gotoPanel.CurrentTarget();
        if (target.empty()) {
            Log("[MOSAIC] no target selected\n");
            return;
        }
        gotoPanel.StartMosaic(target);
    });

    // Phase 117: slide a satellite along its track while it is flown.
    window.SetSatNudgeHandler([&](int dir) {
        gotoPanel.Satellites().NudgeTime(dir * 0.1);
    });

    window.SetShareViewToggleHandler([&]() {
        shareView.Toggle();
        Log("[SHARE] view %s\n", shareView.IsVisible() ? "on" : "off");
    });
    // Ctrl+Shift+V. The view is borderless on a screen nobody works
    // at, so the way back to a window it can be dragged by has to be
    // reachable from the screen the owner IS at.
    window.SetShareViewFullscreenHandler([&]() {
        if (!shareView.IsVisible()) shareView.Show();
        shareView.ToggleFullscreen();
        Log("[SHARE] view %s\n",
            shareView.IsFullscreen() ? "filling its screen" : "windowed");
    });
    // Phase 212.0: the four old keys open the one deck; pressed again on an
    // open deck, each shows its own scene alone, and again, the whole deck.
    namespace dl212 = raduk::core::decklayout;
    window.SetHistogramToggleHandler([&]()  { deck.OpenFor(dl212::Waterfall); });
    window.SetSharpnessToggleHandler([&]()  { deck.OpenFor(dl212::Sharpness); });
    window.SetTemperatureToggleHandler([&]() { deck.OpenFor(dl212::Ribbons); });
    window.SetStatusToggleHandler([&]()      { deck.OpenFor(dl212::Capture); });
    window.SetSkyRunToggleHandler([&]()      { skyRunWindow.Toggle(); });   // phase 156.2c
    window.SetWeatherToggleHandler([&]()     { weatherWindow.Toggle(); });  // phase 166.1
    window.SetADCAlignHandler([&]() {
        // Nothing to align without a corrector in the train. The window
        // would still show a residual -- the atmosphere disperses
        // whether or not you own the part -- and that reads as
        // something to go and adjust.
        if (!raduk::core::RigConfig::Get().adcFitted) {
            Log("[ADC] Shift+A ignored - no ADC in the imaging train. "
                "Tick \"ADC fitted\" on the readiness dialog once one is.\n");
            notifBar.NotifyInfo(L"No ADC in the imaging train - tick "
                                L"\"ADC fitted\" on the READY screen first");
            return;
        }
        // Clear the rolling window on open. Samples from the last time
        // it was up could be from a different target at a different
        // altitude, and a median built from those would read as a
        // residual that no amount of dialling changes.
        if (!adcAlignWindow.IsVisible()) adcAlign.Reset();
        adcAlignWindow.Toggle();
    });
    window.SetOverlayToggleHandler([&]() {
        preview.ToggleOverlays();
        const bool on = preview.OverlaysVisible();
        auto& rg = raduk::core::RigConfig::Get();
        rg.overlayTelemetry = on;
        rg.Save();
        Log("[OVERLAY] viewfinder overlays %s (saved)\n", on ? "ON" : "OFF");
    });
    window.SetAutofocusToggleHandler([&]() {
        // A key: same as clicking the AF button — toggle start/abort
        if (core.afCtl.Busy()) abortAutofocus();
        else                                         startAutofocus();
    });

    // ── Startup visibility for the windows on their own screens ──
    //
    // All shown, and shown WITHOUT taking focus: the main window must
    // keep it, or the first keystroke of a session goes to whichever
    // panel happened to open last. Their Show() methods call
    // SetForegroundWindow, which is right when you press the shortcut
    // and wrong at startup, so this goes through the handle directly.
    //
    // GoTo used to start hidden on purpose -- the comment here said it
    // prevented an accidental slew from a mis-click while imaging. That
    // was a fair worry when it opened on top of the imaging controls.
    // It now lives on a screen of its own, well away from anything you
    // touch during a capture, so the mis-click it guarded against is a
    // great deal less likely. Press G to close it if you would rather
    // have it shut, and this is a one-line change back.
    //
    // Phase 102: only where the layout file has no opinion. This loop
    // predates the saved open/closed state and overrode it: it runs
    // long after the restore pass, so these three came back open
    // however they were saved. The default below still stands for a
    // first run, or for a layout written before these roles existed.
    {
        const std::pair<const char*, HWND> kDefaultVisible[] = {
            { "goto",   gotoPanel.Handle()  },
            { "help",   helpWindow.Handle() },
            { "aichat", aiChat.Handle()     },
        };
        for (const auto& [role, h] : kDefaultVisible) {
            if (!h) continue;
            if (workspace.StateFor(role) !=
                raduk::gui::WorkspaceLayout::SavedState::Unknown) {
                Log("[LAYOUT] %s: startup default skipped, the layout "
                    "file has a saved state for it\n", role);
                continue;
            }
            ShowWindow(h, SW_SHOWNOACTIVATE);
        }
    }
    SetForegroundWindow(window.Handle());

    // ── Toolbar button callbacks (Win32 native buttons) ────────
    // doAcquireToggle -- named lambda for the same reason doROILock is
    // one: more than one control runs it. The toolbar's CENTROID button
    // and the control panel's PLANET LOCK button are the same action,
    // and before phase 102 the second was wired to nothing.
    //
    // It reports the stage it ended in, so the caller can show what
    // actually happened rather than what was asked for.
    auto doAcquireToggle = [&]() -> bool {
        if (tracker.Stage() == raduk::core::AcquisitionStage::Off) {
            // Phase 65: one press now runs the whole sequence -- find the
            // planet, calibrate, centre, lock -- instead of requiring
            // CENTROID then LOCK then ROI, each of which silently did
            // nothing when its precondition was unmet.
            tracker.SetMount(mount);
            std::string whyNot;
            if (!tracker.StartAutoAcquire(whyNot)) {
                Log("[ACQ] Auto-acquire refused: %s\n", whyNot.c_str());
                slog.Mount("Acquisition refused: %s", whyNot.c_str());
                std::wstring w(whyNot.begin(), whyNot.end());
                notifBar.NotifyWarn(L"Cannot acquire: " + w);
                return false;
            }
            Log("[ACQ] Auto-acquire started: searching\n");
            slog.Mount("Acquisition: auto (search -> calibrate -> centre -> lock)");
            // Phase 211: on the Moon it locks on the surface, not a disc.
            {
                const TargetProfile* tp = profiles.Active();
                const bool moonT = tp && raduk::core::IMount::RateForTarget(tp->name.c_str()) ==
                                             raduk::core::IMount::RATE_LUNAR;
                notifBar.NotifyInfo(moonT ? L"Locking on the Moon's surface - searching..."
                                          : L"Acquiring planet - searching...");
            }
            stepWide();   // phase 157.0c: before the next Tick can calibrate
            return true;
        }
        Log("[ACQ] Cancelled — reset to Off\n");
        slog.Mount("Acquisition: Cancelled");
        tracker.Reset();
        controls.SetSkyMapLocked(false);
        return false;
    };

    // Both controls run it, and both are told the outcome. A refused
    // acquire now leaves PLANET LOCK unlit instead of lit over nothing.
    toolbar.SetCentroidCallback([&]() {
        controls.SetPlanetLockState(doAcquireToggle());
    });
    controls.SetPlanetLockCallback([&](bool want) {
        // want is what the press asked for. Pressing PLANET LOCK while
        // acquisition is already running means stop, which is what the
        // toggle does from any stage other than Off -- so the request
        // and the toggle agree and the bool is only a sanity check.
        const bool runningNow =
            tracker.Stage() != raduk::core::AcquisitionStage::Off;
        // Phase 125, found by the first scenario: a GoTo leaves a plain
        // search running, which waits for LOCK. PLANET LOCK pressed then
        // only lit the button, because the tracker was already "running",
        // and the planet was never calibrated, centred or locked. It now
        // means what it means from Off: do the whole sequence.
        if (want && tracker.Stage() == raduk::core::AcquisitionStage::Searching &&
            !tracker.AutoAdvancing()) {
            tracker.SetMount(mount);
            std::string whyNot;
            if (tracker.PromoteToAutoAcquire(whyNot)) {
                Log("[ACQ] PLANET LOCK: the search under way now runs the whole sequence\n");
                slog.Mount("Acquisition: auto (search -> calibrate -> centre -> lock)");
                notifBar.NotifyInfo(L"Acquiring planet - searching...");
                controls.SetPlanetLockState(true);
                stepWide();   // phase 157.0c
            } else {
                Log("[ACQ] Auto-acquire refused: %s\n", whyNot.c_str());
                std::wstring w(whyNot.begin(), whyNot.end());
                notifBar.NotifyWarn(L"Cannot acquire: " + w);
                controls.SetPlanetLockState(false);
            }
            return;
        }
        if (want == runningNow) {
            // Already in the asked-for state: nothing to toggle, just
            // make the button agree with the tracker.
            controls.SetPlanetLockState(runningNow);
            return;
        }
        controls.SetPlanetLockState(doAcquireToggle());
    });
    toolbar.SetLockCallback([&]() {
        // Phase 61: refuse out loud. This silently did nothing when the
        // conditions were unmet, so a failed LOCK was indistinguishable
        // from a dead button.
        if (tracker.Stage() != raduk::core::AcquisitionStage::Searching ||
            !tracker.IsStable()) {
            const char* why =
                (tracker.Stage() == raduk::core::AcquisitionStage::Off)
                    ? "acquisition not started - press CENTROID first"
                : (tracker.Stage() != raduk::core::AcquisitionStage::Searching)
                    ? "already past Searching"
                    : "no steady centroid yet";
            // Phase 69: if the centroid is blocked, say which kind of
            // blocked -- too faint and nothing-in-frame need opposite
            // responses and used to read identically.
            std::string blocked = tracker.CentroidBlockReason();
            std::string reason  = blocked.empty() ? std::string(why)
                                                  : std::string(why) + " (" + blocked + ")";
            Log("[ACQ] LOCK refused - %s\n", reason.c_str());
            std::wstring wr(reason.begin(), reason.end());
            notifBar.NotifyWarn(L"LOCK refused - " + wr);
            return;
        }
        {
            // Phase 51: LOCK measures the pulse→pixel transform first
            // (or reuses a fresh calibration), then advances to Centering.
            Log("[ACQ] LOCK: calibrating guide axes\n");
            slog.Mount("Acquisition: Calibrating");
            tracker.StartCalibration();
        }
    });
    toolbar.SetROICallback([&]()   { doROILock(); });

    // Phase 102: POINT SOLVE -> SYNC on the control panel. Same solve
    // the GoTo panel's SOLVE TO ALIGN runs, and it guards and reports
    // its own preconditions, so there is nothing to check here.
    controls.SetSolveSyncCallback([&]() {
        Log("[SOLVE] Point solve -> sync requested from the control panel\n");
        gotoPanel.PlateSolveAndSync();
    });
    // Phase 84: resolution and bit depth. FULL is the way back from a
    // crop -- before this there was none, and a bad [ROI] or a dragged
    // box meant restarting the app to recover the field.
    toolbar.SetResolutionCallback([&](int w, int h) {
        // Keep whatever is in the middle of the frame in the middle of
        // the frame. Widening the field to find a planet that drifted
        // out should not also move the field somewhere else.
        const int cx = roiStartX + roiWidth  / 2;
        const int cy = roiStartY + roiHeight / 2;
        applyFormat(w, h, roiBits, cx, cy, "resolution button");
    });
    toolbar.SetBitDepthCallback([&](int bits) {
        applyFormat(roiWidth, roiHeight, bits,
                    roiStartX + roiWidth / 2, roiStartY + roiHeight / 2,
                    "bit depth button");
    });
    toolbar.UpdateFormat(roiWidth, roiHeight, roiBits);
    toolbar.SetColorCallback([&]() { preview.CycleDebayer(); });
    toolbar.SetMapCallback([&]()   { skyMap.Toggle(); });
    toolbar.SetGoToCallback([&]()  { gotoPanel.ShowCentered(); });
    toolbar.SetReticleCallback([&]() { doReticle(); });
    toolbar.SetClipCallback([&]()    { preview.ToggleClip(); });
    toolbar.SetHardwareCallback([&]() { doHardwareButton(); });

    // [DASH]: open the browser dashboard already holding the access token.
    // The browser is asked for by name rather than by opening the file:
    // handing a file:// URL to its file association can drop the
    // #fragment, and the fragment is where the token rides (see
    // DashboardLaunch.h for why). Neither the token nor the URL is
    // logged -- this log is the assistant's corpus.
    auto doDashboard = [&]() {
        namespace dl = raduk::core;
        wchar_t exePath[MAX_PATH] = {};
        GetModuleFileNameW(nullptr, exePath, MAX_PATH);
        std::wstring exeDir(exePath);
        const auto slash = exeDir.find_last_of(L"\\/");
        if (slash != std::wstring::npos) exeDir = exeDir.substr(0, slash);

        // 132.10a: the exe carries the page (resource 305). Write it to
        // data\dashboard.html with the bundled fonts and the night flag,
        // so the dashboard is always the one this build was made with.
        std::wstring page;
        {
            const HMODULE mod = GetModuleHandleW(nullptr);
            HRSRC r = FindResourceW(mod, MAKEINTRESOURCEW(dl::kDashboardResourceId),
                                    MAKEINTRESOURCEW(10));   // RT_RCDATA
            HGLOBAL g = r ? LoadResource(mod, r) : nullptr;
            const char* bytes = g ? static_cast<const char*>(LockResource(g)) : nullptr;
            const DWORD n = r ? SizeofResource(mod, r) : 0;
            if (bytes && n) {
                // 132.10b: the app's palette too, day and night. The page's
                // colours are the palette's roles now, so night vision
                // reaches it (132.10d flips the flag live).
                const std::string out = dl::PrepareDashboardHtml(
                    std::string(bytes, n),
                    raduk::gui::EmbeddedFontFacesCss() +
                        raduk::core::web::PaletteCss(raduk::gui::CurrentWebPalette()),
                    raduk::gui::Theme::NightVisionOn());
                const std::string path = Paths::EnsureSub("data") + "\\" + dl::kDashboardWrittenName;
                std::ofstream f(path, std::ios::binary | std::ios::trunc);
                f << out;
                if (f) page = toWide(path);
                else Log("[DASH] Could not write %s; looking for the page on disk\n", path.c_str());
            }
        }
        // Fallback, as before 132.10a: the file on disk, beside the exe or above.
        if (page.empty()) {
            for (const auto& d : dl::DashboardSearchDirs(exeDir)) {
                const std::wstring p = d + L"\\" + dl::kDashboardFile;
                if (GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES) { page = p; break; }
            }
        }
        if (page.empty()) {
            Log("[DASH] No dashboard: not in the exe, and RadukCaptureDashboard.html not found\n");
            notifBar.NotifyWarn(L"Dashboard not found - RadukCaptureDashboard.html "
                                L"should be beside the exe or in a folder above it");
            return;
        }

        const std::string& tok = RigConfig::Get().wsToken;
        const bool withToken = raduk::net::ws::TokenLooksStrong(tok);
        const std::string url = dl::DashboardUrl(page, withToken ? tok : "");
        const std::wstring wurl(url.begin(), url.end());   // ASCII: percent-encoded

        // Edge's app window: no address bar, so the token is never on
        // screen, and it reads as part of the app. Found through App Paths,
        // then its usual folders. Off with DashboardAppWindow=0.
        std::wstring edge;
        if (RigConfig::Get().dashboardAppWindow) {
            wchar_t buf[MAX_PATH] = {};
            DWORD sz = sizeof(buf);
            for (HKEY root : { HKEY_LOCAL_MACHINE, HKEY_CURRENT_USER }) {
                sz = sizeof(buf);
                if (RegGetValueW(root, L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\App Paths\\msedge.exe",
                                 nullptr, RRF_RT_REG_SZ, nullptr, buf, &sz) == ERROR_SUCCESS &&
                    GetFileAttributesW(buf) != INVALID_FILE_ATTRIBUTES) { edge = buf; break; }
            }
            if (edge.empty()) {
                auto env = [](const wchar_t* name) {
                    wchar_t v[MAX_PATH] = {};
                    const DWORD k = GetEnvironmentVariableW(name, v, MAX_PATH);
                    return (k > 0 && k < MAX_PATH) ? std::wstring(v) : std::wstring();
                };
                for (const auto& c : dl::EdgeCandidates(env(L"ProgramFiles(x86)"), env(L"ProgramFiles"),
                                                        env(L"LOCALAPPDATA")))
                    if (GetFileAttributesW(c.c_str()) != INVALID_FILE_ATTRIBUTES) { edge = c; break; }
            }
        }

        HINSTANCE r = nullptr;
        bool appWindow = false;
        if (!edge.empty()) {
            const std::wstring args = dl::EdgeAppArguments(url);
            r = ShellExecuteW(nullptr, L"open", edge.c_str(), args.c_str(), nullptr, SW_SHOWNORMAL);
            appWindow = (INT_PTR)r > 32;
            if (!appWindow) Log("[DASH] Edge did not start (ShellExecute %d); trying the default browser\n",
                                (int)(INT_PTR)r);
        }
        if (!appWindow) {
            // The browser is asked for by name rather than by opening the
            // file: handing a file:// URL to its file association can drop
            // the #fragment, and the fragment is where the token rides.
            wchar_t browser[MAX_PATH] = {};
            DWORD n = MAX_PATH;
            if (SUCCEEDED(AssocQueryStringW(ASSOCF_IS_PROTOCOL, ASSOCSTR_EXECUTABLE,
                                            L"http", L"open", browser, &n))) {
                const std::wstring arg = L"\"" + wurl + L"\"";
                r = ShellExecuteW(nullptr, L"open", browser, arg.c_str(), nullptr, SW_SHOWNORMAL);
            } else {
                r = ShellExecuteW(nullptr, L"open", wurl.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            }
        }
        if ((INT_PTR)r <= 32) {
            Log("[DASH] Could not open the browser (ShellExecute %d)\n", (int)(INT_PTR)r);
            notifBar.NotifyWarn(L"Could not open the browser for the dashboard");
            return;
        }
        // Neither the token nor the URL is logged: this log is the
        // assistant's corpus.
        Log("[DASH] Dashboard opened %s%s\n", appWindow ? "as an Edge app window" : "in the browser",
            withToken ? ", signed in" : " WITHOUT a token - WsToken in rig.ini is missing or too weak");
        if (withToken) notifBar.NotifyInfo(L"Dashboard opened - it connects by itself");
        else           notifBar.NotifyWarn(L"Dashboard opened, but there is no usable WsToken to give it");
    };
    toolbar.SetDashCallback([&]() { doDashboard(); });

    // [STATS]: phase 124. Read every session log, capture record and
    // pointing file, write one page, open it in the browser. A few
    // hundred small files read in well under a second, so this runs on
    // the UI thread rather than adding a thread to look after.
    // [TO SER] (2026-11-11), beside the output folder in CAPTURE: FITS
    // cubes to SER for PIPP and AutoStakkert,
    // several at once, on a thread of their own (core/FitsBatch.h). Not
    // while recording: both are tens of GB through the same disk, and
    // the recording wins -- one started mid-batch cancels it (the tick
    // below). Pressed again during a batch, it cancels.
    static raduk::core::fits2ser::Batch fitsBatch;
    controls.SetToSerCallback([&]() {
        if (fitsBatch.Running()) {
            fitsBatch.Cancel();
            notifBar.NotifyWarn(L"Stopping the FITS conversion; the file in progress is removed");
            return;
        }
        if (capturer.IsRecording()) {
            notifBar.NotifyWarn(L"Not while recording: FITS to SER would compete for the disk");
            return;
        }
        std::vector<wchar_t> buf(64 * 1024, 0);
        const std::wstring initDir = toWide(controls.GetOutputDir());
        OPENFILENAMEW ofn{};
        ofn.lStructSize = sizeof(ofn);
        ofn.hwndOwner   = window.Handle();
        ofn.lpstrFilter = L"FITS to convert, SER to repair (*.fits, *.fit, *.ser)\0*.fits;*.fit;*.ser\0All files\0*.*\0";
        ofn.lpstrFile   = buf.data();
        ofn.nMaxFile    = (DWORD)buf.size();
        ofn.lpstrInitialDir = initDir.empty() ? nullptr : initDir.c_str();
        ofn.lpstrTitle  = L"Convert FITS to SER, or repair a SER for PIPP - pick one or more";
        ofn.Flags       = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR |
                          OFN_ALLOWMULTISELECT | OFN_EXPLORER;
        if (!GetOpenFileNameW(&ofn)) return;
        // One file: the full path. Several: the folder, then each name.
        // fopen takes the ANSI code page, so the paths are converted to it.
        auto ansi = [](const std::wstring& w) {
            std::string s;
            const int n = WideCharToMultiByte(CP_ACP, 0, w.c_str(), -1, nullptr, 0, nullptr, nullptr);
            if (n > 1) { s.resize(n - 1); WideCharToMultiByte(CP_ACP, 0, w.c_str(), -1, &s[0], n, nullptr, nullptr); }
            return s;
        };
        std::vector<std::wstring> parts;
        for (const wchar_t* p = buf.data(); *p; p += wcslen(p) + 1) parts.emplace_back(p);
        std::vector<std::string> files;
        if (parts.size() == 1) files.push_back(ansi(parts[0]));
        else for (size_t i = 1; i < parts.size(); ++i) files.push_back(ansi(parts[0] + L"\\" + parts[i]));
        // 2026-11-10: .ser files picked here are repaired, not converted.
        // Until today the app wrote LittleEndian = 1, which PIPP reads as
        // big-endian and shows as noise. Four bytes rewritten in place, so
        // it is done now, on this thread, whatever the file's size.
        {
            int fixedN = 0, rightN = 0, failedN = 0;
            std::vector<std::string> fits;
            for (const std::string& p : files) {
                const size_t n = p.size();
                if (n < 4 || _stricmp(p.c_str() + n - 4, ".ser") != 0) { fits.push_back(p); continue; }
                std::string why;
                using FR = raduk::core::ser::FlagRepair;
                const FR r = raduk::core::ser::RepairEndianFlag(p, &why);
                if (r == FR::Fixed) ++fixedN;
                else if (r == FR::Failed) ++failedN;
                else ++rightN;
                Log("[TOSER] %s: %s%s\n", p.c_str(),
                    r == FR::Fixed ? "byte-order flag repaired for PIPP"
                    : r == FR::Failed ? "could not repair: "
                    : r == FR::EightBit ? "8-bit, nothing to repair" : "already right",
                    r == FR::Failed ? why.c_str() : "");
            }
            if (fixedN + rightN + failedN > 0) {
                std::wstring m = L"SER: " + std::to_wstring(fixedN) + L" repaired for PIPP, " +
                                 std::to_wstring(rightN) + L" already right";
                if (failedN) m += L", " + std::to_wstring(failedN) + L" failed (see the log)";
                if (failedN) notifBar.NotifyWarn(m); else notifBar.NotifyInfo(m);
            }
            files.swap(fits);
        }
        if (files.empty()) return;
        fitsBatch.Start(files);
        Log("[TOSER] Converting %zu FITS file(s) to SER\n", files.size());
        notifBar.NotifyInfo(L"Converting " + std::to_wstring(files.size()) +
                            L" FITS file(s) to SER. Press TO SER again to stop.");
    });

    // [PLAY] (2026-11-10), beside [TO SER]: look through a SER -- every
    // frame, a quality trace along the slider, the best frame a key away
    // (gui/PlayerWindow.h). PIPP's preview showed one frame of 11,836 and
    // no way to find out whether the planet was in the rest. Also opened
    // by dropping a .ser on the main window.
    static raduk::gui::PlayerWindow player;
    player.Create(window.Handle());
    raduk::gui::panel_dock::Register(player.Handle(), "player");   // 134.1

    // 134.5: the dock and any group in fullscreen, as Ctrl+Shift+End left
    // them. Here because the player is the last panel registered.
    {
        std::string text;
        if (FILE* f = nullptr; fopen_s(&f, kDockPath.c_str(), "rb") == 0 && f) {
            char buf[4096];
            size_t n;
            while ((n = fread(buf, 1, sizeof(buf), f)) > 0) text.append(buf, n);
            fclose(f);
        }
        if (!text.empty()) {
            const auto st = raduk::gui::dock::ParseDockState(text);
            const int docked = dockWindow.Restore(st);
            bool group = false;
            if (HWND g = raduk::gui::panel_dock::HwndOf(st.groupFull); g && IsWindowVisible(g))
                group = raduk::gui::panel_dock::EnterGroupFull(g);
            Log("[DOCK] Restored from %s: %d panel(s) in the dock%s%s\n", kDockPath.c_str(), docked,
                st.fullscreen && docked ? ", fullscreen" : "", group ? "; a group in fullscreen" : "");
        }
    }
    Log("[DOCK] %d panels snap to each other%s\n", raduk::gui::panel_dock::Count(),
        raduk::gui::panel_dock::Enabled() ? "" : " - OFF (PanelSnap=0 in rig.ini)");
    player.SetLog([](const std::string& s) { Log("%s\n", s.c_str()); });
    player.SetFolderSource([&]() { return toWide(controls.GetOutputDir()); });
    // Phase 183.2b: QUICK STACK in PLAY. rig.ini QuickStackPercent (25);
    // the master dark is applied when it was taken at the recording's
    // size and depth, and the samples are in the camera's own order.
    {
        char qb[32] = {};
        GetPrivateProfileStringA("Rig", "QuickStackPercent", "25", qb, sizeof qb,
                                 raduk::core::RigConfig::PublicIniPath().c_str());
        const double qp = atof(qb);
        if (qp >= 1.0 && qp <= 100.0) player.SetQuickStackPercent(qp);
        else Log("[PLAY] QuickStackPercent=%s ignored: 1 to 100\n", qb);
    }
    // A copy of the masters per stack, taken on this thread: the stack
    // runs on its own, and a master being rebuilt meanwhile must not
    // change under it.
    player.SetQuickStackCalibrate([]() -> raduk::gui::PlayerWindow::Calibrate {
        if (!calib.HasDark()) return {};
        auto m = std::make_shared<raduk::core::CalibrationFrames>(calib);
        return [m](const uint8_t* raw, uint8_t* out, const raduk::core::ser::Info& in) {
            const int bits = in.depth > 8 ? 16 : 8;
            if (in.swap16 || in.Planes() != 1 || !m->DarkApplies(in.width, in.height, bits)) return false;
            return m->Apply(raw, out, in.width, in.height, bits);
        };
    });
    controls.SetPlayCallback([&]() { player.OpenWithDialog(); });
    window.SetDropFilesHandler([&](WPARAM drop) {
        if (!player.OpenDropped(reinterpret_cast<HDROP>(drop)))
            notifBar.NotifyWarn(L"Drop a .ser recording to play it");
    });
    // The newest .ser in the output folder: what a scenario plays after
    // recording one, since it cannot answer a file dialog.
    auto newestSer = [&]() -> std::string {
        const std::string dir = controls.GetOutputDir();
        WIN32_FIND_DATAA fd{};
        HANDLE h = FindFirstFileA((dir + "\\*.ser").c_str(), &fd);
        if (h == INVALID_HANDLE_VALUE) return "";
        std::string best; FILETIME bestT{};
        do {
            if (CompareFileTime(&fd.ftLastWriteTime, &bestT) > 0) {
                bestT = fd.ftLastWriteTime;
                best = dir + "\\" + fd.cFileName;
            }
        } while (FindNextFileA(h, &fd));
        FindClose(h);
        return best;
    };
    Log("[INIT] Player window ready\n");

    toolbar.SetStatsCallback([&]() {
        using namespace raduk::core;
        const ULONGLONG t0 = GetTickCount64();
        const SessionStats st = LoadSessionStats(
            Paths::Logs(), controls.GetOutputDir().empty() ? Paths::Captures() : controls.GetOutputDir(),
            Paths::Data() + "\\pointing_model.csv", Paths::Data() + "\\pointing_model_emu.csv");
        SYSTEMTIME lt; GetLocalTime(&lt);
        char when[32];
        snprintf(when, sizeof(when), "%04d-%02d-%02d %02d:%02d",
                 lt.wYear, lt.wMonth, lt.wDay, lt.wHour, lt.wMinute);
        const std::string path = Paths::EnsureSub("data") + "\\session_stats.html";
        {
            std::ofstream f(path, std::ios::binary | std::ios::trunc);
            // 132.9: in the app's look, and in night vision if the app is.
            f << RenderSessionStatsHtml(st, when, raduk::gui::AppPageCss(),
                                        raduk::gui::Theme::NightVisionOn());
            if (!f) {
                Log("[STATS] Could not write %s\n", path.c_str());
                notifBar.NotifyWarn(L"Could not write the session statistics page");
                return;
            }
        }
        Log("[STATS] %d logs, %d records: rig %d sessions over %zu nights, emulator %d (%llu ms)\n",
            st.logsRead, st.records, st.rig.sessions, st.rig.nights.size(), st.emu.sessions,
            (unsigned long long)(GetTickCount64() - t0));
        // A scenario checks the page was written; it must not open the
        // owner's browser.
        if (g_scenario) { Log("[STATS] written to %s\n", path.c_str()); return; }
        const HINSTANCE r = ShellExecuteW(nullptr, L"open", toWide(path).c_str(),
                                          nullptr, nullptr, SW_SHOWNORMAL);
        if ((INT_PTR)r <= 32) {
            Log("[STATS] ShellExecute %d: %s\n", (int)(INT_PTR)r, path.c_str());
            notifBar.NotifyWarn(L"Session statistics written to data\\session_stats.html, "
                                L"but no browser opened it");
        }
    });
    // 2026-12-12: FOLLOW now steps through who centres the planet while
    // PLANET LOCK is locked: off, FOLLOW (the mount, the default), AUTO
    // (the window takes over high in the sky, a warm handoff), WIN (the
    // mount gets no corrections), and off again.
    {
        auto& rig = raduk::core::RigConfig::Get();
        followHandoff.SetMode(raduk::core::ParseFollowHandoff(rig.roiFollowHandoff.c_str()));
        followHandoff.SetHighAltitude(rig.roiFollowHighAltDeg);
        if (!rig.roiFollow) followHandoff.SetMode(raduk::core::FollowHandoffMode::Center);
        toolbar.SetFollowOn(rig.roiFollow, (int)followHandoff.Mode());
    }
    toolbar.SetFollowCallback([&]() {
        using HM = raduk::core::FollowHandoffMode;
        auto& rig = raduk::core::RigConfig::Get();
        const HM was = followHandoff.Mode();
        HM next = HM::Center;
        if (!rig.roiFollow)            { rig.roiFollow = true;  next = HM::Center; }
        else if (was == HM::Center)    next = HM::Auto;
        else if (was == HM::Auto)      next = HM::Window;
        else                           { rig.roiFollow = false; next = HM::Center; }
        rig.roiFollowHandoff = raduk::core::FollowHandoffName(next);
        rig.SaveRoiFollow();
        followHandoff.SetMode(next);
        followGaveUp = false;
        if (!roiFollow.Armed()) roiFollow.Reset();
        toolbar.SetFollowOn(rig.roiFollow, (int)next);
        Log("[FOLLOW] %s, centring: %s\n", rig.roiFollow ? "on" : "off",
            raduk::core::FollowHandoffName(next));
        if (!rig.roiFollow)
            notifBar.NotifyInfo(L"ROI following off");
        else if (next == HM::Center)
            notifBar.NotifyInfo(L"ROI following on - on a crop it holds the planet, "
                                L"and PLANET LOCK centres it with the mount");
        else if (next == HM::Auto)
            notifBar.NotifyInfo(L"ROI following AUTO - high in the sky, or when the mount "
                                L"cannot centre it, the window takes over smoothly");
        else
            notifBar.NotifyInfo(L"ROI following WIN - the window holds the planet and "
                                L"PLANET LOCK stops correcting the mount");
    });
    toolbar.SetDerotStop(raduk::core::RigConfig::Get().derotationStop);
    toolbar.SetDerotCallback([&]() {
        auto& rig = raduk::core::RigConfig::Get();
        rig.derotationStop = !rig.derotationStop;
        rig.SaveDerotationStop();
        toolbar.SetDerotStop(rig.derotationStop);
        notifBar.NotifyInfo(rig.derotationStop
            ? L"Runs now stop at the derotation window, from the next recording"
            : L"Runs now only warn at the derotation window, from the next recording");
    });

    // ── Phase 113: a sequence of runs ─────────────────────────
    //
    // One press, where the mosaic wants a chord, because this never moves
    // the mount. It stops on the same press.
    // Phase 163: the start of a sequence, apart from the button, so the
    // night plan starts exactly what RUNS starts. False with the reason.
    // 2026-11-24: the rig's state now, for the RUNS baseline and each run
    // measured against it.
    auto runsSnapshot = [&](raduk::core::RunsSnapshot& r) {
        int fp = -1;
        if (focuser.IsOpen() && focuser.TryGetPosition(fp)) r.focusPos = fp;
        if (focuser.IsOpen()) {
            const float tc = focuser.GetTemperature();
            if (tc > -100.0f) r.focuserTempC = tc;
        }
        r.altDeg = preview.MountAltitude();
        if (lastAnalysis.valid) {
            r.sharpPct = lastAnalysis.sharpnessPct;
            r.targetSeen = lastAnalysis.centroidValid;
            r.targetX = lastAnalysis.centroidX;
            r.targetY = lastAnalysis.centroidY;
        }
        if (cam.IsOpen()) {
            r.exposureMs = cam.GetControlValue(ControlId::ExposureUs) / 1000.0;
            r.gain = (int)cam.GetControlValue(ControlId::Gain);
        }
    };
    // `fromPress`: the owner pressed RUNS, with the target centred and in
    // focus (2026-11-24), so that moment is the sequence's baseline. The
    // night plan starts runs without one.
    // 2026-12-06: the OUTPUT tab's RUNS count, applied to the next start
    // only (0: rig.ini's AutorunRuns, as the toolbar's RUNS has it).
    int runsCountNext = 0;
    std::string runsWaitNow;   // 2026-12-06: "SEEING 2:12" while RUNS waits
    std::function<bool(std::string&, bool)> startRunsAs = [&](std::string& why, bool fromPress) -> bool {
        const int countAsked = runsCountNext;
        runsCountNext = 0;
        const double nowSec = std::chrono::duration<double>(
            std::chrono::steady_clock::now().time_since_epoch()).count();
        if (capturer.IsRecording() || gotoPanel.MosaicRunning() ||
            core.afCtl.Busy() || moonMap.runner.Running()) {
            why = "finish what is running first";
            return false;
        }
        const auto& rig = raduk::core::RigConfig::Get();
        workOutDerotWindow(controls.GetFrameType());

        // Phase 163, found by its scenario: just after a lock the frame
        // has gone from the whole sensor to the ROI and there is no frame
        // rate yet. A frame-limited run then has no length; it fell back
        // to the derotation window, which for a star is endless, and the
        // disk check refused it as "no room on the capture disk".
        if (controls.GetLimitByFrames() && capture.Stats().fps.load() <= 0.0) {
            why = "no frame rate yet, so no run length: wait for frames";
            return false;
        }
        raduk::core::AutorunRunner::Config c;
        c.runs         = countAsked > 0 ? countAsked : rig.autorunRuns;
        c.gapSec       = rig.autorunGapSec;
        c.refocusEvery = focuser.IsOpen() ? rig.autorunRefocusEvery : 0;
        c.minAltDeg    = rig.autorunMinAltDeg;
        c.holdForSeeing = rig.autorunSeeingPct > 0;
        c.seeingHoldSec = rig.autorunSeeingHoldSec;
        const bool onJupiter = _stricmp(targetNow().c_str(), "Jupiter") == 0;
        c.deferFocusInPrime = onJupiter && rig.autorunPrimeDeferMin > 0.0f;
        c.primeDeferMaxSec  = rig.autorunPrimeDeferMin * 60.0;
        c.runSec       = raduk::core::AutorunRunSec(
            core.recCtl.DerotWindowSec(), controls.GetLimitByFrames(),
            controls.GetLimitFrames(), controls.GetLimitTimeSec(),
            capture.Stats().fps.load());

        // Phase 182.1: GOTO + RUNS's bound, once.
        if (runsBound.applyNext) {
            runsBound.applyNext = false;
            using SR = raduk::core::AutorunRunner::Config::StopRule;
            const auto& rb = runsBound.b;
            const std::string v = rb.value;
            core.arCtl.SetStopAtText("");
            switch (rb.rule) {
            case 0: {   // N runs
                const int n = std::atoi(v.c_str());
                if (n < 1) { why = "GOTO + RUNS: type how many runs"; return false; }
                c.stopRule = SR::Runs; c.runs = n;
                break;
            }
            case 1: {   // for minutes
                const double m = std::atof(v.c_str());
                if (m <= 0.0) { why = "GOTO + RUNS: type how many minutes"; return false; }
                c.stopRule = SR::Minutes; c.stopMinutes = m; c.runs = 0;
                break;
            }
            case 2: {   // until a local clock time, "HH:MM"; tomorrow if already past
                int hh = -1, mm = -1;
                if (std::sscanf(v.c_str(), "%d:%d", &hh, &mm) != 2 || hh < 0 || hh > 23 || mm < 0 || mm > 59) {
                    why = "GOTO + RUNS: type the end time as HH:MM";
                    return false;
                }
                SYSTEMTIME lt{}; GetLocalTime(&lt);
                int left = (hh * 60 + mm) - (lt.wHour * 60 + lt.wMinute);
                if (left <= 0) left += 24 * 60;
                c.stopRule = SR::ClockTime;
                c.stopAtSec = nowSec + left * 60.0 - lt.wSecond;
                c.runs = 0;
                char hm[8]; std::snprintf(hm, sizeof hm, "%02d:%02d", hh, mm);
                core.arCtl.SetStopAtText(hm);
                break;
            }
            default:    // until the sky window falls
                c.stopRule = SR::Window; c.stopWindow = rb.window; c.runs = 0;
                break;
            }
            c.stopOnPoorSeeing = rb.seeing;
            c.poorSeeingSec    = rig.autorunSeeingHoldSec > 0 ? rig.autorunSeeingHoldSec : 600.0;
            Log("[AUTORUN] GOTO + RUNS on %s: rule %d, value '%s', window %d, seeing %s\n",
                runsBound.target.c_str(), rb.rule, v.c_str(), rb.window, rb.seeing ? "yes" : "no");
        }

        // Phase 182.2 (the owner, 2026-12-05): a night plan's visit runs for
        // as long as its slot, however long that was set, not for
        // AutorunRuns runs. The plan still ends the visit at its end.
        if (nightSlotEndJd > 0.0) {
            const double left = (nightSlotEndJd - raduk::sky::PreciseJdNow()) * 1440.0;
            nightSlotEndJd = 0.0;
            if (rig.nightPlanRunsFill && left > 0.0) {
                c.stopRule = raduk::core::AutorunRunner::Config::StopRule::Minutes;
                c.stopMinutes = left;
                c.runs = 0;
                Log("[AUTORUN] night plan: runs for the visit's %.0f min left\n", left);
            }
        }

        // 2026-12-06: every RUNS has a baseline, however it was started
        // (the button, GOTO + RUNS, the night plan), so its refocus is
        // always a trim held near the focus it began with, never a sweep.
        {
            raduk::core::RunsBaseline b;
            b.set = true;
            b.target = targetNow();
            runsSnapshot(b.at);
            core.arCtl.SetBaseline(b, rig.runsFocusMaxDrift);
            tel::Emit(tel::BaselineRow(b, tel::UtcMsNow(), tel::SessionId()));   // phase 196.0
        }
        if (fromPress) {
            // The focus readout measures from the owner's focus, not the
            // last sweep's.
            focusRef.ArmAfterAutofocus();
        }
        if (!core.arCtl.Start(c, nowSec, onJupiter, rig.autorunSeeingPct / 100.0)) {
            why = autorun.Reason();
            return false;
        }
        // 182.2: a bounded session has no count to show; say its bound.
        char boundTxt[48];
        if (c.stopRule == raduk::core::AutorunRunner::Config::StopRule::Runs)
            std::snprintf(boundTxt, sizeof boundTxt, "%d runs", c.runs);
        else if (c.stopRule == raduk::core::AutorunRunner::Config::StopRule::Minutes)
            std::snprintf(boundTxt, sizeof boundTxt, "runs for %.0f min", c.stopMinutes);
        else
            std::snprintf(boundTxt, sizeof boundTxt, "bounded runs");
        Log("[AUTORUN] start: %s of %.0f s, gap %.0f s, focus every %d, "
            "floor %.0f deg, seeing bar %d%%\n", boundTxt, c.runSec, c.gapSec,
            c.refocusEvery, c.minAltDeg, rig.autorunSeeingPct);
        if (onJupiter) {
            const double jd = raduk::sky::PreciseJdNow();
            const auto d = jupiterDisc(jd);
            Log("[AUTORUN] Jupiter: %s; a due sweep %s\n",
                d.Prime() ? raduk::sky::jupiter::DiscLine(d).c_str() : "nothing prime on the disc now",
                c.deferFocusInPrime ? "waits out a Red Spot or moon spell" : "never waits (AutorunPrimeDeferMin=0)");
        }
        slog.Capture("Autorun: %s of %.0f s", boundTxt, c.runSec);
        wchar_t msg[128];
        swprintf(msg, 128, L"Sequence: %hs, each %.1f min", boundTxt,
                 c.runSec / 60.0);
        notifBar.NotifyInfo(msg);
        return true;
    };
    std::function<bool(std::string&)> startRuns = [&](std::string& why) { return startRunsAs(why, false); };
    // Phase 182.1: GOTO + RUNS from the GoTo tab. The GoTo is already
    // under way; the bound is held until it lands (WM_USER + 10).
    gotoPanel.SetGoToRunsCallback([&](const std::string& target, const raduk::gui::GoToPanel::RunsBound& b) {
        if (autorun.Running()) {
            notifBar.NotifyWarn(L"GOTO + RUNS: a RUNS sequence is already going; stop it first");
            return;
        }
        runsBound.armed = true;
        runsBound.applyNext = false;
        runsBound.target = target;
        runsBound.b = b;
        Log("[AUTORUN] GOTO + RUNS armed for %s\n", target.c_str());
        slog.Mount("GOTO + RUNS: %s", target.c_str());
    });
    // 2026-12-06 (the owner): "Runs also needs to Run from output in real
    // simple ways like configure the number of Runs and go." The OUTPUT
    // tab's RUN: how many runs, typed beside it; what is in the frame
    // now, with the focus and exposure it has. No GoTo and no lock.
    controls.SetRunCountDefault(raduk::core::RigConfig::Get().autorunRuns);
    controls.SetRunsGoCallback([&](int count) {
        if (autorun.Running()) {
            autorun.Abort("stopped by the operator");
            return;
        }
        if (count < 1) {
            notifBar.NotifyWarn(L"RUNS: type how many runs first");
            return;
        }
        Log("[AUTORUN] RUN from the OUTPUT tab: %d runs, on what is in the frame\n", count);
        runsCountNext = count;
        std::string why;
        if (startRunsAs(why, true)) return;
        runsCountNext = 0;
        wchar_t msg[160];
        swprintf(msg, 160, L"Runs not started: %hs", why.c_str());
        notifBar.NotifyWarn(msg);
    });
    toolbar.SetRunsCallback([&]() {
        if (autorun.Running()) {
            autorun.Abort("stopped by the operator");
            return;
        }
        std::string why;
        if (startRunsAs(why, true)) return;
        if (why == "finish what is running first") {
            notifBar.NotifyWarn(L"Finish what is running first");
            return;
        }
        wchar_t msg[128];
        swprintf(msg, 128, L"Runs not started: %hs", why.c_str());
        notifBar.NotifyWarn(msg);
    });

    // Phase 182.0: the sky window the MOUNT CONTROL lamp shows, as an int
    // (core/SkyConditions.h SkyWindow), set by the 500 ms readout below and
    // read by RUNS for a session that ends when the window falls. -1 until
    // the first valid reading.
    int lastSkyWindow = -1;

    // Phase 153.3: the sequence's wiring is AppCore's AutorunController;
    // autofocus, recording, the mount, the disk, Jupiter, the toolbar and
    // the files are its hooks.
    {
        raduk::app::AutorunHooks h;
        h.checkInputs = [&](raduk::core::AutorunRunner::Inputs& ai) {
            ai.targetSeen = lastAnalysis.valid && lastAnalysis.centroidValid;
            ai.altDeg     = preview.MountAltitude();
            ai.seeingOpen = seeing.Open(core.Clock().Now());
            ai.acquiring  = tracker.AutoAdvancing();   // phase 157.0c
            ai.flushing   = capturer.Flushing();         // 2026-11-24
            ai.skyWindow  = lastSkyWindow;               // phase 182.0
            if (core.arCtl.Jupiter())
                ai.prime = jupiterDisc(raduk::sky::PreciseJdNow()).Prime();
            // A disk that will not answer is not a reason to stop.
            ULARGE_INTEGER avail{};
            const uint64_t want = raduk::core::AutorunRunBytes(
                roiWidth, roiHeight, roiBits, capture.Stats().fps.load(),
                autorun.RunSec());
            ai.diskHasRoom =
                !GetDiskFreeSpaceExA(controls.GetOutputDir().c_str(),
                                     &avail, nullptr, nullptr) ||
                avail.QuadPart >= want;
        };
        h.startFocus = [&]() { startAutofocus(); };
        h.abortFocus = [&]() { abortAutofocus(); };
        // 2026-11-24: the RUNS baseline.
        h.snapshot = [&](raduk::core::RunsSnapshot& r) { runsSnapshot(r); };
        // 2026-12-06: RUNS refocuses by a trim round where the focuser is,
        // held near the baseline (core/FocusTrim.h), never by a sweep.
        // Phase 198.2: in REFINE mode (AutofocusMode=refine, the default)
        // the in-run keeper instead: a look between runs, a micro move only
        // when sharpness has dropped with the light unchanged and the
        // drift is past half a focus zone, at most 100 steps a sequence.
        h.focusAround = [&](int centre) {
            if (!core.afCtl.RefineMode()) { core.afCtl.StartTrim(centre); return; }
            raduk::core::AutofocusParams ap = autofocus.Params();
            ap.keeper = raduk::core::refine::KeeperConfig{};
            // The temperature model for this target, used only when confident.
            namespace ft = raduk::core::focustemp;
            std::string text;
            {
                std::lock_guard<std::mutex> lk(focusFileMx);
                const std::string path = raduk::core::Paths::Logs() + "\\focus_history.jsonl";
                if (FILE* hf = fopen(path.c_str(), "rb")) {
                    char buf[65536]; size_t n;
                    while ((n = fread(buf, 1, sizeof(buf), hf)) > 0) text.append(buf, n);
                    fclose(hf);
                }
            }
            const std::string target = profiles.Active() ? profiles.Active()->name : std::string();
            // 2026-12-19: this train's points only (another train's offsets and
            // hunts are not this tube), each kind trusted as FocusTempModel.h
            // says, and checked against the other targets on the filter.
            const ft::Fit tf = ft::FitChecked(ft::KeyOf(target, raduk::core::RigConfig::Get().filterName),
                                              ft::PointsFromHistory(text, FocusTrainNow()));
            if (tf.ok && tf.confident && std::isfinite(tf.slope) && std::isfinite(tf.slopeSe)) {
                ap.keeper.slopeConfident = true;
                ap.keeper.slopeStepsPerC = tf.slope;
                ap.keeper.slopeSigma = tf.slopeSe;   // the fit's own standard error, steps per C
            }
            autofocus.SetParams(ap);
            Log("[KEEP] temperature model for %s: %s\n", target.c_str(),
                ap.keeper.slopeConfident ? (std::to_string(tf.slope) + " steps/C, confident").c_str()
                                         : (tf.ok ? ("not used, " + tf.why).c_str() : ("none, " + tf.why).c_str()));
            core.afCtl.StartKeep(centre);
        };
        h.moveFocuser = [&](int pos) {
            if (!focuser.IsOpen() || !focuser.MoveTo(pos))
                Log("[RUNS] could not move the focuser back to %d: %s\n", pos, focuser.LastRefusal().c_str());
        };
        h.focuserMoving = [&]() { return focuser.IsOpen() && focuser.IsMoving(); };
        h.startRecording = [&]() { doRecord(); return capturer.IsRecording(); };
        h.stopRecording = [&]() {
            endRecording(true, "sequence");
            controls.ForceRecordButtonUpdate(false);
        };
        h.framesRecorded = [&]() { return capturer.FramesRecorded(); };
        h.runNote = [&]() {
            return raduk::sky::jupiter::DiscLine(jupiterDisc(raduk::sky::PreciseJdNow()));
        };
        // Phase 144: say once when a sweep is put off, and when.
        h.deferChanged = [&](bool deferring) {
            if (deferring) {
                const double jd = raduk::sky::PreciseJdNow();
                const auto d = jupiterDisc(jd);
                const double end = raduk::sky::jupiter::PrimeEndJd(jd, grsModel(),
                                       jupiterDesk.Events(jd - 0.5, jd + 0.5));
                // 2026-12-06: with the date when it is not today (it said
                // "03:12" at 11:23, three days early, and looked like the past).
                Log("[AUTORUN] focus put off: %s, until about %s (at most %.0f min)\n",
                    raduk::sky::jupiter::DiscLine(d).c_str(),
                    raduk::sky::jupiter::WhenUtc(end, jd).c_str(),
                    raduk::core::RigConfig::Get().autorunPrimeDeferMin);
                slog.Capture("Autorun: focus put off for %s", raduk::sky::jupiter::DiscLine(d).c_str());
            } else {
                Log("[AUTORUN] the spell is over or the wait ran out: focus as due\n");
            }
        };
        h.session = [&](const std::string& t) { slog.Capture("%s", t.c_str()); };
        h.notify = [&](raduk::app::ToastLevel l, const std::string& u8) {
            wchar_t w[320];
            MultiByteToWideChar(CP_UTF8, 0, u8.c_str(), -1, w, 320);
            if (l == raduk::app::ToastLevel::Info) notifBar.NotifyInfo(w);
            else                                   notifBar.NotifyWarn(w);
        };
        h.toolbar = [&](bool running, int ordinal) {
            toolbar.SetRuns(running, ordinal, running && !runsWaitNow.empty());
            controls.SetRunsRunning(running, ordinal);   // 2026-12-06: the OUTPUT tab's RUN
        };
        // 2026-12-06: what RUNS waits on between runs, on both buttons.
        h.waitText = [&](const std::string& t) {
            runsWaitNow = t;
            controls.SetRunsWait(t);
        };
        h.rankingPath = [&](const std::string& stamp) {
            return controls.GetOutputDir() + "\\autorun_" + stamp + ".txt";
        };
        core.arCtl.SetHooks(std::move(h));
    }

    // ── Phase 162: the Moon map ───────────────────────────────
    //
    // Nothing here is a new way to do anything. The slew is the GoTo
    // panel's, the lock is PLANET LOCK (which guides on the surface when
    // the Moon fills the frame), the sweep is autofocus's and the run is
    // RECORD. The controller puts them in order, section by section.
    //
    // Phase 162d: every named place on the Moon, from data\, for the map's
    // labels and a picked section's list. The data root's data\ first (on
    // the rig, the repository's), then the copy beside the exe.
    raduk::sky::LunarGazetteer moonNames;
    // Phase 162e: the picture under the grid is painted from the LRO map,
    // and a captured section's own picture is made from its recording off
    // this thread. The maker's notes come back through a queue, because
    // Log is not for other threads; the 500 ms tick writes them.
    std::mutex moonTileMx;
    std::vector<std::string> moonTileNotes;
    raduk::gui::MoonTileMaker moonTiles([&](bool ok, const raduk::gui::MoonTileMaker::Job& j, const std::string& why) {
        {
            std::lock_guard<std::mutex> l(moonTileMx);
            moonTileNotes.push_back(ok ? "[MOONMAP] tile for " + j.section + " made: " + j.tile + "\n"
                                       : "[MOONMAP] tile for " + j.section + " not made: " + why + "\n");
        }
        moonMapWindow.TilesChanged();
    });
    {
        std::string path;
        for (const std::string& dir : {raduk::core::Paths::Data(), raduk::core::Paths::ExeDir() + "\\data"}) {
            const std::string png = dir + "\\moon_wac_4k.png";
            if (GetFileAttributesA(png.c_str()) != INVALID_FILE_ATTRIBUTES) { path = png; break; }
        }
        raduk::gui::WicPixels px;
        std::string why = "no moon_wac_4k.png in data";
        if (!path.empty() && raduk::gui::LoadImageFile(raduk::core::ToWide(path), true, px, why)) {
            Log("[MOONMAP] albedo map: %d x %d from %s\n", px.width, px.height, path.c_str());
            moonAnchor.SetAlbedo(px.width, px.height, px.data);   // phase 216: a copy for the matcher
            moonMapWindow.SetAlbedo(px.width, px.height, std::move(px.data));
        } else {
            Log("[MOONMAP] albedo map not read (%s): the Moon is drawn flat grey\n", why.c_str());
        }
    }
    {
        std::string path;
        for (const std::string& dir : {raduk::core::Paths::Data(), raduk::core::Paths::ExeDir() + "\\data"}) {
            const std::string p = dir + "\\moon_gazetteer.csv";
            if (GetFileAttributesA(p.c_str()) != INVALID_FILE_ATTRIBUTES) { path = p; break; }
        }
        std::string why;
        if (!path.empty() && moonNames.Load(path, why))
            Log("[MOONMAP] gazetteer: %zu named places from %s\n", moonNames.Size(), path.c_str());
        else {
            if (path.empty()) { moonNames.UseShortlist(); why = "no moon_gazetteer.csv in data"; }
            Log("[MOONMAP] gazetteer: the shortlist of %zu, because %s\n", moonNames.Size(), why.c_str());
        }
        moonMapWindow.SetGazetteer(&moonNames);
    }
    {
        raduk::app::MoonMapHooks h;
        h.view = [&]() {
            raduk::sky::LunarView v = raduk::sky::LunarViewAt(
                raduk::sky::CurrentJD(), raduk::gui::GoToPanel::SiteObserver());
#ifdef RADUK_EMULATOR
            // A scenario's Moon is lit by RADUK_EMU_LUNAR_PHASE and not by
            // the date it runs on. With this set the map takes the Sun to
            // be behind the observer: a full Moon on any night.
            char e[8] = {};
            if (GetEnvironmentVariableA("RADUK_EMU_MOONMAP_FULL", e, sizeof(e)) > 0 && e[0] == '1') {
                v.sunDir = (v.centre * -1.0).Unit();
                v.subSolarLonDeg = v.subEarthLonDeg;
                v.subSolarLatDeg = v.subEarthLatDeg;
                v.colongitudeDeg = raduk::sky::NormDeg360(90.0 - v.subSolarLonDeg);
            }
#endif
            return v;
        };
        h.jdNow = []() { return raduk::sky::PreciseJdNow(); };
        // Phase 162h: the same Moon, for where a frame falls on it.
        moonFootprintNow = [&, view = h.view](double ra, double dec, int w, int hgt, int bin) {
            const double plate = raduk::core::RigConfig::Get().plateScaleArcsecPx * (bin > 1 ? bin : 1);
            const double jd = raduk::sky::PreciseJdNow();
            const raduk::sky::LunarObserver site = raduk::gui::GoToPanel::SiteObserver();
            raduk::sky::LunarFootprint f = raduk::sky::FootprintAt(
                jd, site, ra, dec, raduk::sky::FrameFov(w, hgt, plate), plate);
            if (f.valid) {
                // The Sun as the map has it (a scenario's full Moon too).
                const raduk::sky::LunarView v = view();
                f.subSolarLonDeg = v.subSolarLonDeg;
                f.subSolarLatDeg = v.subSolarLatDeg;
                f.colongitudeDeg = v.colongitudeDeg;
                f.illuminatedPct = 50.0 * (1.0 + v.sunDir.Dot((v.centre * -1.0).Unit()));
                f.sunAltDeg = raduk::core::MoonMapProject::SunAltAt(f, f.centreLatDeg, f.centreLonDeg);
                // Phase 216: where the picture says, when a trusted match is
                // fresh: the mount's pointing now plus the mount's error the
                // match measured (5 minutes, about 1 deg of field rotation).
                if (moonAnchorOn && moonAnchor.TrustedWithin(jd, 300.0)) {
                    const auto& t = moonAnchor.LastTrusted();
                    const bool fresh = moonAnchor.TrustedWithin(jd, 60.0);
                    if (t.haveMount || fresh) {
                        const double e = t.haveMount ? f.centreEastArcmin * 60.0 + t.offEastAs : t.reg.eastArcsec;
                        const double n = t.haveMount ? f.centreNorthArcmin * 60.0 + t.offNorthAs : t.reg.northArcsec;
                        const auto sun = std::make_tuple(f.subSolarLonDeg, f.subSolarLatDeg, f.colongitudeDeg, f.illuminatedPct);
                        raduk::sky::MeasureFootprint(f, site, e, n, t.reg.angleDeg, t.reg.mirrored, t.reg.score);
                        std::tie(f.subSolarLonDeg, f.subSolarLatDeg, f.colongitudeDeg, f.illuminatedPct) = sun;
                        f.sunAltDeg = raduk::core::MoonMapProject::SunAltAt(f, f.centreLatDeg, f.centreLonDeg);
                    }
                }
            }
            return f;
        };
        h.slew = [&](double ra, double dec, const std::string& section, std::string& why) {
            // The correction thread steers this same mount.
            tracker.Reset();
            controls.SetPlanetLockState(false);
            controls.SetSkyMapLocked(false);
            if (!gotoPanel.RequestMoonSection(ra, dec, why)) return false;
            slog.Mount("Moon map: slewing to %s", section.c_str());
            moonRec.armed = section;   // after the slew: any slew clears it
            return true;
        };
        h.mountSlewing = [&]() { return mount && mount->IsSlewing(); };
        h.startLock = [&](std::string& why) {
            using S = raduk::core::AcquisitionStage;
            tracker.SetMount(mount);
            bool ok = true;
            // A GoTo leaves a plain search running, as PLANET LOCK finds it.
            if (tracker.Stage() == S::Searching && !tracker.AutoAdvancing())
                ok = tracker.PromoteToAutoAcquire(why);
            else if (tracker.Stage() == S::Off)
                ok = tracker.StartAutoAcquire(why);
            if (!ok) return false;
            slog.Mount("Moon map: acquisition (search -> calibrate -> centre -> lock)");
            controls.SetPlanetLockState(true);
            stepWide();
            return true;
        };
        h.locked = [&]() { return tracker.Stage() == raduk::core::AcquisitionStage::Locked; };
        h.moonSeen = [&]() {
            return lastAnalysis.valid && (lastAnalysis.centroidValid || lastAnalysis.surfaceTracked);
        };
        h.startFocus = [&]() { startAutofocus(); };
        h.abortFocus = [&]() { abortAutofocus(); };
        h.startRecording = [&](const std::string& section) {
            if (capturer.IsRecording()) return false;
            moonRec.on     = true;
            moonRec.prefix = raduk::app::MoonMapController::PrefixFor(section);
            moonRec.dir    = moonMap.CaptureDir(controls.GetOutputDir());
            doRecord();
            moonRec.on = false;
            return capturer.IsRecording();
        };
        h.stopRecording = [&]() {
            endRecording(true, "moon map");
            controls.ForceRecordButtonUpdate(false);
        };
        h.lastFile = [&]() { return capturer.LastFilePath(); };
        h.frameSize = [&](int& w, int& hgt) { w = roiWidth; hgt = roiHeight; };
        h.session = [&](const std::string& t) { slog.Capture("%s", t.c_str()); };
        h.notify = [&](raduk::app::ToastLevel l, const std::string& u8) {
            if (l == raduk::app::ToastLevel::Info) notifBar.NotifyInfo(raduk::core::ToWide(u8));
            else                                   notifBar.NotifyWarn(raduk::core::ToWide(u8));
        };
        h.changed = [&]() { moonMapWindow.Refresh(); };
        h.tileWanted = [&](const std::string& section, const std::string& rec, const std::string& tile) {
            Log("[MOONMAP] making the tile for %s from %s\n", section.c_str(), rec.c_str());
            moonTiles.Add({section, rec, tile});
        };
        moonMap.SetHooks(std::move(h));
        moonMap.Open(raduk::core::Paths::EnsureSub("moonmaps"));
        moonMapWindow.SetModel(&moonMap);
        if (moonMap.HasProject())
            Log("[MOONMAP] project '%s': %s\n", moonMap.Active().Name().c_str(),
                moonMap.Active().Summary().c_str());
    }

    // ── Phase 163: the night plan for planets and stars ──────
    //
    // Nothing new here either: the GoTo is the panel's by name, which
    // loads the target's profile; the lock is PLANET LOCK's; the runs are
    // the RUNS button's. The controller puts them in time order.
    // The plan's settings, from rig.ini, for PLAN and for CONTINUE's re-plan.
    auto nightPlanOptions = []() {
        const auto& rig = raduk::core::RigConfig::Get();
        raduk::core::NightPlanOptions o;
        o.visitMin      = rig.nightPlanVisitMin;
        o.minVisitMin   = rig.nightPlanMinVisitMin;
        o.slewDegPerSec = rig.satSlewDegPerSec;   // the mount's GoTo rate, as for passes
        o.settleSec     = rig.nightPlanSettleSec;
        o.lockSec       = rig.nightPlanLockSec;
        o.focusSec      = rig.nightPlanFocusSec;
        o.sunMaxAltDeg  = rig.nightPlanSunMaxDeg;
        o.sunAvoidDeg   = rig.nightPlanSunAvoidDeg;
        o.passMarginSec = rig.nightPlanPassMarginSec;
        return o;
    };
    {
        raduk::app::NightPlanHooks h;
        h.jdNow  = []() { return raduk::sky::PreciseJdNow(); };
        h.altNow = [&](const std::string& n) { return gotoPanel.ComputedAltNow(n); };
        h.slew = [&](const std::string& name, std::string& why) {
            // The correction thread steers this same mount.
            tracker.Reset();
            controls.SetPlanetLockState(false);
            controls.SetSkyMapLocked(false);
            if (!gotoPanel.RequestGoToNamed(name, why)) return false;
            slog.Mount("Night plan: slewing to %s", name.c_str());
            return true;
        };
        h.mountSlewing = [&]() { return mount && mount->IsSlewing(); };
        h.startLock = [&](std::string& why) {
            using S = raduk::core::AcquisitionStage;
            tracker.SetMount(mount);
            bool ok = true;
            if (tracker.Stage() == S::Searching && !tracker.AutoAdvancing())
                ok = tracker.PromoteToAutoAcquire(why);
            else if (tracker.Stage() == S::Off)
                ok = tracker.StartAutoAcquire(why);
            if (!ok) return false;
            slog.Mount("Night plan: acquisition (search -> calibrate -> centre -> lock)");
            controls.SetPlanetLockState(true);
            stepWide();
            return true;
        };
        h.locked = [&]() { return tracker.Stage() == raduk::core::AcquisitionStage::Locked; };
        h.dropLock = [&]() {
            if (tracker.Stage() == raduk::core::AcquisitionStage::Off) return;
            tracker.Reset();
            controls.SetPlanetLockState(false);
            controls.SetSkyMapLocked(false);
        };
        h.startRuns   = [&](std::string& why) {
            // 182.2: the RUNS go on to the end of this visit's slot.
            if (nightPlan.runner.Running()) {
                const auto& vs = nightPlan.runner.Visits();
                const int at = nightPlan.runner.Index();
                if (at >= 0 && at < (int)vs.size()) nightSlotEndJd = vs[(size_t)at].endJd;
            }
            const bool ok = startRuns(why);
            nightSlotEndJd = 0.0;
            return ok;
        };
        h.runsRunning = [&]() { return autorun.Running(); };
        h.framesFlowing = [&]() { return capture.Stats().fps.load() > 0.0; };
        h.stopRuns    = [&](const char* why) { if (autorun.Running()) autorun.Abort(why); };
        h.runsAborted = [&]() { return autorun.State() == raduk::core::AutorunRunner::Phase::Aborted; };
        h.runsReason  = [&]() { return autorun.Reason(); };
        h.mountBusy = [&]() -> std::string {
            if (gotoPanel.Satellites().Tracking()) return "a satellite pass has the mount";
            if (gotoPanel.MosaicRunning())         return "a mosaic is running";
            if (moonMap.runner.Running())          return "the Moon map is running";
            if (autorun.Running())                 return "a sequence of runs is going";
            if (capturer.IsRecording())            return "a recording is going";
            if (core.afCtl.Busy())                 return "autofocus is running";
            return std::string();
        };
        h.clock   = [](double jd) { return raduk::gui::GoToPanel::LocalClock(jd); };
        h.session = [&](const std::string& t) { slog.Capture("%s", t.c_str()); };
        h.notify  = [&](raduk::app::ToastLevel l, const std::string& u8) {
            if (l == raduk::app::ToastLevel::Info) notifBar.NotifyInfo(raduk::core::ToWide(u8));
            else                                   notifBar.NotifyWarn(raduk::core::ToWide(u8));
        };
        h.changed = [&]() { gotoPanel.RefreshNightPlan(); };
        // Phase 163b: CONTINUE plans what is left from the sky as it is then.
        h.ticked = [&]() { return gotoPanel.NightTicked(); };
        h.replan = [&](const std::vector<std::string>& names) {
            return gotoPanel.BuildNightPlanFor(names, nightPlanOptions(),
                                               raduk::core::RigConfig::Get().nightPlanHours,
                                               [&](const std::string& n) { return nightPlan.WantedMin(n); });
        };
        nightPlan.SetHooks(std::move(h));
        gotoPanel.SetNightPlanModel(&nightPlan);
    }

    // Every way of asking the night plan for something -- the Tonight
    // tab's ticks and buttons, Dash, a scenario -- comes through here.
    //   TICK <name>, UNTICK <name>, CLEAR, PLAN, RUN (or stop), STOP,
    //   PAUSE, CONTINUE (phase 163b)
    //   Phase 182.2: PLAN <length> (minutes, 2h, or ALL: the default visit,
    //   saved to rig.ini), SET <n> <length | HH:MM | ALL> (visit n's runs),
    //   REMOVE <n> (visit n taken out). n counts the plan's visits from 1.
    gotoPanel.SetNightPlanLength(raduk::core::RigConfig::Get().nightPlanVisitMin);
    std::function<void(const std::string&, const std::string&)> nightPlanCommand =
        [&](const std::string& cmdIn, const std::string& argIn) {
        std::string cmd = cmdIn;
        for (auto& ch : cmd) ch = (char)toupper((unsigned char)ch);
        std::string arg = argIn;
        while (!arg.empty() && (arg.back() == ' ' || arg.back() == '\r')) arg.pop_back();
        while (!arg.empty() && arg.front() == ' ') arg.erase(arg.begin());
        auto refuse = [&](const std::string& why) {
            Log("[NIGHTPLAN] %s refused: %s\n", cmd.c_str(), why.c_str());
            notifBar.NotifyWarn(raduk::core::ToWide("Night plan: " + why));
            gotoPanel.RefreshNightPlan();
        };
        const auto& rig = raduk::core::RigConfig::Get();
        if (cmd == "TICK" || cmd == "UNTICK") {
            // While paused the ticks are free: CONTINUE plans with them.
            if (nightPlan.runner.Running() && !nightPlan.Paused()) {
                gotoPanel.SetNightTick(arg, gotoPanel.IsNightTicked(arg));   // put the box back
                return refuse("the plan is running: STOP it first");
            }
            if (!gotoPanel.SetNightTick(arg, cmd == "TICK"))
                return refuse("no object called '" + arg + "'");
            Log("[NIGHTPLAN] %s %s: %d ticked\n", cmd == "TICK" ? "ticked" : "unticked",
                gotoPanel.CatalogName(arg).c_str(), (int)gotoPanel.NightTicked().size());
        } else if (cmd == "CLEAR") {
            if (nightPlan.runner.Running()) return refuse("the plan is running: STOP it first");
            gotoPanel.ClearNightTicks();
            nightPlan.ClearPlan();
            Log("[NIGHTPLAN] ticks and plan cleared\n");
        } else if (cmd == "PLAN") {
            if (nightPlan.Paused()) return refuse("the plan is paused: CONTINUE plans the rest again");
            if (nightPlan.runner.Running()) return refuse("the plan is running: STOP it first");
            const auto names = gotoPanel.NightTicked();
            if (names.empty()) return refuse("tick some planets or stars first");
            if (!arg.empty()) {   // 182.2: the default visit length, kept
                double m = 0.0;
                std::string why;
                if (!raduk::core::ParseNightLength(arg, m, why)) return refuse(why);
                auto& rw = raduk::core::RigConfig::Get();
                if (std::fabs(rw.nightPlanVisitMin - m) > 1e-3) {
                    rw.nightPlanVisitMin = (float)m;
                    if (m > 0.0 && rw.nightPlanMinVisitMin > m) rw.nightPlanMinVisitMin = (float)m;
                    rw.Save();
                    Log("[NIGHTPLAN] visit length %s\n", m > 0.0 ? (std::to_string((int)std::lround(m)) + " min").c_str()
                                                                 : "the whole window");
                }
                gotoPanel.SetNightPlanLength(m);
            }
            nightPlan.SetPlan(gotoPanel.BuildNightPlanFor(names, nightPlanOptions(), rig.nightPlanHours,
                                                          [&](const std::string& n) { return nightPlan.WantedMin(n); }));
            const auto& p = nightPlan.Plan();
            wchar_t msg[160];
            swprintf(msg, 160, L"Night plan: %d visits, %d not planned", (int)p.visits.size(),
                     (int)p.skipped.size());
            notifBar.NotifyInfo(msg);
        } else if (cmd == "RUN" || cmd == "START") {
            if (nightPlan.runner.Running()) { nightPlan.Stop("stopped by the operator"); return; }
            raduk::core::NightPlanRunner::Config c;
            // Centring can take up to about 5 minutes in the afternoon.
            c.lockLimitSec = (std::max)(300.0, (double)rig.nightPlanLockSec);
            c.minVisitSec  = rig.nightPlanMinVisitMin * 60.0;
            std::string why;
            if (!nightPlan.Start(c, why)) return refuse(why);
        } else if (cmd == "STOP") {
            if (!nightPlan.runner.Running()) return refuse("the plan is not running");
            nightPlan.Stop("stopped by the operator");
        } else if (cmd == "SET" || cmd == "REMOVE") {
            // Phase 182.2: "SET 2 90", "SET 1 23:30", "SET 3 ALL", "REMOVE 2".
            const size_t sp = arg.find(' ');
            const int n = std::atoi(arg.substr(0, sp).c_str());
            const std::string what = sp == std::string::npos ? std::string() : arg.substr(sp + 1);
            const auto& plan = nightPlan.Plan();
            if (n < 1 || n > (int)plan.visits.size())
                return refuse("no visit " + arg.substr(0, sp) + " in the plan: pick one of its visits");
            const std::string name = plan.visits[(size_t)n - 1].name;
            std::string why;
            if (cmd == "REMOVE") {
                if (!nightPlan.RemoveVisit(n - 1, why)) return refuse(why);
            } else if (nightPlan.Paused()) {
                // CONTINUE plans the rest again: keep the length for it.
                double m = 0.0;
                if (!raduk::core::ParseNightLength(what, m, why))
                    return refuse("paused: type a length for " + name + " (minutes or ALL), which CONTINUE plans with");
                nightPlan.SetWantedMin(name, m > 0.0 ? m : -1.0);
                Log("[NIGHTPLAN] %s: %s kept for CONTINUE\n", name.c_str(), what.c_str());
                notifBar.NotifyInfo(raduk::core::ToWide("Night plan: " + name + " will be planned for " +
                                                         (m > 0.0 ? what + " min" : std::string("its whole window")) +
                                                         " when you CONTINUE"));
            } else {
                // Local time = UT + offset, for an end typed as HH:MM.
                const time_t tt = (time_t)((plan.visits[(size_t)n - 1].imageJd - 2440587.5) * 86400.0);
                struct tm lt{};
                double offMin = 0.0;
                if (localtime_s(&lt, &tt) == 0) offMin = (double)(_mkgmtime(&lt) - tt) / 60.0;
                double endJd = 0.0;
                if (!raduk::core::ParseNightVisitEnd(plan, n - 1, what, offMin, endJd, why)) return refuse(why);
                if (!nightPlan.SetVisitEnd(n - 1, endJd, gotoPanel.NightSamplerFor(name), nightPlanOptions(), why))
                    return refuse(why);
                // A length typed as ALL is the whole window next time too.
                double m = 0.0;
                std::string ignore;
                if (raduk::core::ParseNightLength(what, m, ignore) && m == 0.0) nightPlan.SetWantedMin(name, -1.0);
            }
        } else if (cmd == "PAUSE" || cmd == "CONTINUE" || cmd == "RESUME") {
            // One button: PAUSE when running, CONTINUE when paused.
            std::string why;
            const bool cont = cmd != "PAUSE" || nightPlan.Paused();
            if (cmd == "PAUSE" && nightPlan.Paused()) {
                if (!nightPlan.Continue(why)) return refuse(why);
            } else if (cont) {
                if (!nightPlan.Continue(why)) return refuse(why);
            } else if (!nightPlan.Pause(why)) {
                return refuse(why);
            }
        } else {
            return refuse("no command '" + cmd + "'");
        }
        gotoPanel.RefreshNightPlan();
    };
    gotoPanel.SetNightPlanCommand(nightPlanCommand);

    // Every way of asking the map for something -- its window's buttons, a
    // click on a section, Dash, the keyboard, a scenario -- comes through
    // here, so each has one implementation and one refusal.
    std::string moonMapNewName;   // phase 162c: the name NEW was given, kept for CONFIRM
    std::function<void(const std::string&, const std::string&)> moonMapCommand =
        [&](const std::string& cmd, const std::string& arg) {
        const auto& rig = raduk::core::RigConfig::Get();
        auto refuse = [&](const std::string& why) {
            Log("[MOONMAP] %s refused: %s\n", cmd.c_str(), why.c_str());
            notifBar.NotifyWarn(L"Moon map: " + raduk::core::ToWide(why));
            moonMapWindow.Refresh();
        };
        std::string why;

        // Phase 162c: NEW on a map with captures is armed, and only CONFIRM
        // makes the new project. Any other command takes the NEW back.
        if (cmd != "NEW" && cmd != "CONFIRM" && moonMap.NewArmed()) {
            moonMap.DisarmNew();
            Log("[MOONMAP] NEW taken back: carrying on with '%s'\n", moonMap.Active().Name().c_str());
            if (cmd == "CANCEL") { moonMapWindow.Refresh(); return; }
        }
        // An archived map is only looked at.
        if ((cmd == "GOTO" || cmd == "MARK" || cmd == "CLEAR" || cmd == "START") && moonMap.ViewingArchive())
            return refuse(moonMap.ArchiveRefusal());

        if (cmd == "SELECT") {
            moonMap.Select(arg);
            // Phase 162d: what is in it, largest first.
            if (const auto* s = moonMap.Shown().Find(moonMap.Selected())) {
                std::string list;
                for (const auto* g : moonNames.FeaturesIn(*s, 5, 10.0)) {
                    char b[96];
                    snprintf(b, sizeof(b), "%s%s %.0f km", list.empty() ? "" : ", ", g->name.c_str(), g->diameterKm);
                    list += b;
                }
                Log("[MOONMAP] %s: %s\n", s->id.c_str(), list.empty() ? "no named feature of 10 km or more" : list.c_str());
            }
        } else if (cmd == "CANCEL") {
            // Nothing was armed: nothing to take back.
        } else if (cmd == "BACK") {
            if (!moonMap.ViewActive()) return refuse("the active map is already shown");
        } else if (cmd == "NEW" && (moonMap.runner.Running() || (moonMap.NewNeedsConfirm() && !moonMap.NewArmed()))) {
            if (moonMap.runner.Running()) return refuse("a map run is going");
            moonMap.ViewActive();
            moonMapNewName = arg;
            moonMap.ArmNew();
            Log("[MOONMAP] NEW asks to be confirmed: '%s' holds %d of %d sections and is kept in the archive\n",
                moonMap.Active().Name().c_str(), moonMap.Active().Captured(), moonMap.Active().Total());
        } else if (cmd == "CONFIRM" && !moonMap.NewArmed()) {
            return refuse("nothing to confirm");
        } else if (cmd == "NEW" || cmd == "CONFIRM") {
            const std::string name = cmd == "CONFIRM" ? moonMapNewName : arg;
            const std::string& arg = name;   // the name asked for with NEW, if any
            moonMap.DisarmNew();
            moonMap.ViewActive();
            if (moonMap.runner.Running()) return refuse("a map run is going");
            // Sized for the frame the Moon is RECORDED on, which is its
            // profile's and may not be the one on screen now.
            int fw = roiWidth, fh = roiHeight;
            {
                const int idx = profiles.FindForTarget("Moon", rig.cameraName);
                if (idx >= 0) {
                    fw = profiles.Profiles()[idx].roiWidth;
                    fh = profiles.Profiles()[idx].roiHeight;
                }
            }
            const auto fov = raduk::sky::FrameFov(fw, fh, rig.plateScaleArcsecPx);
            const int n = rig.moonMapSectionsPerSide > 0 ? rig.moonMapSectionsPerSide
                                                         : raduk::sky::SectionsPerSide(fov);
            if (n <= 0) return refuse("no frame size or plate scale, so no section size");
            if (rig.moonMapSectionsPerSide == 0 &&
                !raduk::sky::FrameHoldsSection(fov, n, raduk::sky::MOON_MAX_DIAMETER_ARCMIN,
                                               raduk::sky::MOONMAP_OVERLAP))
                return refuse("the Moon profile's frame is too small to map with: use more of the sensor");
            std::time_t tt = std::time(nullptr);
            std::tm lt{};
            localtime_s(&lt, &tt);
            char base[40];
            std::strftime(base, sizeof(base), "Moon %Y-%m-%d", &lt);
            bool made = moonMap.NewProject(arg.empty() ? std::string(base) : arg, n, why);
            for (char suffix = 'b'; !made && arg.empty() && suffix <= 'z'; ++suffix)
                made = moonMap.NewProject(std::string(base) + " " + suffix, n, why);
            if (!made) return refuse(why);
            Log("[MOONMAP] %s\n", raduk::sky::DescribeMoonGrid(fov, n).c_str());
            slog.Capture("Moon map: new project %s", moonMap.Active().Name().c_str());
            wchar_t msg[160];
            swprintf(msg, 160, L"Moon map '%hs': %d sections", moonMap.Active().Name().c_str(),
                     moonMap.Active().Total());
            notifBar.NotifyInfo(msg);
        } else if (cmd == "PREV" || cmd == "NEXT") {
            if (moonMap.runner.Running()) return refuse("a map run is going");
            if (!moonMap.Step(cmd == "NEXT" ? 1 : -1)) return refuse("there is no other project to show");
        } else if (cmd == "DISCARD") {
            // An empty project only: one made by mistake, or by a test.
            if (!moonMap.DiscardEmpty(why)) return refuse(why);
        } else if (cmd == "REBUILD") {
            // Phase 162h: a map back from the moon_* lines in the capture
            // folder's observation files (or the folder given), on the
            // active map's grid, saved as a new project in the archive.
            if (moonMap.runner.Running()) return refuse("a map run is going");
            const std::string dir = arg.empty() ? controls.GetOutputDir() : arg;
            int n = moonMap.HasProject() ? moonMap.Active().PerSide() : rig.moonMapSectionsPerSide;
            if (n <= 0) {
                int fw = roiWidth, fh = roiHeight;
                const int idx = profiles.FindForTarget("Moon", rig.cameraName);
                if (idx >= 0) { fw = profiles.Profiles()[idx].roiWidth; fh = profiles.Profiles()[idx].roiHeight; }
                n = raduk::sky::SectionsPerSide(raduk::sky::FrameFov(fw, fh, rig.plateScaleArcsecPx));
            }
            std::time_t tt = std::time(nullptr);
            std::tm lt{};
            localtime_s(&lt, &tt);
            char name[48];
            std::strftime(name, sizeof(name), "Rebuilt %Y-%m-%d", &lt);
            raduk::app::MoonMapController::RebuildResult res;
            if (!moonMap.Rebuild(dir, n, name, res, why)) return refuse(why);
            slog.Capture("Moon map: rebuilt %s from %d recordings", res.name.c_str(), res.footprints);
            wchar_t msg[200];
            swprintf(msg, 200, L"Moon map rebuilt from %d recordings: %d of %d sections", res.footprints,
                     moonMap.Shown().Captured(), moonMap.Shown().Total());
            notifBar.NotifyInfo(msg);
        } else if (cmd == "GOTO" || cmd == "MARK" || cmd == "CLEAR") {
            const std::string id = arg.empty() ? moonMap.Selected() : arg;
            if (id.empty()) return refuse("pick a section first");
            if (cmd == "GOTO") {
                if (capturer.IsRecording()) return refuse("stop the recording first");
                if (!moonMap.GoTo(id, why)) return refuse(why);
                Log("[MOONMAP] GoTo %s: RECORD now files the run under that section\n", id.c_str());
                notifBar.NotifyInfo(L"Moon map: slewing to " + raduk::core::ToWide(id) +
                                    L" - RECORD files the run under it");
            } else if (cmd == "MARK") {
                if (!moonMap.Mark(id)) return refuse("no section called " + id);
            } else {
                if (!moonMap.Clear(id)) return refuse(id + " has no capture to clear");
            }
        } else if (cmd == "START" || cmd == "STOP") {
            if (moonMap.runner.Running()) {
                moonMap.Stop("stopped by the operator");
                return;
            }
            if (cmd == "STOP") return;
            if (capturer.IsRecording() || gotoPanel.MosaicRunning() || core.afCtl.Busy() ||
                autorun.Running())
                return refuse("finish what is running first");
            if (!moonMap.HasProject()) return refuse("no project: press NEW first");
            // The Moon's own settings and limit, before the run is sized.
            profileForTarget("Moon", false);
            const auto fov = raduk::sky::FrameFov(roiWidth, roiHeight, rig.plateScaleArcsecPx);
            if (!raduk::sky::FrameHoldsSection(fov, moonMap.Active().PerSide(),
                                               raduk::sky::MOON_MAX_DIAMETER_ARCMIN, 0.0)) {
                // A grid somebody set by hand (MoonMapSectionsPerSide) is
                // theirs to run, and is told what it costs. One sized by
                // the app and then met with a smaller frame is a mistake.
                if (rig.moonMapSectionsPerSide == 0)
                    return refuse("the frame is smaller than a section of this project");
                Log("[MOONMAP] the frame does not hold a whole section at every camera angle: "
                    "the sections' edges may be missing from the mosaic\n");
            }
#ifndef RADUK_EMULATOR
            // The emulated mount has no horizon; a real one does.
            if (rig.SiteIsSet()) {
                const auto v = raduk::sky::LunarViewAt(raduk::sky::CurrentJD(),
                                                       raduk::gui::GoToPanel::SiteObserver());
                double alt = 0.0, az = 0.0;
                raduk::core::RADecToAltAzNow(v.raHours, v.decDeg, alt, az);
                if (alt < 10.0) return refuse("the Moon is below 10 degrees");
            }
#endif
            raduk::core::MoonMapRunner::Config c;
            c.settleSec    = rig.moonMapSettleSec;
            c.lock         = rig.moonMapLock;
            c.refocusEvery = focuser.IsOpen() ? rig.moonMapRefocusEvery : 0;
            c.runSec       = raduk::core::AutorunRunSec(
                0.0, controls.GetLimitByFrames(), controls.GetLimitFrames(),
                controls.GetLimitTimeSec(), capture.Stats().fps.load());
            const double nowSec = std::chrono::duration<double>(
                std::chrono::steady_clock::now().time_since_epoch()).count();
            if (!moonMap.Start(c, nowSec, why)) return refuse(why);
            wchar_t msg[160];
            swprintf(msg, 160, L"Moon map: %d sections in sunlight, runs of %.0f s",
                     moonMap.runner.Total(), c.runSec);
            notifBar.NotifyInfo(msg);
        } else {
            return refuse("no command called " + cmd);
        }
        moonMapWindow.Refresh();
    };
    moonMapWindow.SetCommand(moonMapCommand);
    // Phase 162c: opening the map always opens the active project, where
    // the last session left it, and says so.
    auto moonMapResumeLine = [&]() {
        if (!moonMap.HasProject()) {
            Log("[MOONMAP] no project yet: NEW PROJECT starts one\n");
            return;
        }
        const auto& p = moonMap.Active();
        if (p.Complete())
            Log("[MOONMAP] '%s' is complete: READY FOR MOSAIC; NEW PROJECT starts the next map\n", p.Name().c_str());
        else
            Log("[MOONMAP] carrying on with '%s': night %d, %d of %d captured, %d ready now\n",
                p.Name().c_str(), moonMap.NightNumber(), p.Captured(), p.Total(), moonMap.CapturableNow());
    };
    auto doMoonMapToggle = [&]() {
        moonMap.RefreshSky();
        if (!moonMapWindow.IsVisible()) { moonMap.ViewActive(); moonMap.DisarmNew(); }
        moonMapWindow.Toggle();
        Log("[MOONMAP] map %s\n", moonMapWindow.IsVisible() ? "shown" : "hidden");
        if (moonMapWindow.IsVisible()) moonMapResumeLine();
    };
    window.SetMoonMapToggleHandler(doMoonMapToggle);
    // Phase 162b: and MOON on the left rail and MOON MAP on the GoTo
    // panel, since Y and the palette were the only ways in.
    toolbar.SetMoonCallback(doMoonMapToggle);
    gotoPanel.SetMoonMapCallback(doMoonMapToggle);
    window.SetMoonMapRunHandler([&]() { moonMapCommand("START", ""); });
    auto lastMoonMapSky = std::chrono::steady_clock::now();

    // Phase 49: Help toggle — toolbar [?] button and ? key
    auto doHelp = [&]() { helpWindow.Toggle(); };
    toolbar.SetHelpCallback([&]()       { doHelp(); });
    // ── Phase 171: report a problem to Claude ─────────────────
    // The owner, 2026-11-22: describe the issue, close the window, and
    // the app builds the file and sends it to Claude. The words, the
    // app's state and the screenshots are taken here, on the UI thread,
    // the moment SEND is pressed; the log, rig.ini (both with the site and
    // secrets removed, core/ProblemReport.h) and the hand-off
    // (tools/sky_handoff.py: a report/<stamp> branch, pushed, Claude Code
    // started on this PC) run behind, and a notice says how it went.
    struct ReportNotices { std::mutex mx; std::vector<std::pair<bool, std::wstring>> q; };
    static ReportNotices reportNotices;
    static raduk::gui::ReportDialog reportDialog;
    if (!reportDialog.Create(window.Handle()))
        Log("[REPORT] the report window could not be created (error %lu); REPORT will try again\n",
            (unsigned long)GetLastError());
    auto reportNotice = [](bool warn, const std::wstring& t) {
        std::lock_guard<std::mutex> lk(reportNotices.mx);
        reportNotices.q.push_back({warn, t});
    };

    // 2026-12-14, the owner's design: the focal length starts from what the
    // rig is (telescope, T-adapter, camera), is set once from an earlier
    // session's Jupiter SERs taken with the same train, and then never
    // changes until the train does (a Barlow, a reducer, an ADC) or he
    // presses "Measure again" in Rig setup. The measuring runs behind; the
    // answer is put into rig.ini here, on the UI thread, and only if the
    // train is still the one it was measured for. The measured figure is
    // used only when it rules nominal out (FocalLengthCalibration.h).
    struct FocalCal {
        std::mutex mx;
        bool running = false;
        bool done = false;              // a result waits in `result`
        std::string key;                // the train it was measured for
        int runsFound = 0;
        raduk::core::focalcal::Decision result;
        std::vector<std::string> lines; // per-run log lines
        std::string triedKey;           // the train last looked for (not saved)
        int triedRequest = -1;
    };
    // Never destroyed: the measuring thread is detached and may still be
    // reading a SER when the app exits.
    static FocalCal& focalCal = *new FocalCal;
    auto startFocalCalibration = [&]() {
        auto& rig = raduk::core::RigConfig::Get();
        const raduk::core::ImagingTrain t = rig.Train();
        if (!t.CalibrationDue() || !(rig.cameraPixelUm > 0)) return;
        // Reading up to three SERs from the capture drive would compete with
        // a recording's writes: wait until nothing is being recorded.
        if (capturer.IsRecording()) return;
        const std::string key = rig.TrainKey();
        {
            std::lock_guard<std::mutex> lk(focalCal.mx);
            if (focalCal.running || focalCal.done) return;
            if (focalCal.triedKey == key && focalCal.triedRequest == rig.focalMeasureRequests) return;
            focalCal.triedKey = key;
            focalCal.triedRequest = rig.focalMeasureRequests;
            focalCal.running = true;
        }
        raduk::core::focalcal::TrainNow now;
        now.key = key;
        now.camera = rig.cameraName;
        now.pixelUm = rig.cameraPixelUm;
        now.plain = std::fabs(rig.focalReducer - 1.0f) < 1e-3f && !rig.adcFitted;
        now.anySetBefore = !rig.focalSetTrain.empty();
        const double nominal = t.NominalFocalMm();
        const std::string folder = controls.GetOutputDir();
        Log("[FOCAL] no focal length set for this train yet (%s); looking for Jupiter runs with it in %s\n",
            key.c_str(), folder.c_str());
        workers.Spawn([now, nominal, folder]() {
            namespace fc = raduk::core::focalcal;
            std::vector<std::string> lines;
            const auto picked = fc::PickRuns(fc::FindRuns(folder, now));
            std::vector<fc::Measured> ms;
            for (const auto& r : picked) {
                ms.push_back(fc::MeasureRun(r, now.pixelUm));
                const auto& m = ms.back();
                char b[400];
                if (m.ok)
                    snprintf(b, sizeof(b), "%s: %.2f px across Jupiter's %.3f\" -> %.0f +/- %.0f mm",
                             m.file.c_str(), m.diameterPx, m.diameterArcsec, m.mm, m.sigmaMm);
                else
                    snprintf(b, sizeof(b), "%s: not measured (%s)", m.file.c_str(), m.why.c_str());
                lines.push_back(b);
            }
            const fc::Decision d = fc::Decide(ms, nominal);
            std::lock_guard<std::mutex> lk(focalCal.mx);
            focalCal.running = false;
            focalCal.done = true;
            focalCal.key = now.key;
            focalCal.runsFound = (int)picked.size();
            focalCal.result = d;
            focalCal.lines = std::move(lines);
        });
    };
    // The UI tick: a finished measurement is put in place.
    auto applyFocalCalibration = [&]() {
        raduk::core::focalcal::Decision d;
        std::string key;
        int runsFound = 0;
        std::vector<std::string> lines;
        {
            std::lock_guard<std::mutex> lk(focalCal.mx);
            if (!focalCal.done) return;
            focalCal.done = false;
            d = focalCal.result; key = focalCal.key; runsFound = focalCal.runsFound;
            lines.swap(focalCal.lines);
        }
        for (const auto& l : lines) Log("[FOCAL]   %s\n", l.c_str());
        auto& rig = raduk::core::RigConfig::Get();
        if (key != rig.TrainKey()) {
            Log("[FOCAL] the train changed while it was measured; measuring again for the new one\n");
            return;
        }
        if (runsFound == 0) {
            // Nothing to measure yet: nominal stays, and the next start-up
            // looks again (a session with this train may be recorded tonight).
            Log("[FOCAL] %s; nominal %.0f mm is used until a Jupiter session with this train is recorded\n",
                d.why.c_str(), rig.Train().NominalFocalMm());
            return;
        }
        rig.focalSetTrain = key;
        rig.focalSetAdopted = d.adopted;
        rig.focalSetMeasuredMm = d.measured ? (float)d.mm : 0.0f;
        rig.focalSetSigmaMm = d.measured ? (float)d.sigmaMm : 0.0f;
        rig.focalSetWhen = d.when;
        rig.focalSetFrom = d.measured ? d.from : std::string("the newest Jupiter session's SERs");
        rig.ApplyTrain();
        rig.SaveFocal();
        const raduk::core::ImagingTrain t = rig.Train();
        Log("[FOCAL] %s\n", d.why.c_str());
        Log("[FOCAL] set for this train, and kept until the train changes: %s (%.4f\"/px)\n",
            t.FocalLine().c_str(), t.ArcsecPx());
        const std::wstring msg = L"Focal length set for this train: " + raduk::core::ToWide(t.FocalLine());
        if (d.adopted) notifBar.NotifyWarn(msg); else notifBar.NotifyInfo(msg);
        window.SetNotifBarHeight(notifBar.Height());
    };
    auto sendReport = [&](const std::wstring& text, bool shots) {
        namespace rep = raduk::core::report;
        SYSTEMTIME lt; GetLocalTime(&lt);
        char stampBuf[32];
        snprintf(stampBuf, sizeof stampBuf, "%04d%02d%02d_%02d%02d%02d",
                 lt.wYear, lt.wMonth, lt.wDay, lt.wHour, lt.wMinute, lt.wSecond);
        rep::ReportState st;
        st.stamp = stampBuf;
        st.night = val::NightOf(lt.wYear, lt.wMonth, lt.wDay, lt.wHour);
        st.version = RADUK_VERSION_A;
        st.stage = RADUK_STAGE;   // release plan A2
#ifdef RADUK_EMULATOR
        st.emulator = true;
#endif
        auto add = [&](const char* k, const std::string& v) { st.fields.push_back({k, v}); };
        char b[96];
        add("target", targetNow());
        if (const auto* ap = profiles.Active()) add("profile", ap->name);
        add("camera", cam.IsOpen() ? "open" : "not open");
        if (cam.IsOpen()) {
            snprintf(b, sizeof b, "%.2f ms, gain %ld", cam.GetControlValue(ControlId::ExposureUs) / 1000.0,
                     (long)cam.GetControlValue(ControlId::Gain));
            add("exposure", b);
        }
        snprintf(b, sizeof b, "%dx%d %d-bit", roiWidth, roiHeight, roiBits);
        add("frame", b);
        snprintf(b, sizeof b, "%.1f fps, %u dropped", capture.Stats().fps.load(),
                 (unsigned)capture.Stats().droppedFrames.load());
        add("capture", b);
        {   // phase 188.1b: the seeing figure, and this run's so far
            const raduk::core::SeeingRun sr = capturer.RunSeeing();
            add("seeing", raduk::core::SeeingReportLine(seeingNow, capturer.IsRecording() ? &sr : nullptr));
        }
        add("recording", capturer.IsRecording() ? "yes" : "no");
        add("auto exposure", ae.IsAuto() ? "auto" : "manual");
        add("focuser", focuser.IsOpen() ? std::to_string(focuser.GetPosition()) + (focuser.IsMoving() ? " (moving)" : "")
                                         : std::string("not open"));
        add("autofocus", core.afCtl.Busy() ? "running" : "idle");
        add("mount", mount && mount->IsConnected() ? (mount->IsSlewing() ? "slewing" : "connected") : "not connected");
        add("tracker", raduk::core::AcquisitionStageName(tracker.Stage()));
        add("sky run", raduk::app::SkyRunController::PhaseName(skyRun.phase()));
        add("park", raduk::app::ParkController::Name(park.state()));

        const std::string dir = raduk::core::Paths::EnsureSub("reports") + "\\" + st.stamp;
        CreateDirectoryA(dir.c_str(), nullptr);
        if (shots) {
            // One PNG per visible window; the dialog is already hidden.
            const int n = raduk::gui::ShotAllWindows(raduk::core::ToWide(dir), L"screen");
            add("screenshots", std::to_string(n));
        }
        const std::string desc = raduk::core::ToUtf8(text);
        // Phase 180.1: what the owner marked in the feature checklist.
        int marked = 0;
        {
            char date[16];
            snprintf(date, sizeof date, "%04d-%02d-%02d", lt.wYear, lt.wMonth, lt.wDay);
            for (const auto& m : reportDialog.Marks())
                if (m.second != raduk::core::features::Result::NotTried) ++marked;
            if (marked) {
                const std::string j = raduk::core::features::ConfirmationsJson(st.stamp, RADUK_VERSION_A, date,
                                                                              reportDialog.Marks());
                if (FILE* f = fopen((dir + "\\confirmations.json").c_str(), "wb")) {
                    fwrite(j.data(), 1, j.size(), f); fclose(f);
                }
                add("feature marks", std::to_string(marked));
            }
        }
        // Phase 180.1: the report goes to GitHub (branch report/<stamp>) and
        // stops there, so it is kept whether or not Claude has credits; rig.ini
        // ReportRunsClaude=1 also starts Claude Code on it, as before.
        const bool runClaude = GetPrivateProfileIntA("Rig", "ReportRunsClaude", 0,
                                   raduk::core::RigConfig::PublicIniPath().c_str()) != 0;
        Log("[REPORT] %s: saved to %s (%d feature mark(s)); pushing to GitHub as report/%s%s\n",
            st.stamp.c_str(), dir.c_str(), marked, st.stamp.c_str(), runClaude ? ", then Claude" : "");
        notifBar.NotifyInfo(L"Report saved; pushing it to GitHub (report/" + raduk::core::ToWide(st.stamp) + L")");

        const std::string logPath = raduk::core::Paths::LogFile();
        const std::string logsDir = raduk::core::Paths::Logs();
        const std::string iniPath = raduk::core::RigConfig::PublicIniPath();
        const std::string capDir = controls.GetOutputDir();   // 2026-12-06: tonight's autorun_*.txt
        workers.Spawn([st, desc, dir, logPath, logsDir, iniPath, capDir, reportNotice, runClaude, &workers]() mutable {
            auto readAll = [](const std::string& p) {
                std::string out;
                if (FILE* f = fopen(p.c_str(), "rb")) {
                    char buf[65536]; size_t n;
                    while ((n = fread(buf, 1, sizeof buf, f)) > 0) out.append(buf, n);
                    fclose(f);
                }
                return out;
            };
            auto writeAll = [](const std::string& p, const std::string& t) {
                if (FILE* f = fopen(p.c_str(), "wb")) { fwrite(t.data(), 1, t.size(), f); fclose(f); return true; }
                return false;
            };
            // 2026-12-06 (the owner: "get Report to provide quality feedback
            // from 10 or more runs"): the tail leaves out [MOUNT-IO], so the
            // same 4000 lines cover more of the night; sequence.txt has the
            // whole session's runs, focus, recording and lock lines;
            // runs_quality.md a row per run; and tonight's ranking files.
            int removed = 0, dropped = 0;
            const std::string fullLog = readAll(logPath);
            writeAll(dir + "\\log_tail.txt", rep::LogTailWithout(fullLog, 4000, &removed, &dropped));
            writeAll(dir + "\\rig_redacted.ini", rep::RedactIni(readAll(iniPath)));
            st.files = {"log_tail.txt", "rig_redacted.ini"};
            size_t seqLines = 0;
            const std::string seq = rep::SequenceLog(fullLog, 60000, &seqLines);
            if (seqLines && writeAll(dir + "\\sequence.txt", seq)) st.files.push_back("sequence.txt");
            if (writeAll(dir + "\\runs_quality.md", rep::RunsQuality(fullLog))) st.files.push_back("runs_quality.md");
            {   // Phase 205.0: the rig model, from a read-only connection of its own, in Celsius.
                namespace rmod = raduk::core::rigmodel;
                raduk::core::telemetry::SqliteReader rmReader(raduk::core::Paths::TelemetryDir() + "\\telemetry.db");
                std::string rmWhy;
                rmod::Inputs rmIn;
                const std::string md = rmReader.Open(rmWhy) && rmod::Load(rmReader.AsQuery(), rmIn, rmWhy)
                    ? rmod::ReportMarkdown(rmod::Fit(rmIn))
                    : "# Rig model\n\ntelemetry.db could not be read: " + rmWhy + "\n";
                if (writeAll(dir + "\\rig_model.md", md)) st.files.push_back("rig_model.md");
            }
            {
                const std::string morning = st.stamp.substr(0, 8);
                WIN32_FIND_DATAA fd{};
                HANDLE h = FindFirstFileA((capDir + "\\autorun_*.txt").c_str(), &fd);
                if (h != INVALID_HANDLE_VALUE) {
                    do {
                        const std::string name = fd.cFileName;
                        if (rep::NightRankingFile(name, st.night, morning) &&
                            CopyFileA((capDir + "\\" + name).c_str(), (dir + "\\" + name).c_str(), FALSE))
                            st.files.push_back(name);
                    } while (FindNextFileA(h, &fd));
                    FindClose(h);
                }
            }
            Log("[REPORT] %s: the tail without %d [MOUNT-IO] line(s); %zu sequence line(s); %zu file(s)\n",
                st.stamp.c_str(), dropped, seqLines, st.files.size());
            writeAll(dir + "\\report.json", rep::ReportJson(desc, st));

            // The hand-off lives in the clone the app was built from:
            // tools\sky_handoff.py, a few folders above the exe.
            std::string tools, base = raduk::core::Paths::ExeDir();
            for (int up = 0; up < 5 && tools.empty(); ++up) {
                const std::string cand = base + "\\tools\\sky_handoff.py";
                if (GetFileAttributesA(cand.c_str()) != INVALID_FILE_ATTRIBUTES) tools = cand;
                const size_t sl = base.find_last_of("\\/");
                if (sl == std::string::npos) break;
                base.resize(sl);
            }
            if (tools.empty()) {
                reportNotice(true, L"Report saved in " + raduk::core::ToWide(dir) +
                             L", but tools\\sky_handoff.py was not found beside this build: send it by hand");
                return;
            }
            const std::string cmd = "python \"" + tools + "\" \"" + dir + "\" --logs \"" + logsDir + "\" --rig \"" + iniPath + "\"" +
                                    (runClaude ? "" : " --no-claude");
            SECURITY_ATTRIBUTES sa{ sizeof(sa), nullptr, TRUE };
            HANDLE out = CreateFileA((dir + "\\handoff.log").c_str(), GENERIC_WRITE, FILE_SHARE_READ, &sa,
                                     CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
            STARTUPINFOA si{}; si.cb = sizeof(si);
            si.dwFlags = STARTF_USESTDHANDLES;
            si.hStdOutput = out; si.hStdError = out; si.hStdInput = nullptr;
            PROCESS_INFORMATION pi{};
            std::vector<char> line(cmd.begin(), cmd.end()); line.push_back('\0');
            const BOOL ok = CreateProcessA(nullptr, line.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW,
                                           nullptr, nullptr, &si, &pi);
            if (out != INVALID_HANDLE_VALUE) CloseHandle(out);
            if (!ok) {
                reportNotice(true, L"Report saved in " + raduk::core::ToWide(dir) +
                             L", but Python would not start: run tools\\sky_handoff.py on it by hand");
                return;
            }
            // Debt C4: the hand-off can run for minutes; at close, leave it
            // running on its own rather than hold the window open for it.
            while (WaitForSingleObject(pi.hProcess, 250) == WAIT_TIMEOUT) {
                if (workers.Stopping()) {
                    Log("[REPORT] closing while the hand-off runs; it carries on by itself (see handoff.log)\n");
                    CloseHandle(pi.hProcess); CloseHandle(pi.hThread);
                    return;
                }
            }
            DWORD code = 1;
            GetExitCodeProcess(pi.hProcess, &code);
            CloseHandle(pi.hProcess); CloseHandle(pi.hThread);
            // The hand-off's last [HANDOFF] line says how it ended.
            std::string last;
            const std::string hl = readAll(dir + "\\handoff.log");
            for (size_t p = hl.find("[HANDOFF]"); p != std::string::npos; p = hl.find("[HANDOFF]", p + 1)) {
                const size_t e = hl.find('\n', p);
                last = hl.substr(p, e == std::string::npos ? std::string::npos : e - p);
            }
            if (!last.empty() && last.back() == '\r') last.pop_back();
            reportNotice(code != 0, (code == 0 ? L"Report on GitHub: " : L"Report saved here, pushing failed: ") +
                         raduk::core::ToWide(last.empty() ? std::string("see handoff.log in the report folder") : last));
        });
    };
    reportDialog.SetSendCallback([&](const std::wstring& text, bool shots) { sendReport(text, shots); });
    // 2026-11-22: REPORT pressed at the scope and nothing was seen. Each
    // step is logged now, and a window that cannot be shown says so.
    auto openReport = [&](const char* from) {
        Log("[REPORT] opened from %s\n", from);
        const bool shown = reportDialog.Show();
        // 2026-11-22: the owned window "could not be shown (error 0)" on the
        // owner's PC. What it looked like is logged, and a plain window is
        // tried in its place (ReportDialog::Show).
        if (!reportDialog.FailureDetail().empty())
            Log("[REPORT] the first window did not show: %s\n", reportDialog.FailureDetail().c_str());
        if (!shown) {
            Log("[REPORT] the report window could not be shown (error %lu): %s\n", reportDialog.LastError(),
                reportDialog.Describe().c_str());
            notifBar.NotifyWarn(L"REPORT: the report window could not open - see the log ([REPORT])");
            return;
        }
        const RECT r = reportDialog.Placement();
        Log("[REPORT] window shown at %ld,%ld (%ldx%ld)%s\n", r.left, r.top, r.right - r.left, r.bottom - r.top,
            reportDialog.UsedFallback() ? " - the plain fallback window" : "");
    };
    toolbar.SetReportCallback([openReport]() { openReport("the REPORT button"); });
    // 2026-11-28: the command-line tools, run inside the app.
    static raduk::gui::ToolsWindow toolsWin;
    toolsWin.SetDefaultFile(3, raduk::core::Paths::Logs() + "\\focus_history.jsonl");
    toolsWin.SetLogCallback([&](const std::string& text) {
        std::istringstream in(text);
        std::string line;
        while (std::getline(in, line)) Log("[TOOLS] %s\n", line.c_str());
    });
    toolbar.SetToolsCallback([&]() { toolsWin.Show(window.Handle()); });
    // 2026-12-15: Settings. One choice for now, the temperature unit, for the
    // whole app; saved at once, like night vision, and every window repainted.
    static raduk::gui::SettingsWindow settingsWin;
    settingsWin.SetUnitCallback([&](raduk::core::TempUnit u) {
        if (u == raduk::core::CurrentTempUnit()) return;
        raduk::core::SetTempUnit(u);
        WritePrivateProfileStringA("Rig", "TempUnit", raduk::core::TempUnitKey(u),
                                   raduk::core::RigConfig::PublicIniPath().c_str());
        Log("[SETTINGS] temperature unit: %s\n", raduk::core::TempUnitKey(u));
        for (HWND hwnd : ourWindows())
            RedrawWindow(hwnd, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN);
    });
    // Phase 210.0: the recording cache safety stop. Applied at once, to a
    // run in progress too (CaptureManager reads it per frame), and saved.
    settingsWin.SetCacheStopPct(raduk::core::RigConfig::Get().cacheStopPct);
    controls.SetCacheStopPct(raduk::core::RigConfig::Get().cacheStopPct);
    settingsWin.SetCacheStopCallback([&](int pct) {
        auto& rig = raduk::core::RigConfig::Get();
        pct = raduk::core::ClampCacheStopPct(pct);
        if (pct == rig.cacheStopPct) return;
        rig.cacheStopPct = pct;
        rig.SaveCacheStop();
        capturer.SetCacheStopPct(pct);
        controls.SetCacheStopPct(pct);
        Log("[SETTINGS] recording cache safety stop: %d%%%s\n", pct,
            capturer.IsRecording() ? " (this recording too)" : "");
        settingsWin.SetCacheStopPct(pct);
    });
    // Phase 217.0: the frame after a slew to a planet, saved at once; it
    // applies from the next slew (core/SlewFrame.h).
    settingsWin.SetSlewFrameMode(slewFrameMode);
    settingsWin.SetSlewFrameCallback([&](raduk::core::SlewFrameMode m) {
        if (m == slewFrameMode) return;
        slewFrameMode = m;
        WritePrivateProfileStringA("Rig", "SlewFrame", raduk::core::SlewFrameKey(m),
                                   raduk::core::RigConfig::PublicIniPath().c_str());
        Log("[SETTINGS] frame after a slew to a planet: %s (from the next slew)\n",
            raduk::core::SlewFrameKey(m));
        slog.System("Frame after a slew to a planet: %s", raduk::core::SlewFrameKey(m));
    });
    toolbar.SetPrefsCallback([&]() { settingsWin.Show(window.Handle()); });
    toolsWin.SetSelfTestCallback([&]() { skyRunWindow.Show(); });   // phase 195.0
    toolsWin.SetCollimateCallback([&]() {                            // phase 187.1
        collimateWindow.Update(raduk::app::BuildCollimationView(collimate));
        collimateWindow.Show();
    });
    toolsWin.SetRigModelCallback([&]() {                             // phase 205.0
        if (rigModel.State().step == raduk::app::RigModelState::Step::Idle) rigModel.Press("REFRESH");
        rigModelWindow.Update(rigModel.View(raduk::core::CurrentTempUnit()));
        rigModelWindow.Show();
    });
    toolbar.SetDbCallback([&]() {                                    // phase 206.0
        if (!dbVault.Busy()) dbVault.Press("REFRESH");
        dbWindow.Update(dbVault.View());
        dbWindow.Show();
    });
    toolsWin.SetDeleteSersCallback([&]() {                           // phase 203.6
        if (serDelete.State().step == raduk::app::SerDeleteState::Step::Idle) serDelete.Press("REFRESH");
        serDeleteWindow.Update(serDelete.View());
        serDeleteWindow.Show();
    });
    window.SetReportHandler([openReport]() { openReport("Ctrl+Shift+R"); });

    window.SetHelpToggleHandler([&]()   { doHelp(); });

    // ── Phase 132.7: the command palette (Ctrl+K) ────────────
    // Every action presses the key the main window already answers, so
    // it does exactly what its shortcut does (ActionRegistry.h).
    static raduk::gui::CommandPalette commandPalette;
    window.SetCommandPaletteHandler([&]() {
        commandPalette.Toggle(window.Handle(), [&](const raduk::gui::palette::Action& a) {
            const bool ran = a.vk ? window.RunKey(a.vk, a.shift, a.ctrl) : window.RunChar(a.ch);
            Log("[PALETTE] %s (%s)%s\n", a.label, a.shortcut, ran ? "" : " -- not answered");
        });
    });

    // Phase 50 / Graceful Exit — wired to X button, Alt+F4, and toolbar EXIT
    // Confirms if recording is active, then tears down AI/floating windows before
    // posting WM_QUIT so the cleanup sequence runs normally.
    auto doGracefulExit = [&]() {
        // Confirm if recording active
        if (capturer.IsRecording()) {
            int choice = MessageBoxW(window.Handle(),
                L"A capture is currently recording.\n\nStop recording and exit?",
                L"RadukCapture — Exit",
                MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2);
            if (choice != IDYES) return;
            core.recCtl.End(false, "the app is closing");  // not normal: no auto-stack
        }
        // Shut down floating windows and AI gracefully before message loop exits
        aiChat.Destroy();
        helpWindow.Destroy();
        objectInfo.Hide();
        notifBar.Dismiss();
        mountCtrl.Hide();
        // Phase 88: keep the rig state before the window goes. This is
        // the path that catches slider changes, which write straight to
        // the camera and are mirrored nowhere else.
        saveSession("exit");
        // Destroy main window → WM_DESTROY → PostQuitMessage → message loop exits
        DestroyWindow(window.Handle());
    };
    window.SetCloseRequestHandler([&]() { doGracefulExit(); });
    // Roadmap item 1: Windows ending the session skips every close path
    // above; the process is ended once this returns. The recording is
    // finished (drained, trailer, record) and the telemetry queue written.
    window.SetEndSessionHandler([&]() {
        Log("[EXIT] Windows is ending the session: finishing the recording first\n");
        const uint64_t pending = core.StopForExit();
        Log("[EXIT] recording finished (%llu frames were waiting): %s\n",
            (unsigned long long)pending, capturer.LastFilePath().c_str());
        if (telemetryStore) telemetryStore->Stop();
        if (g_log) fflush(g_log);
    });
    toolbar.SetExitCallback([&]()       { doGracefulExit(); });

    // Phase 50: AI Chat Panel — / key and [AI] toolbar button
    auto doAIToggle = [&]() { aiChat.Toggle(); };
    toolbar.SetAICallback([&]()         { doAIToggle(); });
    window.SetAIToggleHandler([&]()     { doAIToggle(); });

    // Phase 29: Ghost Frame Overlay — O key and [GH] toolbar button
    auto doGhostToggle = [&]() { preview.ToggleGhost(); };
    toolbar.SetGhostCallback([&]()      { doGhostToggle(); });
    window.SetGhostToggleHandler([&]()  { doGhostToggle(); });

    // Forward WM_COMMAND from main window to toolbar
    window.SetToolbarCommandHandler([&](int id) -> bool {
        return toolbar.HandleCommand((WPARAM)id);
    });

    window.SetZoomWheelHandler([&](int dir) { doZoomStep(dir); });
    window.SetScrollHandler([&](WPARAM w, LPARAM l) { return controls.HandleScroll(w, l); });
    // Phase 85: the profile's stepFine / stepCoarse finally reach
    // something. They have been saved and loaded since the profile
    // format existed and were read by nothing; Window.cpp hardcoded 10
    // and 100, which are exactly their defaults, so these fields were
    // plainly meant for these two keys all along. The handler's sign is
    // the direction the key chose; the magnitude is the profile's.
    auto profileStep = [&](int signedSteps, bool coarse) {
        if (!focuser.IsOpen()) return;
        const TargetProfile* p = profiles.Active();
        int mag = coarse ? (p ? p->stepCoarse : 100)
                         : (p ? p->stepFine   : 10);
        if (mag < 1) mag = coarse ? 100 : 10;   // a 0 in a hand-edited ini
        if (!focuser.MoveRelative(signedSteps < 0 ? -mag : mag)) {   // 161.0a
            Log("[FOCUS] step refused: %s\n", focuser.LastRefusal().c_str());
            notifBar.NotifyWarn((L"Focuser did not move: " +
                raduk::core::ToWide(focuser.LastRefusal())).c_str());
        }
    };
    window.SetFocusFineHandler  ([&](int steps) { profileStep(steps, false); });
    window.SetFocusCoarseHandler([&](int steps) { profileStep(steps, true);  });
    window.SetTrackingToggleHandler([&]() {
        if (mount && mount->IsConnected()) {
            // While guiding, the hand control's tracking reads OFF because
            // the app is driving the axes. Toggling then would fight the
            // guider, so the toggle ends guiding instead, which hands
            // tracking back on (2026-11-12).
            if (tracker.IsRunning()) {
                tracker.Reset();
                controls.SetSkyMapLocked(false);
                controls.SetPlanetLockState(false);
                Log("[MOUNT] Tracking toggle while guiding: guiding ended, hand control tracking on\n");
                notifBar.NotifyInfo(L"Guiding ended - the hand control is tracking again");
                return;
            }
            // 2026-11-21: with the mode unknown (a tracking ACK not yet
            // confirmed), T asks for ON: it turned tracking OFF when the
            // owner meant ON, because the cache it toggled was a guess.
            const bool known = mount->TrackingModeKnown();
            const auto mode  = mount->GetTrackingMode();
            const auto want  = (IMount::TrackingMode)raduk::core::ToggleTarget(
                                   known, (int)mode, (int)IMount::ALT_AZ);
            Log("[MOUNT] T: tracking %s -> %s\n",
                known ? IMount::TrackingModeName(mode) : "unknown",
                IMount::TrackingModeName(want));
            mount->SetTrackingMode(want);
            slog.Mount("Tracking toggled");
        }
    });
    window.SetJogHandler([&](int axis, int dir, bool pressed) {
        if (!mount) return;
        if (pressed) {
            if (!mount->IsConnected()) return;
            // Debt M2 (2026-12-15): an arrow-key jog is the person taking
            // over, as the mount panel's jog already said. Without this,
            // HOME kept driving under the jog and could read the jog's
            // motion as its own going the wrong way, and flip an axis.
            // UNVERIFIED(item 120): press an arrow key while HOME drives and read the [HOME] stopped line
            homeAbort("an arrow-key jog");
            rigAbort("an arrow-key jog");
            { std::lock_guard<std::mutex> lk(homeMx); homeMoves.SetCause("jog"); }
            // Phase 116: a hand on the mount ends a satellite pass.
            gotoPanel.StopSatellite("a jog");
            // Phase 93: a rate, not an index.
            //
            // SlewFixed takes one of nine presets, and this app has
            // never used anything else -- so the jog has been a
            // nine-position switch on a mount that has always had a
            // variable-rate command. The presets stay as the UI; they
            // are now a number of arcseconds per second, which is
            // what actually goes to the mount.
            //
            // Falls back when the backend says it cannot: better a
            // preset than a jog that does nothing.
            const int    preset = controls.JogRate();
            const double rateAs = raduk::core::JogRateArcsecPerSec(preset);
            warnFastJog(preset);   // phase 218.0
            bool moved = false;
            if (mount->SupportsVariableRate())
                moved = mount->SlewVariable(axis, dir, rateAs);
            if (!moved)
                mount->SlewFixed(axis, dir, preset);
            suspendTrackerForJog(true);
            slog.Mount("Arrow jog axis=%d dir=%d %.1f arcsec/s (preset %d) start",
                       axis, dir, rateAs, preset);
        } else {
            // Stop unconditionally — see MountController jog callback.
            mount->StopSlew(axis);
            suspendTrackerForJog(false);
        }
    });

    // ── WS command messages (cross-thread safe via PostMessage) ──
    // WM_USER+1  — drain APEX WebSocket command queue
    // WM_USER+10 — GoTo settle timer expired → start centroid acquisition
    window.SetUserMessageHandler([&](UINT msg) {
        if (msg == WM_USER + 12) {
            core.recCtl.ClearDerotWindow();
            {
                CaptureConfig mc = capturer.Config();
                mc.derotationStopSec = 0.0;
                // Phase 127, found by a scenario: this kept whatever the
                // last run or startup left -- the "Jupiter" prefix and a
                // 1000-frame limit -- so a pass was filed as Jupiter and
                // stopped recording after a few seconds at a high frame
                // rate. It is named for what is tracked, and the pass's
                // own end (WM_USER+13) or STOP closes it; the hour is
                // only a backstop.
                std::string name = gotoPanel.CurrentTarget();
                for (char& ch : name)
                    if (!isalnum((unsigned char)ch) && ch != '-') ch = '_';
                if (!name.empty()) mc.filePrefix = name;
                mc.limitType    = LimitType::Time;
                mc.limitTimeSec = 3600.0;
                capturer.SetConfig(mc);
            }
            if (!capturer.IsRecording()) restoreBeforeRecording();   // phase 157.0c
            if (!capturer.IsRecording() &&
                capturer.StartRecording(roiWidth, roiHeight, roiBits)) {
                usbMgr.SetCapturing(true);
                slog.Capture("Satellite pass recording");
            }
            return;
        }
        if (msg == WM_USER + 13) {
            if (capturer.IsRecording()) {
                capturer.StopRecording();
                usbMgr.SetCapturing(false);
            }
            return;
        }
        if (msg == WM_USER + 11) {
            // Phase 39: framing shot elapsed — put the camera back.
            if (framing.active.exchange(false) && cam.IsOpen()) {
                cam.SetGain(framing.savedGain);
                cam.SetExposure(framing.savedExpUs / 1000.0);
                Log("[FRAME] Restored: gain=%d exp=%.1fms\n",
                    framing.savedGain, framing.savedExpUs / 1000.0);
                slog.Camera("Framing shot ended - settings restored");
                notifBar.NotifyInfo(L"Framing shot ended - settings restored");
            }
            return;
        }
        if (msg == WM_USER + 10) {
            // Phase 182.1: GOTO + RUNS takes PLANET LOCK's full acquisition
            // (find, calibrate, centre, lock), as a night plan's visit does,
            // and starts RUNS at once: RUNS waits for the acquisition to
            // end before its first sweep or run (157.0c).
            if (runsBound.armed) {
                runsBound.armed = false;
                tracker.SetMount(mount);
                std::string acqWhy;
                if (tracker.Stage() == raduk::core::AcquisitionStage::Off && !tracker.StartAutoAcquire(acqWhy)) {
                    wchar_t msg2[200];
                    swprintf(msg2, 200, L"GOTO + RUNS: PLANET LOCK would not start: %hs", acqWhy.c_str());
                    notifBar.NotifyWarn(msg2);
                    Log("[AUTORUN] GOTO + RUNS: the lock would not start: %s\n", acqWhy.c_str());
                    return;
                }
                Log("[ACQ] GOTO + RUNS: full acquisition after the GoTo\n");
                slog.Mount("GOTO + RUNS: acquisition, then runs");
                runsBound.applyNext = true;
                std::string why;
                if (startRunsAs(why, false)) {
                    notifBar.NotifyInfo(L"GOTO + RUNS: locking, then the runs start");
                } else {
                    runsBound.applyNext = false;
                    wchar_t msg2[200];
                    swprintf(msg2, 200, L"GOTO + RUNS: runs not started: %hs", why.c_str());
                    notifBar.NotifyWarn(msg2);
                    Log("[AUTORUN] GOTO + RUNS not started: %s\n", why.c_str());
                }
                return;
            }
            // 3s post-slew settle complete — auto-start Stage 1 (Searching)
            // The render loop will auto-advance to Centering and Locked
            // as IsStable() and IsDwellMet() thresholds are met.
            if (locate.Active()) {
                // LOCATE was pressed during the settle: it owns the mount and
                // hands to PLANET LOCK itself when it finds the target.
                Log("[ACQ] Auto-start skipped: LOCATE is searching\n");
                return;
            }
            if (tracker.Stage() == raduk::core::AcquisitionStage::Off) {
                Log("[ACQ] Auto-start: Stage 1 SEARCHING (post-GoTo settle)\n");
                slog.Mount("Auto-acquisition: Searching");
                tracker.SetMount(mount);
                tracker.StartSearching();
            }
            return;
        }
        if (msg != WM_USER + 1) return;

        std::vector<RemoteCmd> cmds;
        {
            std::lock_guard<std::mutex> lk(remoteCmdMutex);
            cmds.swap(remoteCmdQueue);
        }
        for (const auto& rc : cmds) {
            if (rc.cmd == "start_capture") {
                if (!capturer.IsRecording()) {
                    Log("[WS] Remote start_capture\n");
                    slog.System("APEX: start_capture");
                    doRecord();
                }
            } else if (rc.cmd == "stop_capture") {
                if (capturer.IsRecording()) {
                    Log("[WS] Remote stop_capture\n");
                    slog.System("APEX: stop_capture");
                    capturer.StopRecording();
                    usbMgr.SetCapturing(false);
                    slog.System("USB polling restored — %s", usbMgr.StatusString());
                }
            } else if (rc.cmd == "set_gain") {
                int g = -1;
                try { if (!rc.arg.empty()) g = std::stoi(rc.arg); } catch (...) {}
                if (g >= 0 && g <= 570 && cam.IsOpen()) {
                    cam.SetGain(g);
                    controls.SyncFromCamera();
                    Log("[WS] Remote set_gain: %d\n", g);
                }
            } else if (rc.cmd == "set_exposure") {
                double ms = 0;
                try { ms = std::stod(rc.arg); } catch (...) {}
                if (ms > 0 && cam.IsOpen()) {
                    cam.SetExposure(ms);
                    controls.SyncFromCamera();
                    Log("[WS] Remote set_exposure: %.2fms\n", ms);
                }
            } else if (rc.cmd == "set_gamma") {
                int g = -1;
                try { if (!rc.arg.empty()) g = std::stoi(rc.arg); } catch (...) {}
                if (g >= 1 && g <= 100 && cam.IsOpen()) {
                    cam.SetGamma(g);
                    controls.SyncFromCamera();
                    Log("[WS] Remote set_gamma: %d\n", g);
                }
            } else if (rc.cmd == "autofocus") {
                if (!core.afCtl.Busy() && focuser.IsOpen()) {
                    Log("[WS] Remote autofocus\n");
                    slog.Focuser("APEX: autofocus triggered");
                    startAutofocus();
                }
            } else if (rc.cmd == "calibrate_focus") {
                if (!core.afCtl.Busy() && focuser.IsOpen()) {   // phase 161.3
                    Log("[WS] Remote calibrate_focus\n");
                    slog.Focuser("APEX: focuser calibration triggered");
                    calibrateFocus();
                }
            } else if (rc.cmd == "move_eaf_rel") {
                int steps = 0;
                try { if (!rc.arg.empty()) steps = std::stoi(rc.arg); } catch (...) {}
                if (steps != 0 && focuser.IsOpen() && core.afCtl.Busy()) {
                    // Debt M3: autofocus owns the focuser; a move from
                    // afar would land between its samples.
                    Log("[WS] move_eaf_rel refused: autofocus is running\n");
                    slog.Focuser("APEX: move_eaf_rel %d refused: autofocus is running", steps);
                } else if (steps != 0 && focuser.IsOpen()) {
                    Log("[WS] Remote move_eaf_rel: %d\n", steps);
                    if (!focuser.MoveRelative(steps))   // 161.0a
                        Log("[WS] move_eaf_rel refused: %s\n", focuser.LastRefusal().c_str());
                }
            } else if (rc.cmd == "focuser_trust") {
                // Phase 157.0e: the owner's answer from Dash. "restore" puts
                // the saved number back, "accept" keeps the focuser's. No motion.
                if (focuser.IsOpen() && !focuser.PositionTrusted() &&
                    (rc.arg == "restore" || rc.arg == "accept")) {
                    const bool restore = rc.arg == "restore";
                    const bool ok = restore ? focuser.RestoreSavedPosition() : focuser.AcceptReportedPosition();
                    Log("[WS] Remote focuser_trust %s: %s, pos=%d\n", rc.arg.c_str(), ok ? "done" : "FAILED",
                        focuser.GetPosition());
                    slog.Focuser("APEX: position %s: %d%s", restore ? "set back" : "accepted",
                                 focuser.GetPosition(), ok ? "" : " (failed)");
                }
            } else if (rc.cmd == "skyrun_start") {
                // Phase 156.2a: the unattended run; arg is "all" or a group list.
                startSkyRun(rc.arg);
                Log("[WS] Remote skyrun_start %s\n", rc.arg.c_str());
            } else if (rc.cmd == "skyrun_stop") {
                // STOP parks; what is left is not reached.
                skyRun.Stop(core.Clock().Now());
                Log("[WS] Remote skyrun_stop\n");
            } else if (rc.cmd == "park") {
                // Phase 156.2a: the same park as the mount window's PARK.
                requestPark("Dash");
            } else if (rc.cmd == "weather_refresh") {
                // Phase 165.4, and since 166.1 the same refresh as the app's
                // weather window: Dash mirrors it.
                refreshWeather("Dash");
            } else if (rc.cmd == "autofocus_abort") {
                if (core.afCtl.Busy()) {
                    abortAutofocus();
                    Log("[WS] Remote autofocus_abort\n");
                }
            } else if (rc.cmd == "centroid_start") {
                // Phase 65: same one-shot path as the CENTROID button, so
                // the remote and the UI cannot drift apart.
                if (tracker.Stage() == raduk::core::AcquisitionStage::Off) {
                    tracker.SetMount(mount);
                    std::string whyNot;
                    if (tracker.StartAutoAcquire(whyNot)) {
                        Log("[WS] Remote centroid_start: auto-acquire\n");
                        stepWide();   // phase 157.0c
                    } else
                        Log("[WS] Remote centroid_start refused: %s\n",
                            whyNot.c_str());
                }
            } else if (rc.cmd == "centroid_lock") {
                if (tracker.Stage() == raduk::core::AcquisitionStage::Searching && tracker.IsStable()) {
                    tracker.StartCalibration();
                    Log("[WS] Remote centroid_lock (calibrates first)\n");
                }
            } else if (rc.cmd == "centroid_roi") {
                doROILock();
                Log("[WS] Remote centroid_roi\n");
            } else if (rc.cmd == "cables_dressed") {
                // The one thing that legitimately zeroes the count. It
                // cannot be inferred -- the app cannot see a cable.
                cordWrap.CablesDressed();
                Log("[CORDWRAP] Reset - cables reported dressed\n");
                slog.Mount("Cord wrap reset");
            } else if (rc.cmd == "centroid_reset") {
                tracker.Reset();
                Log("[WS] Remote centroid_reset\n");
            } else if (rc.cmd == "mount_stop") {
                if (mount && mount->IsConnected()) {
                    // A stop ends guiding too: otherwise the guider's next
                    // rate command restarts the axes half a second later.
                    if (tracker.Stage() != raduk::core::AcquisitionStage::Off) tracker.Reset();
                    mount->StopAll();   // cancels a hand-control GoTo too
                    Log("[WS] Remote mount_stop\n");
                }
            } else if (rc.cmd == "jog") {
                if (mount && mount->IsConnected()) {
                    // Short async pulse — 250ms jog without blocking the main thread
                    int axis = (rc.arg == "N" || rc.arg == "S") ? 1 : 0;
                    int dir  = (rc.arg == "S" || rc.arg == "E") ? 1 : 0;
                    // Debt M2: a remote jog takes over from HOME and RIG
                    // CHECK as a hand jog does, before the axis moves.
                    homeAbort("a remote jog");
                    rigAbort("a remote jog");
                    { std::lock_guard<std::mutex> lk(homeMx); homeMoves.SetCause("remote jog"); }
                    IMount* mnt = mount;
                    // Like a hand jog: the guider pauses and takes the new
                    // position as its reference (it never did here).
                    const bool guiding = tracker.IsRunning();
                    if (guiding) tracker.SuspendCorrections();
                    // Debt C4: the stop after the jog always runs (no early
                    // wake), so a close mid-jog waits at most 750 ms.
                    workers.Spawn([mnt, axis, dir, guiding, &tracker]() {
                        mnt->SlewFixed(axis, dir, 5);
                        Sleep(250);
                        mnt->StopSlew(axis);
                        if (guiding) { Sleep(500); tracker.ResumeCorrections(); }
                    });
                    Log("[WS] Remote jog %s\n", rc.arg.c_str());
                }
            } else if (rc.cmd == "load_profile") {
                // Phase 57 (review G3): this block previously sat INSIDE the
                // jog handler — load_profile did nothing, and every jog also
                // tried to load a profile named "N"/"S"/"E"/"W".
                int idx = -1;
                for (int i = 0; i < (int)profiles.Profiles().size(); i++) {
                    if (_stricmp(profiles.Profiles()[i].name.c_str(), rc.arg.c_str()) == 0) {
                        idx = i; break;
                    }
                }
                if (idx >= 0) {
                    Log("[WS] Remote load_profile: %s\n", rc.arg.c_str());
                    slog.System("APEX: load_profile %s", rc.arg.c_str());
                    const TargetProfile& p = profiles.Profiles()[idx];
                    ApplyProfile(p, &cam,
                                 focuser.IsOpen() ? &focuser : nullptr,
                                 mount, slog, profileHooks);
                    controls.SetActiveProfile(idx);
                    profiles.SetActive(idx);
                    CaptureConfig cfg = capturer.Config();
                    cfg.filePrefix = p.filePrefix.empty() ? p.name : p.filePrefix;
                    capturer.SetConfig(cfg);
                } else {
                    Log("[WS] Remote load_profile: unknown '%s'\n", rc.arg.c_str());
                }
            } else if (rc.cmd == "move_eaf") {
                int pos = 0;
                try { pos = std::stoi(rc.arg); } catch (...) { continue; }
                pos = std::max(0, std::min(pos, 600000));
                if (focuser.IsOpen() && core.afCtl.Busy()) {
                    Log("[WS] move_eaf refused: autofocus is running\n");   // debt M3
                    slog.Focuser("APEX: move_eaf %d refused: autofocus is running", pos);
                } else if (focuser.IsOpen()) {
                    Log("[WS] Remote move_eaf: %d\n", pos);
                    // Phase 161.0a: guarded like any other move. A remote
                    // command cannot be asked twice, so it never overrides.
                    if (focuser.MoveTo(pos)) {
                        slog.Focuser("APEX: move_eaf %d", pos);
                    } else {
                        Log("[WS] move_eaf refused: %s\n", focuser.LastRefusal().c_str());
                        slog.Focuser("APEX: move_eaf %d refused: %s", pos, focuser.LastRefusal().c_str());
                    }
                }
            } else if (rc.cmd == "goto_target") {
                Log("[WS] Remote goto_target: %s\n", rc.arg.c_str());
                slog.Mount("APEX: goto_target %s", rc.arg.c_str());
                // Same path as sky map click — auto-loads profile + slews
                g_remoteGoTo = true;    // phase 184.1: no Sun dialog for a remote GoTo
                gotoPanel.RequestGoToByName(rc.arg);
                g_remoteGoTo = false;
            } else if (rc.cmd == "moonmap") {
                // Phase 162: "START", "NEW", "SELECT NE-A1", "MARK", ...
                // The same commands the Moon map window's buttons send.
                const size_t sp = rc.arg.find(' ');
                Log("[WS] Remote moonmap: %s\n", rc.arg.c_str());
                moonMapCommand(rc.arg.substr(0, sp),
                               sp == std::string::npos ? std::string() : rc.arg.substr(sp + 1));
            } else if (rc.cmd == "nightplan") {
                // Phase 163: "TICK Jupiter", "PLAN", "RUN", "STOP", ...
                // The same commands the Tonight tab's ticks and buttons send.
                const size_t sp = rc.arg.find(' ');
                Log("[WS] Remote nightplan: %s\n", rc.arg.c_str());
                nightPlanCommand(rc.arg.substr(0, sp),
                                 sp == std::string::npos ? std::string() : rc.arg.substr(sp + 1));
            }
        }
    });

    // ── Phase 102: the saved panel state, re-asserted ─────────
    //
    // Second and final pass, after every piece of startup wiring has
    // run and immediately before the render loop. The first pass has
    // to precede Place for the maximise ordering, but startup carries
    // on for thousands of lines afterwards and anything in there that
    // shows a window beats it silently. Exactly that happened: a loop
    // in the toolbar wiring force-showed the GoTo, help and AI chat
    // windows, so those three came back open however they were saved,
    // and the restore looked broken to the owner with no hint in the
    // log as to why.
    //
    // That loop now defers to the saved state, so this pass should be
    // a no-op -- and the log says so either way, which is the point.
    // It costs one Show or Hide per panel on a state that already
    // matches, and it means the next force-show somebody adds during
    // startup cannot quietly undo the restore.
    applySavedPanelState("final");

    Log("\n--- RADUKCAPTURE v0.9 READY  [Phase 4 Complete] ---\n");
    Log("  M7:  USB traffic manager active (EAF 10s / Mount 2s during capture)\n");
    Log("  M9:  Frame analyzer active (histogram + sharpness)\n");
    Log("  M12: WebSocket server on :8765 (APEX dashboard)\n");
    Log("  P4:  Remote commands: start/stop_capture, load_profile, move_eaf, goto_target\n");
    Log("  P4:  Session summary written to log at shutdown\n\n");
    slog.System("Ready");

    // ── Render loop ────────────────────────────────────────────
    // Frame order per tick:
    //   1. GetLatestFrame() from preview ring
    //   2. Submit to CaptureManager (if recording)
    //   3. Submit to FrameAnalyzer (always — non-blocking)
    //   4. RenderFrame() + StatusBar + EndFrame()
    //   5. ReleaseRead()
    // Every 500ms: gated readouts via USBTrafficManager

    auto lastReadout = std::chrono::steady_clock::now();

    // ── Phase 125: the scenario driver ─────────────────────────
    // One step per pass of the loop, on the UI thread, through the same
    // entry points a click or a key uses.
    if (g_scenario) {
        Log("[SCENARIO] %s: running in %s\n", g_scenario->Name().c_str(), g_scenarioDir.c_str());
    }
    bool scenarioClosing = false;
    auto scenarioStep = [&]() {
        if (!g_scenario || scenarioClosing) return;
        using AK = raduk::core::ScenarioAction::Kind;
        const raduk::core::ScenarioAction a = g_scenario->Tick(ScenarioNow());
        switch (a.kind) {
        case AK::None: break;
        case AK::Press: {
            Log("[SCENARIO] press %s\n", a.arg.c_str());
            // Phase 129: Shift+V, which a posted key cannot carry.
            if (a.arg == "SHARE VIEW" || a.arg == "SHARE VIEW ON") {
                if (a.arg == "SHARE VIEW ON") shareView.Show();
                else shareView.Toggle();
                Log("[SHARE] view %s\n", shareView.IsVisible() ? "on" : "off");
                break;
            }
            // Phase 186.1b: Ctrl+Shift+K, which a posted key cannot carry.
            if (a.arg == "RETRO SAVE") { saveRetro(); break; }
            // Phase 208.0: MOUNT CONTROL's LOCATE (which chases after a loss).
            if (a.arg == "LOCATE") { doLocate(); break; }
            // Phase 128: LOAD on a named profile, as the panel does it.
            if (a.arg.rfind("LOAD PROFILE ", 0) == 0) {
                const std::string want = a.arg.substr(13);
                int idx = -1;
                for (int i = 0; i < (int)profiles.Profiles().size(); ++i)
                    if (_stricmp(profiles.Profiles()[i].name.c_str(), want.c_str()) == 0) idx = i;
                if (!controls.LoadProfileIndex(idx))
                    g_scenario->ActionFailed("no profile called '" + want + "'");
                break;
            }
            // Phase 128: what confirming FOLLOW on the map's first NEO does.
            if (a.arg == "MAP:FOLLOW FIRST NEO") {
                const auto items = neoDesk.Positions(raduk::sky::PreciseJdNow(),
                    raduk::gui::GoToPanel::SiteObserver(), RigConfig::Get().neoMagLimit);
                if (items.empty()) g_scenario->ActionFailed("no NEO on the map to follow");
                else followNeo(items[0].target, items[0].name);
                break;
            }
#ifdef RADUK_EMULATOR
            // Phase 131: the map's FOLLOW, on the satellite arm-pass chose.
            if (a.arg == "MAP:FOLLOW ARMED SAT") {
                if (gotoPanel.ScenarioArmedName().empty())
                    g_scenario->ActionFailed("arm-pass has not picked a satellite");
                else followSat(gotoPanel.ScenarioArmedName());
                break;
            }
            // And on one with no pass at all, for the refusal.
            if (a.arg.rfind("MAP:FOLLOW SAT ", 0) == 0) {
                followSat(a.arg.substr(15));
                break;
            }
#endif
            // [PLAY]: "PLAY LAST" opens the newest .ser in the output
            // folder; "PLAY:STEP", "PLAY:GOTO 50", "PLAY:BEST" and the rest
            // drive the window (PlayerWindow::ScenarioCommand).
            if (a.arg == "PLAY LAST") {
                const std::string p = newestSer();
                if (p.empty() || !player.OpenFile(p))
                    g_scenario->ActionFailed(p.empty() ? "no .ser in the output folder" : "the player could not open " + p);
                break;
            }
            if (a.arg.rfind("PLAY:", 0) == 0) {
                if (!player.ScenarioCommand(a.arg.substr(5)))
                    g_scenario->ActionFailed("the player has nothing open, or no command '" + a.arg.substr(5) + "'");
                break;
            }
            // Phase 162: the Moon map window's buttons, and a section.
            if (a.arg == "MOONMAP:SHOW") {
                moonMap.RefreshSky();
                if (!moonMapWindow.IsVisible()) { moonMap.ViewActive(); moonMap.DisarmNew(); }
                moonMapWindow.Show();
                moonMapResumeLine();
                break;
            }
            if (a.arg.rfind("MOONMAP:", 0) == 0) {
                if (!moonMapWindow.ScenarioPress(a.arg.substr(8)))
                    g_scenario->ActionFailed("no Moon map button called '" + a.arg.substr(8) + "'");
                break;
            }
            // Phase 156.2c: the SKY RUN window, as a person would use it.
            // Phase 171: "REPORT:SEND <words>" types them and presses SEND.
            if (a.arg.rfind("REPORT:SEND ", 0) == 0) {
                reportDialog.ScenarioSend(raduk::core::ToWide(a.arg.substr(12)));
                break;
            }
            // Phase 207.0: the main window at a given size, so the tour can
            // photograph the main view's layout at the common screens.
            // "WINDOW:SIZE 1920x1080" (the outer size, as a screen would hold it).
            if (a.arg.rfind("WINDOW:SIZE ", 0) == 0) {
                int ww = 0, wh = 0;
                if (sscanf_s(a.arg.c_str() + 12, "%dx%d", &ww, &wh) != 2 || ww < 800 || wh < 560) {
                    g_scenario->ActionFailed("WINDOW:SIZE wants WIDTHxHEIGHT, at least 800x560");
                    break;
                }
                raduk::gui::Window::s_allowOversize = true;   // the runner's desktop may be smaller
                ShowWindow(window.Handle(), SW_RESTORE);
                SetWindowPos(window.Handle(), nullptr, 0, 0, ww, wh, SWP_NOZORDER | SWP_NOACTIVATE);
                RECT wr{};
                GetWindowRect(window.Handle(), &wr);
                Log("[SCENARIO] window %ldx%ld (asked %dx%d)\n", wr.right - wr.left, wr.bottom - wr.top, ww, wh);
                break;
            }
            // 207.0c: "VIEW:SIZE 1262x1000" sizes the main window so the preview
            // itself is that many DIPs (the owner's screenshots are the preview;
            // his panel is not beside it, while a runner's is).
            if (a.arg.rfind("VIEW:SIZE ", 0) == 0) {
                int vw = 0, vh = 0;
                if (sscanf_s(a.arg.c_str() + 10, "%dx%d", &vw, &vh) != 2 || vw < 300 || vh < 300 ||
                    !window.PreviewHandle()) {
                    g_scenario->ActionFailed("VIEW:SIZE wants WIDTHxHEIGHT, at least 300x300");
                    break;
                }
                raduk::gui::Window::s_allowOversize = true;
                ShowWindow(window.Handle(), SW_RESTORE);
                const float dpi = window.DpiScale();
                // Twice: the panel and strips settle after the first resize.
                for (int pass = 0; pass < 2; ++pass) {
                    RECT wr{}, pr{};
                    GetWindowRect(window.Handle(), &wr);
                    GetClientRect(window.PreviewHandle(), &pr);
                    const int ww = (wr.right - wr.left) + (int)(vw * dpi) - pr.right;
                    const int wh = (wr.bottom - wr.top) + (int)(vh * dpi) - pr.bottom;
                    SetWindowPos(window.Handle(), nullptr, 0, 0, ww, wh, SWP_NOZORDER | SWP_NOACTIVATE);
                }
                RECT pr{};
                GetClientRect(window.PreviewHandle(), &pr);
                Log("[SCENARIO] preview %dx%d (asked %dx%d)\n", (int)(pr.right / dpi), (int)(pr.bottom / dpi), vw, vh);
                break;
            }
            if (a.arg == "SKYRUN:SHOW") { skyRunWindow.Show(); break; }
            if (a.arg == "COLLIMATE:SHOW") {                                     // phase 187.1
                collimateWindow.Update(raduk::app::BuildCollimationView(collimate));
                collimateWindow.Show();
                break;
            }
            if (a.arg.rfind("COLLIMATE:", 0) == 0) {
                if (!collimateWindow.ScenarioPress(a.arg.substr(10)))
                    g_scenario->ActionFailed("the COLLIMATE window's '" + a.arg.substr(10) + "' is not available now");
                break;
            }
            if (a.arg == "WEATHER:SHOW") { weatherWindow.Show(); break; }
            if (a.arg == "TEMPERATURE:SHOW") { tempWindow.Show(); break; }   // phase 174.4
            if (a.arg == "TELEMETRY:SHOW") { deck.SetZoom(-1); deck.Show(); break; }   // phase 212.0
            if (a.arg.rfind("TELEMETRY:SCENE:", 0) == 0) {                          // phase 212.0: 1-5
                deck.Show();
                deck.SetZoom(std::atoi(a.arg.c_str() + 16) - 1);
                break;
            }
            if (a.arg.rfind("WEATHER:", 0) == 0) {
                if (!weatherWindow.ScenarioPress(a.arg.substr(8)))
                    g_scenario->ActionFailed("the weather window's '" + a.arg.substr(8) + "' is not available now");
                break;
            }
            if (a.arg.rfind("SKYRUN:", 0) == 0) {
                if (!skyRunWindow.ScenarioPress(a.arg.substr(7)))
                    g_scenario->ActionFailed("the SKY RUN window's '" + a.arg.substr(7) + "' is not available now");
                break;
            }
            if (a.arg.rfind("GOTO:", 0) == 0) {
                if (!gotoPanel.ScenarioPress(a.arg.substr(5)))
                    g_scenario->ActionFailed("no GoTo panel button called '" + a.arg.substr(5) + "'");
                break;
            }
            std::wstring w(a.arg.begin(), a.arg.end());
            if (!toolbar.PressByLabel(w) && !controls.PressByName(a.arg))
                g_scenario->ActionFailed("no button called '" + a.arg + "'");
            break;
        }
        case AK::Type: {
            const size_t sp = a.arg.find_first_of(" \t");
            const std::string field = a.arg.substr(0, sp);
            const std::string text = a.arg.substr(a.arg.find_first_not_of(" \t", sp));
            Log("[SCENARIO] type %s: %s\n", field.c_str(), text.c_str());
            if (gotoPanel.ScenarioType(field, text)) break;
            // Phase 129: the camera boxes. "ESC:GAIN" types, then Escape.
            const bool esc = field.rfind("ESC:", 0) == 0;
            std::wstring shows;
            if (controls.ScenarioTypeCameraField(esc ? field.substr(4) : field,
                                                 std::wstring(text.begin(), text.end()),
                                                 esc, shows)) {
                Log("[SCENARIO] field %s shows %ls\n", esc ? field.substr(4).c_str() : field.c_str(),
                    shows.c_str());
                break;
            }
            g_scenario->ActionFailed("no field called '" + field + "' on screen");
            break;
        }
        case AK::ArmPass: {
#ifndef RADUK_EMULATOR
            const std::string what;   // scenarios run only in the emulator build
#else
            const std::string what = gotoPanel.ScenarioArmFirstPass(atof(a.arg.c_str()));
#endif
            if (what.empty()) g_scenario->ActionFailed("no trackable pass to arm");
            else Log("[SCENARIO] armed %s (satellite clock moved %.2f h)\n", what.c_str(),
                     raduk::sky::SatClockOffsetDays() * 24.0);
            break;
        }
        case AK::Key: {
            Log("[SCENARIO] key %s\n", a.arg.c_str());
            // Phase 133.1: "+KEY" is keydown only, "-KEY" keyup only, so a
            // jog can be held for as long as the script waits.
            const bool downOnly = !a.arg.empty() && a.arg[0] == '+';
            const bool upOnly   = !a.arg.empty() && a.arg[0] == '-';
            const std::string keyName = (downOnly || upOnly) ? a.arg.substr(1) : a.arg;
            struct KN { const char* n; UINT vk; };
            static const KN kKeys[] = {
                {"ESC", VK_ESCAPE}, {"ESCAPE", VK_ESCAPE}, {"SPACE", VK_SPACE},
                {"ENTER", VK_RETURN}, {"F1", VK_F1}, {"F5", VK_F5}, {"F11", VK_F11},
                {"LEFT", VK_LEFT}, {"RIGHT", VK_RIGHT}, {"UP", VK_UP}, {"DOWN", VK_DOWN} };
            // 2026-12-15: "SHIFT+J", "CTRL+K", "CTRL+SHIFT+X". A modified key
            // is pressed through Window::RunKey, the command palette's path,
            // because a posted WM_KEYDOWN carries no Shift state and the key
            // handler reads the keyboard's. A press only, no hold.
            std::string bare = keyName;
            bool kShift = false, kCtrl = false;
            for (;;) {
                if (_strnicmp(bare.c_str(), "SHIFT+", 6) == 0) { kShift = true; bare = bare.substr(6); continue; }
                if (_strnicmp(bare.c_str(), "CTRL+", 5) == 0)  { kCtrl = true;  bare = bare.substr(5); continue; }
                break;
            }
            UINT vk = 0;
            for (const KN& k : kKeys) if (_stricmp(k.n, bare.c_str()) == 0) vk = k.vk;
            if (!vk && bare.size() == 1 && isalnum((unsigned char)bare[0]))
                vk = (UINT)toupper((unsigned char)bare[0]);
            if (!vk) { g_scenario->ActionFailed("no key called '" + keyName + "'"); break; }
            if (kShift || kCtrl) {
                if (downOnly || upOnly) { g_scenario->ActionFailed("a modified key cannot be held: " + keyName); break; }
                if (!window.RunKey(vk, kShift, kCtrl)) g_scenario->ActionFailed("nothing answers " + keyName);
                break;
            }
            if (!upOnly)   PostMessageW(window.Handle(), WM_KEYDOWN, vk, 1);
            if (!downOnly) PostMessageW(window.Handle(), WM_KEYUP, vk, 0xC0000001);
            break;
        }
        case AK::Goto:
            Log("[SCENARIO] goto %s\n", a.arg.c_str());
            gotoPanel.RequestGoToByName(a.arg);
            break;
        case AK::Tab:
            Log("[SCENARIO] tab %s\n", a.arg.c_str());
            if (!controls.OpenTabByName(a.arg))
                g_scenario->ActionFailed("no tab called '" + a.arg + "'");
            break;
        case AK::Shot: {
            const std::string dir = g_scenarioDir + "\\shots";
            CreateDirectoryA(dir.c_str(), nullptr);
            CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
            const int n = raduk::gui::ShotAllWindows(toWide(dir), toWide(a.arg));
            // Phase 126: the preview is a swap chain PrintWindow cannot
            // read, so the picture itself is saved from the renderer.
            const bool pic = preview.SaveSnapshotPNG(toWide(dir + "\\" + a.arg + "_preview.png"));
            Log("[SCENARIO] shot %s: %d windows%s\n", a.arg.c_str(), n,
                pic ? " and the preview" : ", no preview frame yet");
            if (n == 0) g_scenario->ActionFailed("no window could be captured");
            break;
        }
        case AK::Fit: {
            // Phase 178.1: every label and button in every open window,
            // measured in its own font against its own size.
            const auto sum = raduk::core::textfit::Check(raduk::gui::textfit::MeasureAll());
            for (const auto& l : sum.lines) Log("%s\n", l.c_str());
            Log("[FIT] %s: %d clipped of %d checked\n", a.arg.c_str(), sum.clipped, sum.checked);
            break;
        }
        case AK::Finish: {
            scenarioClosing = true;
            // Leave nothing running, then close the way EXIT does. The
            // recording has to be stopped first, because exiting while
            // recording asks a question nobody is there to answer.
            nightPlan.Stop("scenario finished");   // phase 163
            if (autorun.Running()) autorun.Abort("scenario finished");
            moonMap.Stop("scenario finished");
            if (capturer.IsRecording()) capturer.StopRecording(false);
            const std::string rep = g_scenario->Report("Sandbox: " + g_scenarioDir + "\n");
            if (FILE* f = fopen(g_scenarioReport.c_str(), "w")) { fputs(rep.c_str(), f); fclose(f); }
            Log("[SCENARIO] %s: %s\n", g_scenario->Name().c_str(),
                g_scenario->Passed() ? "PASS" : "FAIL");
            doGracefulExit();
            break;
        }
        }
    };

    // Phase 172.0: an Xbox controller through XInput. Every action goes
    // through a path the app already has (core/PadMap.h): jogs through the
    // arrow keys' handler, so PLANET LOCK suspends and re-centres exactly
    // as for the keys; B is ESC's emergency stop. A controller lost mid-jog
    // releases its jogs. Autofocus on Y stays off until Phase 167 closes.
    raduk::gui::GamePad gamePad;
    raduk::core::PadMapper padMap;
    Log("[PAD] XInput %s\n", gamePad.Available() ? "available" : "not found - no controller support");
    auto padTick = [&]() {
        if (!gamePad.Available()) return;
        const auto act = padMap.Update(gamePad.Read());
        if (!act.Any()) return;
        if (act.connectedChanged) {
            Log("[PAD] controller %s\n", padMap.Connected() ? "connected" : "disconnected");
            if (padMap.Connected()) notifBar.NotifyInfo(L"Controller connected: stick jogs, B stops, A locks");
            else                    notifBar.NotifyInfo(L"Controller disconnected: any jog it held was stopped");
        }
        if (act.stop) {
            Log("[PAD] B: emergency stop\n");
            window.PadEmergencyStop();
        }
        for (const auto& j : act.jogs) window.PadJog(j.axis, j.dir, j.pressed);
        if (act.rateDelta) {
            static const int kRates[] = { 5, 7, 8, 9 };   // FINE, MED, FAST, 9x
            int i = 0;
            while (i < 3 && kRates[i] != controls.JogRate()) ++i;
            i = std::max(0, std::min(3, i + act.rateDelta));
            controls.SetJogRate(kRates[i]);
            mountCtrl.SetJogRate(kRates[i]);
            Log("[PAD] jog rate %dx\n", kRates[i]);
        }
        if (act.lockToggle   && !controls.PressByName("PLANET LOCK")) Log("[PAD] A: no PLANET LOCK button\n");
        if (act.recordToggle && !controls.PressByName("RECORD"))      Log("[PAD] X: no RECORD button\n");
        if (act.autofocus    && !controls.PressByName("AUTO FOCUS"))  Log("[PAD] Y: no AUTO FOCUS button\n");
    };

    window.Run([&]() {
        {   // Phase 195.2: the window's own pulse, for the self-test's STOP
            // under load (the longest pause between two passes of this loop).
            const auto t = std::chrono::steady_clock::now();
            if (loopBeat.last.time_since_epoch().count() != 0)
                loopBeat.maxGapMs = std::max(loopBeat.maxGapMs,
                    std::chrono::duration<double, std::milli>(t - loopBeat.last).count());
            loopBeat.last = t;
        }
        scenarioStep();
        padTick();

        // Phase 128: NEO positions every ten seconds, and the fetch's news.
        for (const auto& m : neoDesk.TakeMessages()) Log("%s\n", m.c_str());
        for (const auto& m : launchDesk.TakeMessages()) Log("%s\n", m.c_str());     // 213.0
        for (const auto& m : roadsterDesk.TakeMessages()) Log("%s\n", m.c_str());   // 213.0

        // Phase 141.1: the armed mutual event, once a second.
        if (std::chrono::steady_clock::now() - lastPhemuRunTick > std::chrono::seconds(1)) {
            lastPhemuRunTick = std::chrono::steady_clock::now();
            phemuTick();
        }
        // Phase 190.1: the armed transit, once a second.
        if (std::chrono::steady_clock::now() - lastTransitTick > std::chrono::seconds(1)) {
            lastTransitTick = std::chrono::steady_clock::now();
            transitTick();
        }

        // 2026-12-11: the session's clock check, at start and every half
        // hour, for every recording's record and submission line.
        if (sessionClockOut && sessionClock.Done() && !sessionClock.Busy()) {
            sessionClockOut = false;
            raduk::net::sntp::LastCheck c;
            c.have = true;
            c.sample = sessionClock.Result();
            c.atUnix = sessionClock.CheckedUnix();
            { std::lock_guard<std::mutex> lk(sessionClockMutex); sessionClockLast = c; }
            Log("[CLOCK] %s, against %s\n", raduk::net::sntp::Describe(c.sample).c_str(),
                raduk::core::RigConfig::Get().timeServer.c_str());
            if (!c.sample.ok)   // the network may not be up yet: try again sooner
                sessionClockDue = std::chrono::steady_clock::now() +
                    std::chrono::seconds((int)raduk::net::sntp::kSessionCheckRetrySec);
        }
        // Not under the emulator: its runs are not real observations, and
        // CI has no time server to ask.
        if (!useEmulator && !sessionClockOut && std::chrono::steady_clock::now() >= sessionClockDue) {
            sessionClockDue = std::chrono::steady_clock::now() +
                std::chrono::seconds((int)raduk::net::sntp::kSessionCheckEverySec);
            if (sessionClock.Start(raduk::core::RigConfig::Get().timeServer)) sessionClockOut = true;
        }

        // Phase 141.0: the PHEMU fetch's news, and a reminder half an hour
        // before an event's recording window opens.
        for (const auto& m : phemuDesk.TakeMessages()) Log("%s\n", m.c_str());
        for (const auto& m : jupiterDesk.TakeMessages()) Log("%s\n", m.c_str());
        if (std::chrono::steady_clock::now() - lastPhemuTick > std::chrono::seconds(60)) {
            lastPhemuTick = std::chrono::steady_clock::now();
            phemuDesk.Refresh(false);   // a no-op until the cache is a month old
            jupiterDesk.Refresh(false); // a no-op while the next two days are cached
            const double now = raduk::sky::PreciseJdNow();
            bool siteKnown = false;
            const auto soon = phemuDesk.Picks(now, now + 1.0 / 24.0,
                                              raduk::gui::GoToPanel::SiteObserver(), &siteKnown);
            for (const auto& p : soon) {
                const double opens = raduk::sky::phemu::RecordStartJd(p.ev);
                const double minsToOpen = (opens - now) * 1440.0;
                if (!siteKnown || !p.greatestVisible || minsToOpen > 30.0 || minsToOpen < -5.0) continue;
                bool told = false;
                for (double g : phemuReminded) if (std::fabs(g - p.ev.greatestJd) < 1e-6) told = true;
                if (told) continue;
                phemuReminded.push_back(p.ev.greatestJd);
                Log("[PHEMU] Coming up: %s\n", raduk::sky::phemu::PickLine(p).c_str());
                notifBar.NotifyInfo(L"Mutual event: " + raduk::core::ToWide(p.ev.Describe()) +
                                    L". Start recording at " +
                                    raduk::core::ToWide(raduk::sky::phemu::IsoFromJd(opens, 0).substr(11, 5)) +
                                    L" UTC (J for details)");
            }
        }
        if (std::chrono::steady_clock::now() - lastNeoTick > std::chrono::seconds(10)) {
            lastNeoTick = std::chrono::steady_clock::now();
            neoDesk.Refresh(false);   // a no-op until six hours have passed
            const auto items = neoDesk.Positions(raduk::sky::PreciseJdNow(),
                                                 raduk::gui::GoToPanel::SiteObserver(),
                                                 RigConfig::Get().neoMagLimit);
            std::vector<raduk::gui::SkyMapWindow::NeoMark> marks;
            for (const auto& it : items) {
                raduk::gui::SkyMapWindow::NeoMark m;
                m.name = it.name; m.target = it.target;
                m.ra = it.view.raHours; m.dec = it.view.decDeg;
                m.raNext = it.view.raNext; m.decNext = it.view.decNext;
                m.mag = (float)it.view.mag; m.rateDegPerHour = (float)it.view.rateDegPerHour;
                m.distAu = it.view.earthDistAu;
                marks.push_back(m);
            }
            if ((int)marks.size() != lastNeoShown && neoDesk.Fetched() > 0) {
                lastNeoShown = (int)marks.size();
                Log("[NEO] %d on the map (of %d with tables), brighter than mag %.1f\n",
                    lastNeoShown, neoDesk.Fetched(), RigConfig::Get().neoMagLimit);
            }
            skyMap.SetNeoSummary(neoDesk.Fetched(), (float)RigConfig::Get().neoMagLimit);
            skyMap2.SetNeoSummary(neoDesk.Fetched(), (float)RigConfig::Get().neoMagLimit);
            skyMap.SetNeos(marks);
            skyMap2.SetNeos(marks);
        }
        // Phase 130: satellites every second, only while a map is open.
        if ((skyMap.IsVisible() || skyMap2.IsVisible())
            && std::chrono::steady_clock::now() - lastSatTick > std::chrono::seconds(1)) {
            lastSatTick = std::chrono::steady_clock::now();
            loadMapSats();
            const double jd = raduk::sky::PreciseJdNow();
            const auto site = raduk::gui::GoToPanel::SiteObserver();
            std::vector<raduk::gui::SkyMapWindow::SatMark> sats;
            int lit = 0;
            for (const auto& s : mapSats) {
                const auto l = raduk::sky::SatLookAt(s.sgp, jd, site);
                if (!l.ok || l.altDeg < 0.0) continue;
                const auto n = raduk::sky::SatLookAt(s.sgp, jd + 30.0 / 86400.0, site);
                raduk::gui::SkyMapWindow::SatMark m;
                m.name = s.name; m.rocket = s.rocket;
                m.ra = l.raHours; m.dec = l.decDeg;
                m.raNext = n.ok ? n.raHours : l.raHours;
                m.decNext = n.ok ? n.decDeg : l.decDeg;
                m.rangeKm = (float)l.rangeKm;
                // Seen only when lit with the observer's sky dark enough.
                m.sunlit = l.sunlit && l.sunAltDeg < raduk::sky::SAT_DARK_SUN_ALT_DEG;
                if (m.sunlit) ++lit;
                sats.push_back(m);
            }
            // The count changes every few seconds; say it once a minute.
            if ((int)sats.size() != lastSatUp
                && (lastSatUp < 0 || lastSatTick - lastSatLog > std::chrono::seconds(60))) {
                lastSatUp = (int)sats.size();
                lastSatLog = lastSatTick;
                Log("[SATMAP] %d up, %d sunlit against a dark sky\n", lastSatUp, lit);
            }
            skyMap.SetSats(sats);
            skyMap2.SetSats(sats);
        }
        // Phase 213.0: aircraft, launches and the Roadster on the maps, once
        // a second while either is open (nothing is asked while both are
        // shut). Aircraft come from phase 204's feed, straight from this PC.
        if ((skyMap.IsVisible() || skyMap2.IsVisible())
            && std::chrono::steady_clock::now() - lastExtrasTick > std::chrono::seconds(1)) {
            lastExtrasTick = std::chrono::steady_clock::now();
            const auto& rig = RigConfig::Get();
            const double nowU = raduk::net::FlightClient::NowUnix();
            const auto fsrc = raduk::net::ParseFlightSource(rig.flightSource);
            const auto fs = flights.Get();
            const bool flightsOn = fsrc != raduk::net::FlightSource::Off && raduk::net::FlightFeedActive(fs, nowU);
            std::vector<raduk::gui::SkyMapWindow::PlaneMark> planes;
            if (flightsOn && rig.SiteIsSet()) {
                for (const auto& a : fs.aircraft) {
                    if (a.onGround || !a.HasAlt()) continue;
                    const auto p = raduk::net::PredictAircraft(a, nowU);
                    if (!p.ok) continue;
                    const double ft = std::isfinite(p.altFt) ? p.altFt : a.BestAltFt();
                    const auto l = raduk::sky::AircraftLookAt(rig.siteLatDeg, rig.siteLonDeg, rig.siteElevationM,
                                                              p.latDeg, p.lonDeg, ft);
                    const auto q = raduk::net::PredictAircraft(a, nowU + 15.0);
                    const auto ln = q.ok ? raduk::sky::AircraftLookAt(rig.siteLatDeg, rig.siteLonDeg, rig.siteElevationM,
                                                                      q.latDeg, q.lonDeg, std::isfinite(q.altFt) ? q.altFt : ft)
                                         : l;
                    raduk::gui::SkyMapWindow::PlaneMark m;
                    m.hex = a.hex; m.label = a.Label(); m.type = a.type;
                    m.altDeg = l.altDeg; m.azDeg = l.azDeg; m.altNext = ln.altDeg; m.azNext = ln.azDeg;
                    m.altFt = ft; m.rangeKm = l.rangeKm;
                    planes.push_back(m);
                }
            }
            const std::string credit = fsrc == raduk::net::FlightSource::Off ? std::string()
                                     : std::string(raduk::net::FlightSourceText(fsrc));

            launchDesk.Refresh();
            const auto launches = launchDesk.Launches();
            std::vector<raduk::gui::SkyMapWindow::LaunchMarkIn> nearLaunches;
            raduk::sky::scene::LaunchCard card;
            if (const auto* nx = raduk::net::NextLaunch(launches, nowU)) {
                card.has = true;
                card.countdown = raduk::net::CountdownText(nx->netUnix, nowU);
                card.liftoff = nowU >= nx->netUnix;
                card.soon = !card.liftoff && nx->netUnix - nowU < 3600.0;
                card.name = nx->rocket.empty() ? nx->name : nx->rocket + " | " + nx->Short();
                card.sub = nx->provider;
                if (!nx->padName.empty()) card.sub += (card.sub.empty() ? "" : "  \xC2\xB7  ") + nx->padName;
                if (!nx->location.empty()) card.sub += (nx->padName.empty() ? "" : ", ") + nx->location;
                if (rig.SiteIsSet()) card.seen = raduk::net::SeenFromHere(*nx, rig.siteLatDeg, rig.siteLonDeg);
            }
            if (rig.SiteIsSet()) {
                for (const auto& L : launches) {
                    if (!raduk::net::OnHorizon(L, nowU, rig.siteLatDeg, rig.siteLonDeg)) continue;
                    raduk::gui::SkyMapWindow::LaunchMarkIn m;
                    m.where = L.location.substr(0, L.location.find(','));
                    if (m.where.empty()) m.where = L.padName;
                    m.countdown = raduk::net::CountdownText(L.netUnix, nowU);
                    m.name = L.name;
                    m.azDeg = raduk::net::PadFromSite(rig.siteLatDeg, rig.siteLonDeg, L.padLat, L.padLon).bearingDeg;
                    m.liftoff = nowU >= L.netUnix;
                    nearLaunches.push_back(m);
                }
            }

            roadsterDesk.Refresh();
            const auto rv = roadsterDesk.Where(raduk::sky::PreciseJdNow(), raduk::gui::GoToPanel::SiteObserver());
            raduk::gui::SkyMapWindow::RoadsterMark rm;
            rm.has = rv.ok; rm.ra = rv.raHours; rm.dec = rv.decDeg;
            rm.raNext = rv.raNext; rm.decNext = rv.decNext; rm.distAu = rv.distAu;

            const bool rec = capturer.IsRecording();
            for (auto* m : kMaps) {
                m->SetAircraft(planes, flightsOn, credit);
                m->SetLaunches(nearLaunches, card);
                m->SetRoadster(rm);
                m->SetRecording(rec);
            }
            // What the wall map costs, once a minute while it is open.
            if (lastExtrasTick - lastSkyMapLog > std::chrono::seconds(60)) {
                lastSkyMapLog = lastExtrasTick;
                double avg = 0, mx = 0; int frames = 0;
                if (skyMap.TakeDrawStats(avg, mx, frames))
                    Log("[SKYMAP] wall map: draw %.1f ms average, %.1f ms longest, %d frames; %d aircraft up, "
                        "launch card %s, Roadster %s%s\n", avg, mx, frames, skyMap.PlaneCount(),
                        card.has ? "on" : "none", rm.has ? "on" : "not yet", rec ? "; recording" : "");
                if (skyMap2.TakeDrawStats(avg, mx, frames))
                    Log("[SKYMAP] drive map: draw %.1f ms average, %.1f ms longest, %d frames\n", avg, mx, frames);
            }
        }
        // ── SAFETY: Feed mount watchdog every frame ────────────
        // Virtual on IMount: NexStarMount feeds its watchdog, the ASCOM and
        // emulator backends no-op. (Previously a static_cast to NexStarMount
        // here corrupted ASCOMMount instances on the CPWI path.)
        if (mount && mount->IsConnected())
            mount->Heartbeat();

        FrameSlot* frame = ring.GetLatestFrame();
        const auto& stats = capture.Stats();

        // Phase 148: a TAKE TIFF press waiting for its frame.
        if (tiffReq.pending) {
            if (capturer.IsRecording()) {
                tiffReq.pending = false;
                notifBar.NotifyWarn(L"TAKE TIFF dropped: a recording started");
                controls.SetTiffLast(L"Not taken: a recording started");
                Log("[TIFF] Dropped: a recording started\n");
            } else if (frame && frame->data && frame->timestamp > tiffReq.afterUs) {
                tiffReq.pending = false;
                takeTiffFrom(*frame);
            } else if (GetTickCount64() - tiffReq.askedAt > tiffReq.waitMs) {
                tiffReq.pending = false;
                notifBar.NotifyError(L"\u2716 TAKE TIFF: no frame came from the camera");
                controls.SetTiffLast(L"Not taken: no frame came from the camera");
                Log("[TIFF] No frame within %llu ms\n", (unsigned long long)tiffReq.waitMs);
            }
        }

        // Phases 27 & 28: feed a master build from the live stream.
        // Before the gate and before SubmitFrame, because a master is
        // built from what the sensor reports and must not be filtered
        // by a quality gate meant for pictures of planets.
        if (frame && frame->data && calib.Building()) {
            const bool done = calib.AddFrame(frame->data,
                                             (int)frame->width,
                                             (int)frame->height,
                                             frame->bitDepth);
            if (done) {
                // Read which master this was BEFORE Finish clears the
                // build flag, or the wrong file gets written.
                const bool wasDark = calib.BuildingDark();
                if (calib.Finish()) {
                    calib.SaveMaster(wasDark, calPath(wasDark));
                    Log("[CAL] Master %s built from %d frames and saved\n",
                        wasDark ? "dark" : "flat",
                        wasDark ? calib.DarkMeta().averaged
                                : calib.FlatMeta().averaged);
                    notifBar.NotifyInfo(wasDark
                        ? L"Master dark built - uncover the telescope"
                        : L"Master flat built");
                } else {
                    notifBar.NotifyWarn(L"Master build failed");
                }
                calStatus();
            } else if ((calib.BuildProgress() % 8) == 0) {
                calStatus();   // progress, not every frame
            }
        }

        // Submit to capture manager — Phase 10 quality gate
        // If GATE is enabled: only record frames meeting the seeing threshold.
        // The gate is checked against the rolling seeing score (updated ~2Hz).
        if (capturer.IsRecording()) {
            bool gateEnabled   = controls.GateEnabled();
            float gateThresh   = controls.GateThreshold();

            // Publish the policy; the CAPTURE thread does the
            // submitting now, once per frame the camera delivers.
            //
            // This loop used to call SubmitFrame() with the frame it had
            // just taken from GetLatestFrame() -- one per pass. That
            // made the recorded frame rate a property of the UI:
            // Window::Run() ends in Sleep(1), 16 ms at default Windows
            // timer granularity, so the loop tops out near 62 passes a
            // second before any rendering work at all. Everything the
            // camera produced in between was overwritten in the ring and
            // lost without a trace.
            //
            // Nothing is lost by publishing instead of deciding per
            // frame: the gate keys off a seeing score that updates at
            // about 2 Hz, and the centroid is only a hint telling the
            // writer where to measure sharpness.
            // Phase 153.2: the gate, the hints and the stops are the
            // recording controller's.
            raduk::app::RecordingFrameView rv;
            rv.valid = lastAnalysis.valid;
            rv.centroidValid = lastAnalysis.centroidValid;
            rv.centroidX = (uint32_t)lastAnalysis.centroidX;
            rv.centroidY = (uint32_t)lastAnalysis.centroidY;
            rv.sharpnessPct = lastAnalysis.sharpnessPct;
            rv.seeingScore = lastAnalysis.seeingScore;
            // Phase 157.0: and a camera gone quiet, from the capture
            // thread's newest frame time and its measured rate.
            const double fpsNow = capture.Stats().fps.load();
            const bool held = core.recCtl.Service(gateEnabled, gateThresh, rv,
                capture.Stats().lastFrameTimestamp.load(),
                fpsNow > 0.01 ? 1.0 / fpsNow : 0.0);
            if (gateEnabled) controls.SetGateActive(held);
        }

        // Submit to frame analyzer (non-blocking, always)
        if (frame)
            analyzer.Submit(frame);

        // Phase 145.2: during autofocus's fine pass, score the newest raw
        // frame on the edge metric, up to 30 times a second, over a region
        // whose size is fixed for the run. Phase 153.0: in AppCore.
        // 2026-12-12: on a star profile it scores the star's half-flux
        // diameter instead; the feed takes this once per run.
        {
            const TargetProfile* afp = profiles.Active();
            core.SetAutofocusStarTarget(afp && afp->targetType == "star");
        }
        core.FeedAutofocusFrame(frame, lastAnalysis);
        // Phase 161.1: a finished sweep's messages, on this thread.
        core.afCtl.Deliver();

        // B3: dashboard preview. The timer is checked first so the
        // subscriber count (a lock) is asked twice a second, not per pass.
        // RGB24 frames are skipped: DecimateFrame reads one sample a pixel.
        if (frame && frame->data && frame->imgType != raduk::core::ImageType::Rgb24 &&
            std::chrono::steady_clock::now() - lastPreview >= kPreviewInterval) {
            lastPreview = std::chrono::steady_clock::now();
            if (wsServer.PreviewSubscriberCount() > 0) {
                // The sharper feed (2026-12-12): one copy here; the
                // streamer's own thread decimates, encodes and sends.
                const bool bayer = raduk::core::IsBayerRaw(frame->imgType);
                previewStreamer.SubmitRaw(frame->data, (int)frame->width,
                                          (int)frame->height, frame->bitDepth, bayer);
            }
        }

        // ── COLLIMATE (phase 187.1) ───────────────────────────
        // While the tool runs: its clock, and the doughnut measured in the
        // newest frame five times a second, then drawn on the image. The
        // measure crops around the ring, so it costs little at any frame size.
        {
            static std::chrono::steady_clock::time_point lastCollimate{};
            const double nowS = core.Clock().Now();
            collimate.Tick(nowS);
            if (collimate.Active() && frame && frame->data && frame->width >= 64 && frame->height >= 64 &&
                std::chrono::steady_clock::now() - lastCollimate >= std::chrono::milliseconds(200)) {
                lastCollimate = std::chrono::steady_clock::now();
                raduk::core::CollimationFrameView cv;
                cv.data = frame->data;
                cv.width = (int)frame->width; cv.height = (int)frame->height;
                cv.bitDepth = frame->bitDepth;
                cv.rgb24 = frame->imgType == raduk::core::ImageType::Rgb24;
                double hx = 0, hy = 0, hr = 0;
                const bool hint = collimate.Hint(hx, hy, hr);
                collimate.Feed(raduk::core::MeasureDonutInFrame(cv, hx, hy, hint ? hr : 0),
                               (int)frame->width, (int)frame->height, nowS);
            }
            // A new step's buttons at once, not on the next readout tick, so
            // NEXT is live the moment the window asks for it.
            static int lastCollimateKey = -1;
            const int collimateKey = (int)collimate.GetStage() * 1000 + (int)collimate.GetPurpose() * 100 +
                                     collimate.Screw() * 10 + collimate.Round();
            if (collimateKey != lastCollimateKey) {
                lastCollimateKey = collimateKey;
                collimateWindow.Update(raduk::app::BuildCollimationView(collimate));
            }
            raduk::gui::PreviewRenderer::CollimationFigure cf;
            const auto& live = collimate.Live();
            if (collimate.Active() && live.d.valid) {
                cf.valid = true;
                cf.ringX = (float)live.d.ringX; cf.ringY = (float)live.d.ringY;
                cf.radius = (float)live.d.radiusPx;
                cf.holeX = (float)live.d.holeX; cf.holeY = (float)live.d.holeY;
                cf.fraction = (float)live.d.offsetFraction;
                cf.goal = (float)collimate.Settings().goal;
            }
            preview.SetCollimationFigure(cf);
        }

        // ── ADC alignment (Phase 35) ──────────────────────────
        //
        // Here rather than in the readout block below, because the
        // readout runs on a slower tick and GetLatestFrame() has usually
        // been consumed by then -- measured against it, the window sat
        // on "No frame - start the camera" with the camera streaming.
        //
        // Only while the window is up: a full pass over both Bayer
        // planes per frame is not worth spending on a window nobody is
        // looking at.
        if (adcAlignWindow.IsVisible() && frame && frame->data &&
            frame->width > 16 && frame->height > 16) {
            adcAlign.Push(raduk::core::ADCAlignment::MeasureBayer(
                frame->data, (int)frame->width, (int)frame->height,
                (int)frame->bitDepth,
                raduk::core::RigConfig::Get().plateScaleArcsecPx));
            adcHaveFrame = true;
        }

        // Submit latest frame to GoTo panel (for manual plate solving)
        // Also snapshot for Phase 6.6 auto-solve on Stage 3 lock
        if (frame) {
            // Always keep a fresh snapshot for auto-solve — small memcpy, ~0.9MB at ROI.
            // Phase 209.0: one byte per pixel whatever the format (it copied
            // width x height bytes of a 16-bit or RGB frame), and stamped,
            // because POINT SOLVE now solves this copy and not the GoTo
            // window's, which went stale whenever that window was closed.
            {
                const auto px = frame->imgType == raduk::core::ImageType::Rgb24
                                    ? raduk::sky::SolvePixels::Rgb24
                              : frame->bitDepth > 8 ? raduk::sky::SolvePixels::Mono16
                                                    : raduk::sky::SolvePixels::Mono8;
                if (raduk::sky::ToMono8(frame->data, frame->dataSize, frame->width,
                                        frame->height, px, lastFrameForSolve)) {
                    lastFrameSolveW = frame->width;
                    lastFrameSolveH = frame->height;
                    lastFrameSolveMs = GetTickCount64();
                    if (solveShot.Running())   // phase 209.1
                        solveShot.OnFrame(darkNow(), lastFrameSolveW, lastFrameSolveH, lastFrameForSolve);
                }
            }
            // The open GoTo window's own copy (push-to, the pixel readout)
            // from the same one-byte-per-pixel snapshot, not the raw frame.
            if (gotoPanel.IsVisible() && !lastFrameForSolve.empty())
                gotoPanel.SubmitFrame(lastFrameForSolve.data(), lastFrameSolveW, lastFrameSolveH);
            // Phase 216: a frame for the Moon anchor, when one is due and
            // the frame is the Moon's surface. Copied; matched off-thread.
            const double nowA = std::chrono::duration<double>(
                std::chrono::steady_clock::now().time_since_epoch()).count();
            if (moonAnchorOn && moonAnchor.HasAlbedo() && moonAnchor.Due(nowA) &&
                lastAnalysis.valid && lastAnalysis.surfaceTracked &&
                raduk::core::RigConfig::Get().SiteIsSet()) {
                const TargetProfile* tp = profiles.Active();
                if (tp && raduk::core::IMount::RateForTarget(tp->name.c_str()) ==
                              raduk::core::IMount::RATE_LUNAR) {
                    int bin = 1;
                    if (cam.IsOpen()) {
                        int w = 0, h = 0, b = 0; ImageType it{};
                        if (cam.GetRegion(w, h, b, it) && b > 0) bin = b;
                    }
                    double ra = 0.0, dec = 0.0;
                    const bool haveMount = mount && mount->IsConnected() && mount->GetRADec(ra, dec);
                    moonAnchor.Offer(frame->data, (int)frame->width, (int)frame->height, (int)frame->bitDepth,
                                     raduk::core::RigConfig::Get().plateScaleArcsecPx * bin,
                                     raduk::sky::PreciseJdNow(), raduk::gui::GoToPanel::SiteObserver(),
                                     haveMount, ra, dec, nowA);
                }
            }
        }

        // Keep frame bar GoTo button in sync with panel visibility
        preview.SetGoToPanelVisible(gotoPanel.IsVisible());
        preview.SetSkyMapVisible(skyMap.IsVisible() || skyMap2.IsVisible());

        // Grab latest analysis result — push to ControlPanel for GDI histogram
        bool freshAnalysis = false;
        if (analyzer.HasResult()) {
            lastAnalysis = analyzer.GetResult();
            // Phase 95: the star focus figure to the HUD. Pushed every
            // result, including the invalid ones, so a switch from a
            // star to a planet CLEARS it rather than leaving the last
            // star's HFD on screen reading as defocus.
            {
                raduk::gui::sharpness::StarFigure sf;
                sf.valid       = lastAnalysis.starValid;
                sf.hfdPx       = lastAnalysis.hfdPx;
                sf.fwhmPx      = lastAnalysis.fwhmPx;
                sf.fwhmValid   = lastAnalysis.fwhmValid;
                sf.saturated   = lastAnalysis.starSaturated;
                sf.arcsecPerPx = raduk::core::RigConfig::Get().plateScaleArcsecPx;
                preview.SetStarFigure(sf);
            }
            // The focus verdict. A new target drops the reference: a
            // figure measured on Jupiter says nothing about Vega.
            {
                const std::string tgt = profiles.Active() ? profiles.Active()->name : std::string();
                if (tgt != focusRefTarget) {
                    if (focusRef.HasReference() || focusRef.Measuring())
                        Log("[FOCUS] target %s -> %s: reference dropped\n",
                            focusRefTarget.c_str(), tgt.c_str());
                    focusRef.Reset();
                    focusRefTarget = tgt;
                }
                const bool hadRef = focusRef.HasReference();
                if (lastAnalysis.valid) focusRef.Submit(lastAnalysis.sharpnessPct);
                if (!hadRef && focusRef.HasReference())
                    Log("[FOCUS] reference %.1f%% for %s\n", focusRef.Reference(), tgt.c_str());
                raduk::gui::sharpness::FocusFigure ff;
                ff.show   = true;
                ff.state  = (int)focusRef.State();
                ff.nowPct = focusRef.Now();
                ff.refPct = focusRef.Reference();
                preview.SetFocusFigure(ff);
                sharpWindow.SetFocusFigure(ff);
                histWindow.SetFocusState(focusRef.State());   // phase 172 finding 3
            }
            // 2026-12-19: the target's light, for autofocus's fit of the
            // standard exposure and its clip check (AutofocusController).
            if (cam.IsOpen()) {
                raduk::profiles::LightNow ln;
                ln.measured    = lastAnalysis.valid && lastAnalysis.targetFound;
                ln.highlightDN = lastAnalysis.targetHighlightDN;
                ln.clipPct     = lastAnalysis.targetClipPct;
                ln.exposureMs  = cam.GetControlValue(ControlId::ExposureUs) / 1000.0;
                ln.gain        = (int)cam.GetControlValue(ControlId::Gain);
                core.afCtl.NoteLight(ln);
            }
            freshAnalysis = true;
        }

        // Phase 186.1: retro-record's ring, sized from the frames actually
        // arriving (their size and rate) and RetroRamPercent of the RAM free.
        // Set up again only when the frame size changes or it is turned on,
        // never while a save is reading it; checked once a second.
        {
            static double retroNext = 0.0;
            static size_t retroBytes = 0;
            static float  retroSecs = 0.0f;
            const double nowS = darkNow();
            const auto& rc = raduk::core::RigConfig::Get();
            // Phase 190.1: a transit's countdown may ask for more than rig.ini.
            const float retroWant = (std::max)(rc.retroSeconds, g_retroMinSec.load());
            // 190.1: a pass with no new frame does not use up the second when
            // the ring still has to be sized: at a slow frame rate most passes
            // have none, and the ring waited many seconds (the transit
            // scenario at 10 fps never saw it set up).
            if (nowS >= retroNext && (retroWant <= 0.0f || (frame && frame->dataSize))) {
                retroNext = nowS + 1.0;
                if (retroWant <= 0.0f) {
                    if (!g_retroSaving.load() && g_retroOn.exchange(false)) {   // 190.1: not under a save, so the ring is let go after it
                        g_retro.Configure(0, 0);
                        retroBytes = 0;
                        g_retroCapSec.store(0.0f); g_retroRamLimited.store(false);
                        Log("[RETRO] off\n");
                    }
                } else if (frame && frame->dataSize && !g_retroSaving.load() &&
                           frame->imgType != raduk::core::ImageType::Rgb24 &&
                           (frame->dataSize != retroBytes || retroWant != retroSecs)) {
                    const double fpsNow = capture.Stats().fps.load();
                    MEMORYSTATUSEX ms{}; ms.dwLength = sizeof(ms);
                    GlobalMemoryStatusEx(&ms);
                    const uint64_t budget = (uint64_t)(ms.ullAvailPhys * (rc.retroRamPercent / 100.0));
                    const auto sz = raduk::core::SizeRetroRing(retroWant, fpsNow > 1 ? fpsNow : 30.0,
                                                               frame->dataSize, budget);
                    g_retroOn.store(false);
                    if (g_retro.Configure(sz.frames, frame->dataSize)) {
                        retroFmt.w = (int)frame->width; retroFmt.h = (int)frame->height;
                        retroFmt.bits = frame->bitDepth > 8 ? 16 : 8;
                        retroFmt.bayer = rc.cameraColor && raduk::core::IsBayerRaw(frame->imgType);
                        retroBytes = frame->dataSize;
                        retroSecs = retroWant;
                        g_retroCapSec.store((float)sz.seconds);       // 186.1b: the status window's row
                        g_retroRamLimited.store(sz.ramLimited);
                        g_retroOn.store(true);
                        Log("[RETRO] ring %zu frames of %ux%u (%.1f s at %.0f fps, %.2f GB)%s\n",
                            sz.frames, frame->width, frame->height, sz.seconds, fpsNow,
                            sz.frames * (double)frame->dataSize / 1e9,
                            sz.ramLimited ? " - cut to fit RetroRamPercent" : "");
                        if (sz.ramLimited)
                            notifBar.NotifyWarn(L"RETRO: fewer seconds kept than asked - RAM limit (RetroRamPercent)");
                    } else {
                        retroBytes = frame->dataSize; retroSecs = retroWant;   // do not retry every second
                        g_retroCapSec.store(0.0f); g_retroRamLimited.store(false);
                        Log("[RETRO] could not set up the ring (%zu frames of %zu bytes)\n", sz.frames, frame->dataSize);
                        notifBar.NotifyError(L"RETRO: could not reserve the RAM - lower RetroSeconds");
                    }
                }
            }
            const int rr = retroResult.exchange(0);
            if (rr) {
                std::string t, audit;
                { std::lock_guard<std::mutex> lk(retroResultMx); t = retroResultText; audit = retroAuditText; }
                Log("[RETRO] %s\n", t.c_str());
                // Phase 186.1b: the saved SER read back (phase 146.1's audit).
                if (!audit.empty()) Log("[RETRO] audit: %s\n", audit.c_str());
                if (rr > 0)                              notifBar.NotifyInfo(L"RETRO: saved - see the log for the file");
                else if (t.rfind("saved in part", 0) == 0) notifBar.NotifyWarn(L"RETRO: saved in part - see the log for why");
                else                                     notifBar.NotifyError(L"RETRO: the save failed - see the log");
            }
        }

        // Phase 188.1: seeing in arcseconds, in the mode rig.ini names
        // (SeeingMode=planet|dimm, the owner's choice of 2026-12-05).
        // Planet: the analyser's centroid on each fresh result, at its
        // frame's own time. DIMM: the two split images found in the newest
        // frame (a full pass, so only on frames of 2.1 Mpx or less: use an
        // ROI on the star). A figure every 5 s, on the HUD and in the log.
        {
            const auto& rc = raduk::core::RigConfig::Get();
            raduk::core::SeeingFeed::Config sc = seeingFeed.Cfg();
            sc.mode = raduk::core::ParseSeeingMode(rc.seeingMode);
            sc.arcsecPerPx = rc.plateScaleArcsecPx;
            sc.apertureMm = rc.apertureMm;
            sc.holeMm = rc.dimmHoleMm;
            sc.separationMm = rc.dimmSeparationMm;
            sc.starTarget = analyzer.StarMode();
            seeingFeed.Configure(sc);
            const double nowS = darkNow();
            if (sc.mode == raduk::core::SeeingMode::PlanetOnly) {
                if (freshAnalysis && lastAnalysis.valid && lastAnalysis.centroidValid && lastAnalysis.frameTimeUs)
                    seeingFeed.Push(lastAnalysis.frameTimeUs * 1e-6, lastAnalysis.centroidX, lastAnalysis.centroidY);
            } else if (frame && frame->data && frame->frameNumber != seeingLastFrame &&
                       (size_t)frame->width * frame->height <= 2100000u) {
                seeingLastFrame = frame->frameNumber;
                const int ch = frame->imgType == raduk::core::ImageType::Rgb24 ? 3 : 1;
                seeingFeed.PushPair(frame->timestamp * 1e-6,
                    raduk::core::FindTwoSpots(frame->data, (int)frame->width, (int)frame->height,
                                              frame->bitDepth, ch));
            }
            // Phase 188.1b: the exposure, read only when a figure is due, so
            // a long one marks the figure rough in either mode.
            if (seeingFeed.Due(nowS) && cam.IsOpen())
                seeingFeed.SetExposureMs(cam.GetControlValue(ControlId::ExposureUs) / 1000.0);
            if (seeingFeed.Tick(nowS)) {
                wchar_t sb[128] = L"";
                if (seeingFeed.Ok()) {
                    // 188.1b: a shake names its frequency on the HUD.
                    wchar_t sh[32] = L"";
                    if (seeingFeed.ShakeHz() > 0) swprintf(sh, 32, L"  SHAKE %.1f Hz", seeingFeed.ShakeHz());
                    swprintf(sb, 128, L"SEEING %s%.2f\"  %s%s", seeingFeed.Rough() ? L"~" : L"",
                             seeingFeed.Arcsec(),
                             sc.mode == raduk::core::SeeingMode::DimmMask ? L"DIMM" : L"planet", sh);
                }
                preview.SetSeeingText(sb);
                if (seeingFeed.Text() != seeingLastText || seeingFeed.Ok()) {
                    Log("[SEEING] %s: %s\n", raduk::core::SeeingModeName(sc.mode), seeingFeed.Text().c_str());
                    seeingLastText = seeingFeed.Text();
                }
                // 188.1b: what the status window, Dash and REPORT read.
                seeingNow.ok      = seeingFeed.Ok();
                seeingNow.arcsec  = seeingFeed.Arcsec();
                seeingNow.rough   = seeingFeed.Rough();
                seeingNow.shakeHz = seeingFeed.ShakeHz();
                seeingNow.mode    = sc.mode;
                seeingNow.text    = seeingFeed.Text();
                if (seeingFeed.Ok())
                    capturer.NoteSeeing(seeingFeed.Arcsec(), seeingFeed.Rough(), seeingFeed.ShakeHz(), sc.mode);
                // The shake warning, naming the frequency: once, then at
                // most every 10 minutes while it lasts.
                if (seeingFeed.Ok() && seeingFeed.ShakeHz() > 0 && nowS - seeingShakeSaidAt >= 600.0) {
                    seeingShakeSaidAt = nowS;
                    const std::string w = raduk::core::ShakeWarning(seeingFeed.ShakeHz());
                    Log("[SEEING] shake %s (%.2f\" rms, left out of the figure)\n", w.c_str(), seeingFeed.ShakeArcsec());
                    notifBar.NotifyWarn(L"SHAKE " + raduk::core::ToWide(w));
                    window.SetNotifBarHeight(notifBar.Height());
                }
            }
        }

        if (lastAnalysis.valid)
            controls.UpdateAnalysis(lastAnalysis);

        // Phase 176.5: LOCATE, driven from the frames themselves.
        {
            using LS = raduk::core::LocateSearch::State;
            using AS = raduk::core::AcquisitionStage;
            const double tNow = std::chrono::duration<double>(
                std::chrono::steady_clock::now().time_since_epoch()).count();
            // Phase 208.0: what CHASE needs, recorded while PLANET LOCK is on
            // (any stage): every analysed frame in sensor pixels, the lock's
            // calibration, and the hand control's position every 2 s and on
            // the first frame without the planet.
            const AS stg0 = tracker.Stage();
            if (freshAnalysis && lastAnalysis.valid && stg0 != AS::Off && !locate.Active()) {
                raduk::core::ChaseSample cs;
                cs.t = tNow;
                cs.valid = lastAnalysis.centroidValid;
                cs.x = roiStartX + lastAnalysis.centroidX;
                cs.y = roiStartY + lastAnalysis.centroidY;
                cs.driven = stg0 == AS::Calibrating || stg0 == AS::Centering || stg0 == AS::Locked;
                chaseRec.Add(cs);
                raduk::core::ChaseFrame fr;
                fr.sensorW = (float)cam.MaxWidth(); fr.sensorH = (float)cam.MaxHeight();
                fr.roiX0 = (float)roiStartX; fr.roiY0 = (float)roiStartY;
                fr.roiX1 = (float)(roiStartX + roiWidth); fr.roiY1 = (float)(roiStartY + roiHeight);
                fr.altDeg = (float)chaseRun.altDeg;
                fr.plateScale = raduk::core::RigConfig::Get().plateScaleArcsecPx;
                chaseRec.NoteFrame(fr);
                const bool firstMiss = !cs.valid && !chaseRun.missRead;
                if (cs.valid) chaseRun.missRead = false;
                if ((tNow - chaseRun.lastMountRead >= 2.0 || firstMiss) && mount && mount->IsConnected()) {
                    chaseRun.lastMountRead = tNow;
                    if (firstMiss) chaseRun.missRead = true;
                    double mr = 0, md = 0;
                    if (mount->GetRADec(mr, md)) {
                        chaseRec.NoteMount(tNow, mr, md);
                        double a = 0, z = 0;
                        altAzTrueNow(mr, md, a, z);
                        if (a > 0) chaseRun.altDeg = a;
                    }
                    const auto cal = tracker.Calibration();   // kept here after an abandon discards it
                    if (cal.valid) {
                        raduk::core::ChaseAxes ax;
                        ax.valid = true;
                        ax.ex = cal.exPerMs; ax.ey = cal.eyPerMs; ax.nx = cal.nxPerMs; ax.ny = cal.nyPerMs;
                        ax.offsetAs = raduk::core::CentroidTracker::GUIDE_OFFSET_AS;
                        ax.calAltDeg = cal.altDeg;
                        ax.when = tNow;
                        chaseRec.NoteAxes(ax);
                    }
                }
                // Offered once per loss, never started by itself.
                double tLast = 0;
                if (chaseRec.Lost(tNow, &tLast) && chaseRun.offeredFor != tLast) {
                    chaseRun.offeredFor = tLast;
                    const auto L = raduk::core::AnalyseLoss(chaseRec.Samples(), chaseRec.Axes(), chaseRec.Frame());
                    if (L.nearEdge) {
                        Log("[CHASE] the planet left the frame: %s\n", L.Summary().c_str());
                        slog.Mount("The planet left the frame (%s): LOCATE chases it", raduk::core::ChaseCauseName(L.cause));
                        notifBar.NotifyWarn(L"The planet left the frame (" + raduk::core::ToWide(raduk::core::ChaseCauseName(L.cause))
                                            + L"). Press LOCATE to chase it.");
                    } else {
                        // Gone from the middle of the frame: cloud, dew or focus, not motion. LOCATE
                        // still looks there first if pressed.
                        Log("[CHASE] the planet went from view %.0f px inside the frame, not out of it (cloud, dew or focus?): %s\n",
                            L.edgePx, L.Summary().c_str());
                    }
                }
            }
            if (locate.Active()) {
                // 208.0: every frame watched while the mount moves, not only
                // the looks.
                if (freshAnalysis && locate.GetState() == LS::Moving)
                    locate.OnMovingFrame(lastAnalysis.valid && lastAnalysis.centroidValid);
                locate.Tick(tNow);
                if (freshAnalysis && locate.Looking()) {
                    const bool seen = lastAnalysis.valid && lastAnalysis.centroidValid;
                    // Every detection attempt at a look, with why not.
                    Log("[LOCATE] look frame: %s (SNR %.1f, peak %d%s)\n", seen ? "the planet" : "nothing",
                        lastAnalysis.centroidSnr, (int)lastAnalysis.centroidPeak,
                        lastAnalysis.centroidTooFaint ? ", too faint" : "");
                    locate.OnLook(seen);
                }
            }
            auto handToLock = [&]() {
                // Hand to PLANET LOCK from the full frame; the owner's
                // frame comes back once it has locked.
                chaseRun.on = false;   // 208.0: the centring GoTo, if any, has gone
                locateFrame.restoreOnLock = true;
                notifBar.NotifyInfo(L"LOCATE: found it - handing to PLANET LOCK");
                if (tracker.Stage() == AS::Off) doAcquireToggle();
            };
            const LS st = locate.GetState();
            if (st != locateFrame.lastState) {
                locateFrame.lastState = st;
                if (st == LS::Looking && mount && mount->IsConnected()) {
                    // 208.0: where each look really was.
                    double ma = 0, mz = 0;
                    const auto cur = locate.Cur();
                    if (mount->GetAltAz(ma, mz))
                        Log("[LOCATE] looking at %.2f, %.2f deg from the start: the hand control says alt %.3f az %.3f\n",
                            cur.dx, cur.dy, ma, mz);
                }
                if (st == LS::Found) {
                    // Phase 208.0: off the middle of the frame, one GoTo
                    // brings it to the middle first, by the session's last
                    // lock calibration (2026-12-11: found 0.35 deg off at
                    // the edge, then PLANET LOCK refused to calibrate there).
                    bool centring = false;
                    const auto& ax = chaseRec.Axes();
                    if (lastAnalysis.valid && lastAnalysis.centroidValid && ax.valid) {
                        const float dx = roiStartX + lastAnalysis.centroidX - cam.MaxWidth() * 0.5f;
                        const float dy = roiStartY + lastAnalysis.centroidY - cam.MaxHeight() * 0.5f;
                        double sx = 0, sy = 0;
                        if ((std::fabs(dx) > 0.25f * cam.MaxWidth() * 0.5f || std::fabs(dy) > 0.25f * cam.MaxHeight() * 0.5f)
                            && ax.PlanetOffset(dx, dy, (float)chaseRun.altDeg, sx, sy)) {
                            const auto cur = locate.Cur();
                            if (locate.moveTo(cur.dx + sx / 3600.0, cur.dy + sy / 3600.0)) {
                                locateCentre.on = true; locateCentre.t0 = tNow; locateCentre.moved = false;
                                centring = true;
                                Log("[LOCATE] found at (%.0f, %.0f) px, off the middle: centring by %+.0f\", %+.0f\" before PLANET LOCK\n",
                                    dx, dy, sx, sy);
                            }
                        }
                    } else if (lastAnalysis.valid && lastAnalysis.centroidValid) {
                        Log("[LOCATE] found; no lock calibration this session to centre it by, so PLANET LOCK starts where it is\n");
                    }
                    if (!centring) handToLock();
                } else if (st == LS::NotFound || st == LS::Aborted) {
                    chaseRun.on = false;
                    locateRestoreFrame("LOCATE ended");
                    notifBar.NotifyWarn(L"LOCATE: not found (" + raduk::core::ToWide(locate.Reason())
                                        + L")");
                }
            }
            if (locateCentre.on) {
                // Settled 2 s after the centring GoTo, or 60 s at most.
                const bool slewing = mount && mount->IsConnected() && mount->IsSlewing();
                if (!slewing && !locateCentre.moved) { locateCentre.moved = true; locateCentre.t0 = tNow; }
                if ((locateCentre.moved && tNow - locateCentre.t0 >= 2.0) || tNow - locateCentre.t0 >= 60.0) {
                    locateCentre.on = false;
                    handToLock();
                }
            }
            if (locateFrame.restoreOnLock) {
                const auto stg = tracker.Stage();
                if (stg == AS::Locked) {
                    locateFrame.restoreOnLock = false;
                    locateFrame.cx = roiStartX + roiWidth / 2;   // centred by the lock
                    locateFrame.cy = roiStartY + roiHeight / 2;
                    locateRestoreFrame("LOCATE locked");
                } else if (stg == AS::Off) {
                    locateFrame.restoreOnLock = false;          // lock refused or stopped
                    locateRestoreFrame("LOCATE lock ended");
                }
            }
        }

        // Phase 21: feed clip percentage to preview for clipping overlay
        if (lastAnalysis.valid)
            preview.SetClipPct(lastAnalysis.clipPct);

        // Phase 25a: push sharpness sample to quality bar graph
        if (lastAnalysis.valid)
            preview.PushQualitySample(lastAnalysis.sharpnessPct);

        // Phase 75: camera source for the motion plot. The planet centroid
        // resolves a few arcseconds of mount movement that the 500ms alt/az
        // poll cannot see at all, which is the whole point at FINE rate.
        // Only on a FRESH analysis - re-pushing the same centroid every
        // render tick would fake a stationary trail.
        if (freshAnalysis && lastAnalysis.valid && lastAnalysis.centroidValid) {
            mountCtrl.FeedCameraMotion(
                lastAnalysis.centroidX + roiFollow.OffsetX(),
                lastAnalysis.centroidY + roiFollow.OffsetY(),
                raduk::core::RigConfig::Get().plateScaleArcsecPx,
                std::chrono::duration<double>(
                    std::chrono::steady_clock::now()
                        .time_since_epoch()).count());
        }

        // Phase 23: sync manual offset slider → preview each frame
        if (preview.RGBAlignEnabled())
            preview.SetRGBAlignManual(controls.GetRGBManual());

        // Phase 9: feed sharpness to autofocus scan if running
        // Submit ONLY on a fresh analyzer result — the same fix the tracker
        // got below, which autofocus never received. Submitting every render
        // tick (~60Hz) pushed the SAME stale sharpnessPct repeatedly, and
        // AutofocusRoutine counts pushes, not distinct measurements: its
        // framesPerStep=8 was satisfied in ~8 ticks (~130ms) by 8 copies of
        // one analysis. So each V-curve point carried full single-frame
        // seeing noise instead of an 8-frame average — exactly why the fit
        // is unreliable in poor seeing.
        // 2026-11-07, Saturn: the Laplacian sharpness (even uncapped) was
        // flat across the sweep and jumped with exposure. Autofocus is fed
        // the planet's half-flux diameter instead, as 1000/HFD, and only
        // from frames where it was measured.
        core.FeedAutofocusAnalysis(lastAnalysis, freshAnalysis);   // phase 153.0

        // Phase 155.4: the frame, into the validation log: a real target,
        // not during a sweep (defocus is not the sky) or a slew.
        if (freshAnalysis && lastAnalysis.valid && !core.afCtl.Busy() &&
            lastAnalysis.highlightDN >= raduk::core::SeeingMonitor::kMinHighlightDN &&
            !(mount && mount->IsSlewing())) {
            val::Frame vf;
            vf.ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                        std::chrono::steady_clock::now().time_since_epoch()).count();
            vf.target = targetNow();
            vf.sharpnessPct = lastAnalysis.sharpnessPct;
            vf.highlightDN = lastAnalysis.highlightDN;
            vf.normalisedSeeing = raduk::core::SeeingMonitor::Normalised(
                lastAnalysis.sharpnessPct, lastAnalysis.highlightDN);
            vf.targetHighlightDN = lastAnalysis.targetHighlightDN;
            vf.targetClipPct = lastAnalysis.targetClipPct;
            vf.targetFramePct = lastAnalysis.targetFramePct;
            vf.exposureMs = cam.GetControlValue(ControlId::ExposureUs) / 1000.0;
            vf.gain = (double)cam.GetControlValue(ControlId::Gain);
            if (const TargetProfile* ap = profiles.Active(); ap && ap->HasBand()) {
                vf.bandFloorMs = ap->bandFloorMs;
                vf.bandCeilMs = ap->bandCeilMs;
            }
            std::lock_guard<std::mutex> lk(valMu);
            valTarget = vf.target;
            valLog.AddFrame(vf);
        }
        if (std::chrono::steady_clock::now() >= valNextWrite) {
            valNextWrite = std::chrono::steady_clock::now() + std::chrono::minutes(5);
            writeValidation();
        }

        // Phase 133.2: say so when the target fades during a sweep or a
        // recording. The flux watched does not change with focus, so a
        // sweep cannot set it off; an exposure or gain change resets it.
        if (autofocus.IsRunning() || capturer.IsRecording()) {
            if (freshAnalysis && lastAnalysis.valid && lastAnalysis.focusValid &&
                lastAnalysis.targetFlux > 0.0f) {
                const FadeAlert fade = fadeWatch.Add(
                    std::chrono::duration<double>(
                        std::chrono::steady_clock::now().time_since_epoch()).count(),
                    lastAnalysis.targetFlux,
                    (long)cam.GetControlValue(ControlId::ExposureUs),
                    (int)cam.GetControlValue(ControlId::Gain));
                if (fade.fired) {
                    lastFadeAt = std::chrono::steady_clock::now();   // 139.3
                    const wx::SiteWeather w = weatherNow((int64_t)std::time(nullptr));
                    const std::string dew = w.fresh ? w.dewRisk : std::string();
                    const std::wstring msg = FadeMessage(fade, dew);
                    Log("[FADE] target down %.0f%% in %.0f s (dew risk %s)\n",
                        fade.dropFrac * 100.0, fade.windowSec,
                        !dew.empty() ? dew.c_str() : "unknown");
                    notifBar.NotifyWarn(msg);
                }
            }
        } else {
            fadeWatch.Reset();
        }

        // Phase 138: every analysed frame of a target, outside a focus
        // sweep, counts toward the hour's measured seeing -- not only
        // during Autorun, which is phase 114's own use below.
        if (freshAnalysis && lastAnalysis.valid && !core.afCtl.Busy())
            seeingTally.Measured(raduk::core::SeeingMonitor::Normalised(
                                     lastAnalysis.sharpnessPct, lastAnalysis.highlightDN),
                                 targetNow());
        if (seeingTally.Due((int64_t)std::time(nullptr))) {
            // Phase 165.2: the forecast counts while it covers the hour,
            // from whichever source gives it.
            const wx::SiteWeather w = weatherNow((int64_t)std::time(nullptr));
            raduk::core::SeeingForecast f;
            if (w.seeing7Timer)  f.seeing7Timer = *w.seeing7Timer;
            if (w.wind200hPaKmh) f.jet200Kmh = *w.wind200hPaKmh;
            if (w.wind250hPaKmh) f.jet250Kmh = *w.wind250hPaKmh;
            if (f.Any()) seeingTally.Forecast(f);
            else         seeingTally.ClearForecast();
            // Phase 196.0: the hour as numbers, before TakeLine clears it.
            tel::Emit(tel::SeeingRow(seeingTally.Peek(), tel::UtcMsNow(), seeingTally.PeriodSec(), tel::SessionId()));
            slog.Seeing("%s", seeingTally.TakeLine((int64_t)std::time(nullptr)).c_str());
        }

        // Phase 114. Not during a sweep: defocus is not the sky.
        if (freshAnalysis && lastAnalysis.valid && autorun.Running() &&
            !core.afCtl.Busy()) {
            seeing.Push(std::chrono::duration<double>(
                            std::chrono::steady_clock::now().time_since_epoch()).count(),
                        lastAnalysis.sharpnessPct, lastAnalysis.highlightDN);
        }

        // Phase 211: a stalled window loop, said out loud. 2026-12-19, 22:28
        // and 22:33: no mount position was recorded for 67 s and 49 s while
        // a 4K recording's backlog drained, and the jump the owner saw fell
        // inside the second gap. Which part stopped is not known from that
        // night's data. This loop feeds PLANET LOCK its positions, so if it
        // is the part that stops, the lock loses the target with nothing
        // wrong in the sky. The next night's log says which.
        {
            static auto s_loopLast = std::chrono::steady_clock::time_point{};
            const auto nowLoop = std::chrono::steady_clock::now();
            if (s_loopLast.time_since_epoch().count() != 0) {
                const double gapS = std::chrono::duration<double>(nowLoop - s_loopLast).count();
                if (gapS > 1.5)
                    Log("[LOOP] the window loop stalled %.1f s (recording %s, %llu frames in RAM, "
                        "lock %s)\n", gapS, capturer.IsRecording() ? "on" : "off",
                        (unsigned long long)capturer.BufferPending(),
                        raduk::core::AcquisitionStageName(tracker.Stage()));
            }
            s_loopLast = nowLoop;
        }

        // Phase 211: the Moon's own motion into the lock's base rates.
        // 2026-12-19, 22:44 to 23:07: with nothing driving it the hand
        // control ran 0.17 deg ahead in alt, which is the Moon's motion
        // against the stars (9.4' predicted), and 0.60 deg in az, most of
        // it the mount's own creep. The first is known in advance, so the
        // lock starts with it instead of its integral finding it again
        // after every calibration and every loss; the second is still the
        // integral's. Every 30 s, because the rate changes with the hour.
        {
            static auto s_tmNext = std::chrono::steady_clock::time_point{};
            static bool s_tmWas = false;
            const auto nowTm = std::chrono::steady_clock::now();
            if (nowTm >= s_tmNext) {
                s_tmNext = nowTm + std::chrono::seconds(30);
                const TargetProfile* tp = profiles.Active();
                const bool moon = moonLockMotion && tp &&
                    raduk::core::IMount::RateForTarget(tp->name.c_str()) ==
                        raduk::core::IMount::RATE_LUNAR &&
                    raduk::core::RigConfig::Get().SiteIsSet();
                double raR = 0.0, decR = 0.0;
                const bool on = moon && raduk::sky::MoonTopocentricRates(
                    raduk::sky::PreciseJdNow(), raduk::gui::GoToPanel::SiteObserver(), raR, decR);
                tracker.SetTargetMotion(on, raR, decR);
                tracker.SetLostGraceMs(on ? moonLostGraceMs : 0);
                if (on != s_tmWas) {
                    s_tmWas = on;
                    if (on) {
                        Log("[GUIDE] Moon: the lock's rates include its motion (RA %+.3f Dec %+.3f \"/s, "
                            "topocentric); a loss holds them %d s\n", raR, decR, moonLostGraceMs / 1000);
                        slog.Mount("Moon lock: lunar motion in the rates, loss held %d s", moonLostGraceMs / 1000);
                    } else {
                        Log("[GUIDE] Not the Moon: the lock's rates are for a fixed point of the sky\n");
                    }
                }
            }
            // 2026-12-19, 22:20 to 22:43: five 4K Moon runs with PLANET LOCK
            // never pressed, so nothing drove the mount and the Moon walked
            // across the frame. PLANET LOCK has locked on a frame-filling
            // surface since phase 126; say so when a Moon run starts without it.
            static bool s_recWas = false;
            const bool recNow = capturer.IsRecording();
            if (recNow && !s_recWas &&
                tracker.Stage() == raduk::core::AcquisitionStage::Off) {
                const TargetProfile* tp = profiles.Active();
                if (tp && raduk::core::IMount::RateForTarget(tp->name.c_str()) ==
                              raduk::core::IMount::RATE_LUNAR) {
                    Log("[GUIDE] A Moon recording started with PLANET LOCK off: only the hand control is tracking\n");
                    notifBar.NotifyInfo(L"Moon recording without a lock: press PLANET LOCK to hold the surface");
                }
            }
            s_recWas = recNow;
        }

        // Phase 216: the Moon anchor. Its aim shift walks only while
        // PLANET LOCK holds the surface; a finished match is logged and,
        // when trusted, may move the aim to bring a held place back.
        {
            const double nowS = std::chrono::duration<double>(
                std::chrono::steady_clock::now().time_since_epoch()).count();
            const bool holding = moonAnchorOn &&
                tracker.Stage() == raduk::core::AcquisitionStage::Locked &&
                lastAnalysis.valid && lastAnalysis.surfaceTracked;
            static bool s_holdingWas = false;
            if (holding && !s_holdingWas && !moonAnchor.HasHold())
                moonAnchor.HoldHereNext("where PLANET LOCK locked");
            s_holdingWas = holding;
            moonAnchor.Step(nowS, holding);
            raduk::app::MoonAnchor::Solve sv;
            if (moonAnchor.Poll(sv)) {
                const auto& r = sv.reg;
                if (r.ok)
                    Log("[MOONMAP] frame matched: lat %.2f lon %.2f, camera up at %.1f deg%s, score %.2f, "
                        "margin %.2f, Sun %.1f deg up%s; mount off by %+.0f, %+.0f\" E, N\n",
                        r.latDeg, r.lonDeg, r.angleDeg, r.mirrored ? " (mirrored)" : "", r.score, r.margin,
                        r.sunAltDeg, sv.trusted ? ", trusted" : ", waiting for a second to agree",
                        sv.offEastAs, sv.offNorthAs);
                else
                    Log("[MOONMAP] frame not matched: %s (score %.2f)\n", r.why.c_str(), r.score);
                if (!sv.holdNote.empty()) {
                    Log("[MOONMAP] %s\n", sv.holdNote.c_str());
                    slog.Mount("Moon anchor: %s", sv.holdNote.c_str());
                }
            }
        }

        // Phase 107: following runs on a crop, while LOCKED or, since
        // 2026-12-12, with PLANET LOCK off. Never while PLANET LOCK is
        // searching, calibrating or centring: calibration measures how
        // the image moves, so a moving window would corrupt it, and a
        // full-sensor frame has nowhere to go.
        //
        // With PLANET LOCK off nothing re-centres the mount: the window
        // takes all of the drift, which is what the owner asked for when
        // the mount struggles to hold a target high in the sky ("Instead
        // of centering, we adjust the center"). Only a disc, because a
        // surface patch could be the Moon map's next tile arriving, and
        // not under a routine that moves the mount itself.
        {
            const auto stg = tracker.Stage();
            const bool offStage = stg == raduk::core::AcquisitionStage::Off;
            // HOME's drive holds homeMx across serial reads, so the render
            // loop only tries it, and keeps the last answer when busy.
            static bool s_homeMoving = false;
            if (offStage) {
                std::unique_lock<std::mutex> lk(homeMx, std::try_to_lock);
                if (lk.owns_lock()) s_homeMoving = homeCtl.moving();
            }
            const bool homeMoving = s_homeMoving;
            const bool offOk = offStage && !homeMoving &&
                               !moonMap.runner.Running() &&
                               !raduk::app::SkyRunActive(skyRun.phase()) &&
                               !(roiFollow.Armed() &&
                                 roiFollow.CurrentMode() == raduk::core::RoiFollowLink::Mode::Surface) &&
                               (roiFollow.Armed() ||
                                (lastAnalysis.valid && lastAnalysis.centroidValid &&
                                 !lastAnalysis.surfaceTracked));
            const bool want = raduk::core::RigConfig::Get().roiFollow &&
                              !followGaveUp && cam.IsOpen() &&
                              (stg == raduk::core::AcquisitionStage::Locked || offOk) &&
                              (roiWidth < cam.MaxWidth() || roiHeight < cam.MaxHeight());
            if (roiFollow.Armed()) {
                roiStartX = roiFollow.OriginX();
                roiStartY = roiFollow.OriginY();
            }
            if (want && !roiFollow.Armed()) {
                roiFollow.Arm(roiStartX, roiStartY, roiWidth, roiHeight,
                              cam.MaxWidth(), cam.MaxHeight());
                Log("[FOLLOW] armed at (%d,%d) on %dx%d\n",
                    roiStartX, roiStartY, roiWidth, roiHeight);
            } else if (!want && roiFollow.Armed()) {
                // The window stays where it went and becomes the origin,
                // so the offset PLANET LOCK was given drops to zero: a
                // step in what it sees, which must not read as a runaway.
                const bool hadOffset = roiFollow.OffsetX() != 0 || roiFollow.OffsetY() != 0;
                roiFollow.Disarm();
                if (hadOffset && tracker.IsRunning()) tracker.NotifyFrameChanged();
                const auto s = roiFollow.Snapshot();
                Log("[FOLLOW] stopped: %d moves, %d landed, slowest %d frames\n",
                    s.Moves(), s.Landed(), s.MaxLandingFrames());
                if (followMode == raduk::core::RoiFollowLink::Mode::Surface)
                    Log("[FOLLOW] surface: %d frames lost, %d references retaken\n",
                        roiFollow.SurfaceLostFrames(), roiFollow.SurfaceRefreshes());
            }
            // Phase 109: said once per lock, when the first frame decides.
            const auto mode = roiFollow.CurrentMode();
            if (mode != followMode) {
                followMode = mode;
                if (mode == raduk::core::RoiFollowLink::Mode::Surface) {
                    Log("[FOLLOW] the frame is full, following the surface\n");
                    notifBar.NotifyInfo(L"Following the surface - the target fills the frame");
                } else if (mode == raduk::core::RoiFollowLink::Mode::Disc) {
                    Log("[FOLLOW] following the disc\n");
                }
            }
            // 2026-12-12: the window is running out of sensor. Only the
            // mount can bring the target back from there, so say which
            // edge before the target is lost, once a minute at most.
            {
                const int edge = followEdge.Step(roiFollow.EdgeMask(),
                    std::chrono::duration<double>(
                        std::chrono::steady_clock::now().time_since_epoch()).count());
                // Locked, and not window-only, PLANET LOCK brings it back
                // itself (AUTO hands the centring back to the mount below).
                const bool mountBrings = stg == raduk::core::AcquisitionStage::Locked &&
                    followHandoff.Mode() != raduk::core::FollowHandoffMode::Window;
                if (edge) {
                    const char* where = raduk::core::RoiEdgeWatch::Words(edge);
                    Log("[FOLLOW] near the sensor's %s edge at (%d,%d) - %s\n",
                        where, roiFollow.OriginX(), roiFollow.OriginY(),
                        mountBrings ? "PLANET LOCK centres it" : "nudge the mount");
                    slog.Mount("ROI following: near the sensor's %s edge, %s", where,
                               mountBrings ? "PLANET LOCK centres it" : "nudge the mount");
                    if (mountBrings)
                        notifBar.NotifyInfo(L"The target is near the sensor's " +
                                            raduk::core::ToWide(where) +
                                            L" edge - PLANET LOCK is bringing it back to the middle");
                    else
                        notifBar.NotifyWarn(L"The target is near the sensor's " +
                                            raduk::core::ToWide(where) +
                                            L" edge - nudge the mount to bring it back to the middle");
                }
            }
            // 2026-12-12: the warm handoff. Weight() scales the window's
            // offset in what PLANET LOCK is fed below, and only ramps.
            {
                raduk::core::FollowHandoff::In hin;
                hin.nowSec   = std::chrono::duration<double>(
                    std::chrono::steady_clock::now().time_since_epoch()).count();
                hin.armed    = roiFollow.Armed();
                hin.locked   = stg == raduk::core::AcquisitionStage::Locked;
                hin.edgeMask = roiFollow.EdgeMask();
                hin.offsetPx = (float)std::hypot((double)roiFollow.OffsetX(),
                                                 (double)roiFollow.OffsetY());
                hin.frameW   = roiWidth;
                hin.altDeg   = preview.MountAltitude();
                const int ev = followHandoff.Step(hin);
                if (ev && hin.armed && hin.locked) {
                    const char* why = raduk::core::FollowHandoff::WhyWords(followHandoff.LastWhy());
                    if (ev == raduk::core::FollowHandoff::kToWindow) {
                        Log("[FOLLOW] handing the centring to the window: %s (alt %.1f)\n",
                            why, hin.altDeg);
                        slog.Mount("ROI following: the window takes over the centring, %s", why);
                        notifBar.NotifyInfo(L"The window now holds the planet and the mount "
                                            L"eases off - " + raduk::core::ToWide(why));
                    } else {
                        Log("[FOLLOW] handing the centring back to the mount: %s (alt %.1f)\n",
                            why, hin.altDeg);
                        slog.Mount("ROI following: the mount takes the centring back, %s", why);
                        notifBar.NotifyInfo(L"PLANET LOCK is centring the planet with the mount "
                                            L"again - " + raduk::core::ToWide(why));
                    }
                }
            }
            if (roiFollow.GaveUp() && !followGaveUp) {
                followGaveUp = true;   // want goes false until the button
                const auto s = roiFollow.Snapshot();
                Log("[FOLLOW] gave up: the camera did not apply %d moves in a row\n",
                    s.Moves() - s.Landed());
                notifBar.NotifyWarn(L"ROI following stopped - the camera is not "
                                    L"applying moves during capture");
            }
        }

        // Feed centroid to tracker for all active stages
        // Stage 1 (Searching): SubmitCentroid updates stable counter, no corrections
        // Stage 2 (Centering): updates dwell counter + fires corrections
        // Stage 3 (Locked):    corrections only
        {
            auto stage = tracker.Stage();
            // Submit ONLY on a fresh analyzer result. Re-submitting the stale
            // lastAnalysis every render tick (the previous behavior) refreshed
            // the tracker's centroid-loss timestamp with old data — so if the
            // camera stalled, the 2s loss cutoff never fired and corrections
            // continued against a frozen centroid. It also made the stable/
            // dwell counters count render ticks (~60Hz) instead of analyses.
            // Phase 70: report the stage and what is holding it up, every
            // tick. The state machine used to announce itself only when a
            // button was pressed, so a user watching nothing happen had no
            // way to tell which of five stages they were in or why it was
            // not advancing.
            {
                std::wstring acq;
                switch (stage) {
                case raduk::core::AcquisitionStage::Off:
                    break;                       // nothing to say when idle
                case raduk::core::AcquisitionStage::Searching: {
                    std::string why = tracker.CentroidBlockReason();
                    if (!why.empty())
                        acq = L"SEARCHING - " + std::wstring(why.begin(), why.end());
                    else
                        acq = L"SEARCHING - locking on";
                    break;
                }
                case raduk::core::AcquisitionStage::Calibrating:
                    acq = L"CALIBRATING - measuring pulse response";
                    break;
                case raduk::core::AcquisitionStage::Centering:
                    acq = L"CENTRING - pulling the planet to the middle";
                    break;
                case raduk::core::AcquisitionStage::Locked:
                    acq = L"LOCKED - guiding";
                    break;
                }
                controls.SetAcquisitionStatus(acq);
            }

            // Phase 126: say once when guiding goes over to the surface,
            // because "centre" then means "hold the surface where it was".
            static bool s_surfaceSaid = false;
            if (stage == raduk::core::AcquisitionStage::Off) s_surfaceSaid = false;
            else if (freshAnalysis && lastAnalysis.surfaceTracked && !s_surfaceSaid) {
                s_surfaceSaid = true;
                Log("[ACQ] The target fills the frame: guiding on the surface itself\n");
                slog.Mount("Acquisition: the target fills the frame - guiding on the surface");
            }
            if (stage != raduk::core::AcquisitionStage::Off && freshAnalysis) {
                if (lastAnalysis.valid && lastAnalysis.centroidValid)
                    // Plus the window's offset, so the tracker sees the
                    // true error on the sensor and the mount keeps
                    // walking the window back towards home.
                    // 2026-12-12: times the handoff's weight, 1 unless
                    // AUTO or WIN has eased the mount off.
                    // Phase 216: plus the Moon anchor's aim shift, which is 0
                    // unless a held place on the Moon is off the middle.
                    tracker.SubmitCentroid(lastAnalysis.centroidX + followHandoff.Weight() * roiFollow.OffsetX() +
                                               (float)moonAnchor.ShiftX(),
                                           lastAnalysis.centroidY + followHandoff.Weight() * roiFollow.OffsetY() +
                                               (float)moonAnchor.ShiftY(),
                                           lastAnalysis.width,
                                           lastAnalysis.height);
                else
                    // Pass the reason through: a frame under the centroid
                    // gate is a different problem from an empty one.
                    tracker.SubmitCentroidLost(lastAnalysis.centroidTooFaint,
                                               (int)lastAnalysis.centroidPeak);

                // 2026-11-07: a night of SEARCHING left nothing in the
                // session log to say what the analyzer saw. Every 5 s
                // while searching: where the target is and how clearly,
                // or why there is none.
                static auto s_lastSearchLog = std::chrono::steady_clock::time_point{};
                const auto nowS = std::chrono::steady_clock::now();
                if (stage == raduk::core::AcquisitionStage::Searching &&
                    lastAnalysis.valid && !lastAnalysis.surfaceTracked &&
                    nowS - s_lastSearchLog > std::chrono::seconds(5)) {
                    s_lastSearchLog = nowS;
                    char sb[200];
                    if (lastAnalysis.centroidValid)
                        snprintf(sb, sizeof(sb),
                                 "Search: target at (%.0f, %.0f) of %ux%u, SNR %.0f "
                                 "(sky %.1f DN, noise %.1f DN, peak px %d)",
                                 lastAnalysis.centroidX, lastAnalysis.centroidY,
                                 lastAnalysis.width, lastAnalysis.height,
                                 lastAnalysis.centroidSnr, lastAnalysis.centroidBgDN,
                                 lastAnalysis.centroidNoiseDN, (int)lastAnalysis.centroidPeak);
                    else
                        snprintf(sb, sizeof(sb),
                                 "Search: nothing found, best SNR %.1f of 10 needed "
                                 "(sky %.1f DN, noise %.1f DN, peak px %d)",
                                 lastAnalysis.centroidSnr, lastAnalysis.centroidBgDN,
                                 lastAnalysis.centroidNoiseDN, (int)lastAnalysis.centroidPeak);
                    slog.Mount("%s", sb);
                }

                // Phase 218.0 (core/AltCatchup.h SearchWiden): a search that
                // finds nothing in a frame smaller than the sensor opens the
                // full sensor once; the owner's frame comes back when the lock
                // locks, as after LOCATE.
                {
                    static raduk::core::SearchWiden s_widen;
                    const double tW = std::chrono::duration<double>(nowS.time_since_epoch()).count();
                    const bool smallFrame = cam.IsOpen() && (roiWidth < cam.MaxWidth() || roiHeight < cam.MaxHeight());
                    if (s_widen.Decide(tW, stage == raduk::core::AcquisitionStage::Searching,
                                       lastAnalysis.valid && (lastAnalysis.centroidValid || lastAnalysis.surfaceTracked),
                                       smallFrame, capturer.IsRecording(), locate.Active() || locateFrame.saved,
                                       (long long)roiWidth * 65536 + roiHeight)) {
                        Log("[ACQ] Search: nothing in the %dx%d frame for %.0f s - opening the full sensor (%dx%d); "
                            "your frame comes back when the lock locks\n", roiWidth, roiHeight,
                            s_widen.widenAfterSec, cam.MaxWidth(), cam.MaxHeight());
                        slog.Mount("Search: nothing in the %dx%d frame - full sensor opened", roiWidth, roiHeight);
                        locateFrame.saved = true; locateFrame.restoreOnLock = true;
                        locateFrame.w = roiWidth; locateFrame.h = roiHeight;
                        locateFrame.cx = roiStartX + roiWidth / 2; locateFrame.cy = roiStartY + roiHeight / 2;
                        applyFormat(cam.MaxWidth(), cam.MaxHeight(), roiBits,
                                    cam.MaxWidth() / 2, cam.MaxHeight() / 2, "search widened");
                        notifBar.NotifyInfo(L"Nothing in the small frame: searching the full sensor");
                    }
                }

                // Stages advance only on explicit user button press ([LOCK] and [ROI]).
                // Auto-advance removed — user must confirm each stage transition.
                // toolbar.UpdateStates() below lights up the buttons when ready.
            }

            // Update toolbar button states every frame
            int stageInt = static_cast<int>(stage);
            preview.SetAcquisitionStage(stageInt);
            preview.SetLockReady(tracker.IsStable());
            preview.SetROIReady(tracker.IsDwellMet());
            toolbar.UpdateStates(
                stageInt,
                tracker.IsStable(),
                tracker.IsDwellMet(),
                preview.GetDebayerMode() == raduk::gui::DebayerMode::Color,
                skyMap.IsVisible() || skyMap2.IsVisible(),
                gotoPanel.IsVisible(),
                preview.ReticleVisible(),
                preview.ClipVisible(),
                helpWindow.IsVisible(),
                aiChat.IsVisible(),
                preview.GhostEnabled());
            // Phase 46: and which devices are live. Same reasoning as
            // UpdateFormat below -- it returns immediately unless the
            // state changed, and calling it every tick means a device
            // that drops on its own (a USB unplug, not a button press)
            // still shows up on the button.
            toolbar.UpdateHardware(currentLinks());
            // Cheap: returns immediately unless the format actually
            // changed. Called every tick so a window resize, which
            // rebuilds the buttons with plain labels, gets its active
            // markers back.
            toolbar.UpdateFormat(roiWidth, roiHeight, roiBits);

            // 2026-12-12, the owner: warn when a planet is set to record in
            // 16-bit, once when it starts and at each recording start; the
            // setting is left as it is (BitDepthAdvice.h).
            {
                const TargetProfile* ap16 = profiles.Active();
                const bool warn16 = raduk::core::SixteenBitPlanet(ap16 ? ap16->targetType : std::string(), roiBits);
                toolbar.SetBitsCaution(warn16);
                static raduk::core::SixteenBitWatch s_bits16;
                const auto ev16 = s_bits16.Step(warn16, capturer.IsRecording());
                if (ev16 != raduk::core::SixteenBitWatch::Event::None) {
                    const std::string t16 = raduk::core::SixteenBitPlanetText();
                    const bool atStart = ev16 == raduk::core::SixteenBitWatch::Event::RecordStart;
                    Log("[FORMAT] %s: %s\n", atStart ? "recording started in 16-bit" : "16-bit on a planet", t16.c_str());
                    slog.Capture("%s", atStart ? "Recording a planet in 16-bit" : "Planet set to 16-bit");
                    notifBar.NotifyWarn(raduk::core::ToWide(t16));
                }
            }

            // Phase 50: Update AI session state every frame
            {
                using namespace raduk::core;
                AISessionState aiState;
                // Time
                time_t t = time(nullptr);
                struct tm* loc = localtime(&t);
                char timeBuf[32];
                snprintf(timeBuf, 32, "%04d-%02d-%02d %02d:%02d MST",
                    loc->tm_year+1900, loc->tm_mon+1, loc->tm_mday,
                    loc->tm_hour, loc->tm_min);
                aiState.localTime = timeBuf;
                // LST
                {
                    double lstH = gotoPanel.ApproximateLSTPublic();
                    int lh = (int)lstH % 24;
                    int lm = (int)((lstH - (int)lstH) * 60);
                    char lstBuf[16]; snprintf(lstBuf, 16, "%02dh %02dm", lh, lm);
                    aiState.lstStr = lstBuf;
                }
                // Phase 86: the real target and the real profile. Both of
                // these were the capture file prefix, so an assistant
                // asked what the rig was pointing at answered with a
                // filename -- and after Phase 85 the active profile is
                // authoritative, so there is no reason to guess.
                {
                    const std::string tgt = targetNow();
                    aiState.targetName = tgt.empty() ? controls.GetFilePrefix()
                                                     : tgt;
                    const TargetProfile* ap = profiles.Active();
                    aiState.profileName = ap ? ap->name : std::string("none");
                    if (ap) {
                        aiState.limitType  = ap->limitType;
                        aiState.limitValue = ap->limitValue;
                    }
                }
                // Capture format, so "am I still cropped" is answerable.
                aiState.roiWidth     = roiWidth;
                aiState.roiHeight    = roiHeight;
                aiState.bitDepth     = roiBits;
                aiState.sensorWidth  = cam.MaxWidth();
                aiState.sensorHeight = cam.MaxHeight();
                // Phase 87: display modes. Narrowed to the non-default
                // ones at the far end, so only send what is actually on.
                {
                    using namespace raduk::gui;
                    aiState.debayerRaw =
                        (preview.GetDebayerMode() == DebayerMode::Raw);
                    aiState.nightVision = preview.NightVisionOn();
                    aiState.framingShot = framing.active.load();
                    auto narrow = [](const wchar_t* w) {
                        std::string out;
                        for (; w && *w; ++w) out += (char)*w;  // ASCII labels
                        return out;
                    };
                    if (preview.GetChannelMode() !=
                            PreviewRenderer::ChannelMode::All)
                        aiState.channelMode = narrow(preview.ChannelLabel());
                    if (preview.GetDisplayFX() != DisplayFX::Normal)
                        aiState.displayFX = narrow(preview.DisplayFXLabel());
                    if (preview.ReticleVisible())
                        aiState.reticle = narrow(preview.ReticleLabel());
                }
                // Mount
                if (mount && mount->IsConnected()) {
                    double ra, dec;
                    mount->GetRADec(ra, dec);
                    int rh = (int)ra, rm = (int)((ra - rh) * 60);
                    char raBuf[16], decBuf[16];
                    snprintf(raBuf,  16, "%02dh %02dm", rh, rm);
                    snprintf(decBuf, 16, "%+.1f deg", dec);
                    aiState.mountRA  = raBuf;
                    aiState.mountDec = decBuf;
                    aiState.tracking = (mount->GetTrackingMode() != raduk::core::IMount::OFF) ||
                                       core.tracker.IsAppDriving();   // PLANET LOCK drives
                }
                aiState.mountAlt = 0.0f;  // alt injected via planner context
                aiState.mountAz  = 0.0f;
                // Camera
                if (cam.IsOpen()) {
                    aiState.gain       = (int)cam.GetControlValue(ControlId::Gain);
                    aiState.exposureMs = (float)(cam.GetControlValue(ControlId::ExposureUs) / 1000.0);
                }
                aiState.fps        = (float)stats.fps.load();
                aiState.seeingScore= lastAnalysis.valid ? lastAnalysis.seeingScore : 0.0f;
                // Focuser
                if (focuser.IsOpen()) {
                    aiState.eafPos   = focuser.GetPosition();
                    aiState.eafTempC = focuser.GetTemperature();
                }
                // Weather, measured (phase 165.2: from whichever source
                // WeatherSource picks) -- or nothing, and the context then
                // says it is unknown. No coordinates go in: the
                // site-precision rule covers this line too.
                {
                    const int64_t nowU = (int64_t)std::time(nullptr);
                    aiState.weather = wx::AiWeatherLine(weatherNow(nowU), nowU,
                                                        RigConfig::Get().siteElevationM);
                }
                // Phase 144: Jupiter's next hours, rebuilt once a minute.
                {
                    const double jd = raduk::sky::PreciseJdNow();
                    if (std::fabs(jd - jupiterSnapshotJd) > 60.0 / 86400.0) {
                        jupiterSnapshotJd = jd;
                        jupiterSnapshotText = jupiterSnapshot(jd);
                    }
                    aiState.jupiter = jupiterSnapshotText;
                }
                // Capture + buffer
                aiState.recording      = capturer.IsRecording();
                aiState.framesRecorded = capturer.FramesRecorded();
                aiState.framesDropped  = capturer.FramesDropped();
                aiState.bufferUsed     = (int)capturer.BufferPending();
                aiState.bufferTotal    = 512;
                aiState.outputDir      = controls.GetOutputDir();
                aiChat.SetSessionState(aiState);
                // Inject planner data (uses cached list — no recompute each frame)
                aiChat.UpdatePlanner(gotoPanel.GetPlannerData());

                // Phase 12b: a compact digest, deliberately NOT the full
                // context the chat panel gets -- this runs unattended and
                // repeatedly, and shipping the whole help file every few
                // minutes to say "your target is low" would be absurd.
                //
                // Rounded on purpose. The loop only asks when the digest
                // CHANGES, so raw altitude or FPS would differ on every
                // tick and it would never stop talking. Rounding is what
                // turns "changed" into "changed meaningfully".
                if (advisory.Enabled()) {
                    // The concerns are decided HERE, in code, because they
                    // are deterministic and can be checked. The model is
                    // only asked to phrase one. The first version let it
                    // judge, and a 3B model confidently advised lowering
                    // gain to improve dispersion -- which is nonsense, and
                    // indistinguishable from real advice to the beginner
                    // this is for. With no concern found, it is not asked.
                    std::string concerns;
                    auto add = [&](const std::string& c) {
                        if (!concerns.empty()) concerns += "; ";
                        concerns += c;
                    };
                    char cb[256];
                    if (aiState.mountAlt > 0.5f && aiState.mountAlt < 30.0f) {
                        snprintf(cb, sizeof(cb),
                            "target is %.0f deg above the horizon - atmospheric "
                            "dispersion and poor seeing both worsen fast below 30",
                            aiState.mountAlt);
                        add(cb);
                    }
                    if (aiState.framesDropped > 100) {
                        snprintf(cb, sizeof(cb),
                            "%u frames have been dropped - the USB bandwidth "
                            "slider in the CAMERA section is what to lower",
                            (unsigned)aiState.framesDropped);
                        add(cb);
                    }
                    if (mount && mount->IsConnected() && !aiState.tracking)
                        add("the mount is not tracking - the target will drift "
                            "out of frame");
                    if (aiState.roiWidth > 0 && aiState.sensorWidth > 0 &&
                        aiState.roiWidth < aiState.sensorWidth / 4)
                        add("the sensor is cropped small - press FULL on the top "
                            "bar to get the whole field back");

                    if (!concerns.empty()) {
                        char dg[1024];
                        snprintf(dg, sizeof(dg),
                            "FACTS: target=%s alt=%d gain=%d exp=%.0fms "
                            "seeing=%d/10 format=%dx%d filter=%s\n"
                            "CONCERNS: %s",
                            aiState.targetName.empty() ? "none"
                                                       : aiState.targetName.c_str(),
                            (int)(aiState.mountAlt / 5.0f) * 5,
                            aiState.gain, (double)aiState.exposureMs,
                            (int)aiState.seeingScore,
                            aiState.roiWidth, aiState.roiHeight,
                            raduk::core::RigConfig::Get().filterName.c_str(),
                            concerns.c_str());
                        advisory.Tick(dg, aiState.recording);
                    }
                }
            }

            // Phase 23: update RGB align label with live shift value
            // 2026-11-22: off, the label kept its first "+0 px", which read
            // as a measurement of nothing; it says off now.
            if (preview.RGBAlignEnabled())
                controls.SetRGBAlignLabel(preview.RGBAlignShift());
            else
                controls.SetRGBAlignLabelOff();
        }

        int clientW = window.ClientWidth();
        int clientH = window.ClientHeight();
        int statusH = 0;     // phase 120: the strip is its own window now

        // Preview dimensions come from the preview child window client size.
        // D2D renders into that child — its bounds ARE the preview area.
        float dpiScale  = window.DpiScale();
        RECT  pvRect    = {};
        if (window.PreviewHandle()) GetClientRect(window.PreviewHandle(), &pvRect);
        int   previewW  = (int)(pvRect.right  / dpiScale);
        int   previewH  = (int)(pvRect.bottom / dpiScale);
        // statusBar height in DIPs
        int   stDIPs    = (int)(statusH / dpiScale);
        // Phase 207.0b: lay out in the part of the preview the screen shows.
        // The owner's window reached past the bottom and right of his screen
        // (2026-12-19: FRAMES cut in half, the right-hand labels and the
        // strip's [Venus] cut at the same edge), so the dock and labels went
        // where nobody could see them. Off for a scenario that sizes the
        // window past the screen on purpose (the UI tour).
        int visClipW = 0, visClipH = 0;
        if (window.PreviewHandle() && !raduk::gui::Window::s_allowOversize) {
            RECT sr{};
            GetWindowRect(window.PreviewHandle(), &sr);
            MONITORINFO mi{}; mi.cbSize = sizeof(mi);
            if (GetMonitorInfoW(MonitorFromWindow(window.PreviewHandle(), MONITOR_DEFAULTTONEAREST), &mi)) {
                const LONG visR = (std::min)(sr.right, mi.rcWork.right), visB = (std::min)(sr.bottom, mi.rcWork.bottom);
                if (visR > sr.left + 100 && visR < sr.right) visClipW = (int)((sr.right - visR) / dpiScale);
                if (visB > sr.top + 100 && visB < sr.bottom) visClipH = (int)((sr.bottom - visB) / dpiScale);
            }
        }
        previewW -= visClipW;
        previewH -= visClipH;
        if (previewW < 100) previewW = 100;
        if (previewH < 100) previewH = 100;

        // windowHeight = full child height; statusBarHeight drawn at bottom
        int windowH = previewW > 0 ? (int)(pvRect.bottom / dpiScale) - visClipH : previewH + stDIPs;

        // ── Phase 93: where the render pass actually goes ─────
        //
        // The full sensor previews at under 2 fps against 9.7 at
        // 1920x1080, and four full-frame passes are plausible causes.
        // Guessing between them is what produced the wrong diagnosis
        // for the emulator's frame rate, so this says which it is.
        //
        // Accumulated and logged every 120 passes, which at the rate
        // being investigated is about a minute. steady_clock::now() is
        // tens of nanoseconds; against passes that take hundreds of
        // milliseconds it is not worth gating behind a flag.
        using PClock = std::chrono::steady_clock;
        //
        // Off unless asked for. It settled P4.4 and it is the first
        // thing to reach for when a rate looks wrong, but a line in
        // raduk_log.txt every ten seconds on every night that nobody
        // is diagnosing anything is noise in the file you go to when
        // something HAS gone wrong. RADUK_PERF=1 turns it on.
        static const bool kPerfLog = [] {
            char b[8] = {};
            return GetEnvironmentVariableA("RADUK_PERF", b, 8) > 0
                   && b[0] != '0';
        }();
        static double tRender = 0, tPanels = 0, tEnd = 0, tLoop = 0;
        static int    tPasses = 0;
        static auto   tLast   = PClock::now();
        const auto    tPassStart = PClock::now();
        auto Elapsed = [](PClock::time_point a, PClock::time_point b) {
            return std::chrono::duration<double, std::milli>(b - a).count();
        };

        preview.RenderFrame(
            frame, 0, previewW, windowH, stDIPs,
            stats.fps.load(),
            stats.framesCaptured.load(),
            stats.droppedFrames.load());
        const auto tAfterRender = PClock::now();

        // Unconditional, and told separately whether the analysis is
        // valid: the temperature half needs no frame at all, and the
        // histogram shows its channels greyed rather than disappearing.
        preview.DrawSidePanels(lastAnalysis, lastAnalysis.valid,
                               0, previewW, windowH, stDIPs);
        // Phase 207.0: one home for each reading. The strip leaves out the
        // focuser's position and the temperatures while the panel shows them.
        {
            bool carryFocus = false, carryTemps = false;
            preview.PanelCarries(carryFocus, carryTemps);
            statusBar.SetPanelCarries(carryFocus, carryTemps);
            statusBar.SetDockCarriesFps(preview.DockCarriesFps());   // 207.0b
            // The layout in the log when it changes (and the tour's evidence).
            static std::string lastMode;
            const std::string mode = std::string(preview.LayoutModeName()) + " " +
                                     std::to_string(previewW) + "x" + std::to_string(previewH) +
                                     (preview.LayoutInside() ? " inside" : " clipped") +
                                     (visClipW || visClipH ? " (screen edge " + std::to_string(visClipW) + "x" +
                                                             std::to_string(visClipH) + " off)" : "");
            if (mode != lastMode) {
                lastMode = mode;
                Log("[VIEW] layout %s\n", mode.c_str());
            }
            // 207.0c: whether every view state and measurement found its home
            // ("3 chips, 2 readouts, fits"), when that changes.
            static std::wstring lastReadouts;
            if (preview.ReadoutReport() != lastReadouts) {
                lastReadouts = preview.ReadoutReport();
                Log("[VIEW] readouts %ls\n", lastReadouts.c_str());
            }
        }
        histWindow.Update(lastAnalysis);
        if (lastAnalysis.valid) sharpWindow.Push(lastAnalysis.sharpnessPct);

        // A few times a second: nothing on it changes faster.
        {
            static auto lastStrip = PClock::now();
            if (PClock::now() - lastStrip > std::chrono::milliseconds(200)) {
                lastStrip = PClock::now();
                statusStrip.Render(statusBar);
            }
        }

        const auto tAfterPanels = PClock::now();
        // The busy glow while autofocus runs (core/BusyGlow.h): the
        // render loop also runs between frames, so the breath keeps time.
        {
            static raduk::core::BusyGlow busyGlow;
            const double tGlow = std::chrono::duration<double>(
                PClock::now().time_since_epoch()).count();
            preview.SetBusyGlow((float)busyGlow.Level(core.afCtl.Busy(), tGlow));
        }
        preview.EndFrame();
        const auto tAfterEnd = PClock::now();
        // 2026-12-12: a dragged box applies below, after the frame is
        // back in the ring, so the target inside it is found now, on the
        // frame it was drawn on.
        {
            int bx = 0, by = 0, bw = 0, bh = 0;
            if (frame && frame->data && preview.PendingBox(bx, by, bw, bh) &&
                (int)frame->width == roiWidth && (int)frame->height == roiHeight) {
                float tx = 0.f, ty = 0.f;
                boxCentre.valid = raduk::core::FastCentroidIn(
                    frame->data, (int)frame->width, (int)frame->height,
                    frame->bitDepth, 2, bx, by, bw, bh, tx, ty);
                boxCentre.x = tx; boxCentre.y = ty;
            }
        }
        ring.ReleaseRead(frame);

        if (kPerfLog) {
        tRender += Elapsed(tPassStart,    tAfterRender);
        tPanels += Elapsed(tAfterRender,  tAfterPanels);
        tEnd    += Elapsed(tAfterPanels,  tAfterEnd);
        if (++tPasses >= 600) {
            const double wall = Elapsed(tLast, tAfterEnd);
            tLoop = wall / tPasses;
            Log("[PERF] %dx%d  pass %.1f ms (%.1f/s)  render %.1f  panels %.1f  "
                "present %.1f  other %.1f  | capture %.1f fps  dropped %llu\n",
                roiWidth, roiHeight, tLoop, tLoop > 0 ? 1000.0 / tLoop : 0.0,
                tRender / tPasses, tPanels / tPasses, tEnd / tPasses,
                tLoop - (tRender + tPanels + tEnd) / tPasses,
                stats.fps.load(),
                (unsigned long long)stats.droppedFrames.load());
#ifdef RADUK_EMULATOR
            // What the synthetic camera is really producing, beside the
            // rate we collect at. Without both numbers "the camera is
            // slow" and "we are slow at collecting" look the same.
            Log("[PERF]   emulator generating %.1f fps  (asked %.0f, "
                "exposure floor %.1f ms)\n",
                cam.GeneratedFps(), cam.TargetFps(),
                cam.ExposureMsForPacing());
            Log("[PERF]   emulator render %.1f ms/frame\n", cam.RenderMs());
#endif
            tRender = tPanels = tEnd = 0.0;
            tPasses = 0;
            tLast   = PClock::now();
        }
        }

        // Phase 56 (review G2): rubber-band auto-ROI is applied only here,
        // after the frame is back in the ring — the callback reallocates
        // the ring, which was a use-after-free when fired mid-render.
        preview.FireDeferredROIApply();

        // ── Readouts every 500ms, EAF/Mount gated by USB manager ──
        auto now = std::chrono::steady_clock::now();
        if (std::chrono::duration_cast<std::chrono::milliseconds>(
                now - lastReadout).count() > 500) {

            // Phase 174.4: the area's weather for this loop, read every 30 s
            // (the sources themselves fetch every few minutes). The Focus and
            // temperature window, telemetry and the sweep's conditions all
            // take it from here.
            namespace fe = raduk::core::focusenv;
            static wx::SiteWeather areaWx;
            {
                static int64_t areaWxNext = 0;
                const int64_t nowU = (int64_t)std::time(nullptr);
                if (nowU >= areaWxNext) { areaWx = weatherNow(nowU); areaWxNext = nowU + 30; }
            }
            auto wxVal = [](const wx::Opt& o) { return o ? *o : (double)NAN; };
            const double focCNow = fe::CleanC(focuser.IsOpen() ? (double)focuser.GetTemperature() : NAN, focuser.IsOpen());
            const double camCNow = fe::CleanC(cam.IsOpen() ? (double)cam.GetTemperatureC() : NAN, cam.IsOpen());
            int readoutFocPos = 0;
            bool readoutFocPosOk = false;   // the recovery check's read, below; the panel reuses it

            // Phase 196.1: the focuser's and the camera's temperature once a
            // minute, the curve focus is fitted against (not only the value
            // at each sweep). Nothing when the emulator runs: no sink.
            // Phase 174.4: and the area's air and dew point in the same table
            // (sensor "area_air", "area_dew_point", source = the weather
            // source), so tube-minus-air and the dew margin can be read back
            // over a night; humidity, cloud, wind and the focuser's position
            // go to env_sample. A temperature plugged in later (the dew
            // heater controller) is one more sensor name here.
            {
                static tel::Every tempEvery(60000);
                const long long nowMs = (long long)std::chrono::duration_cast<std::chrono::milliseconds>(
                    now.time_since_epoch()).count();
                if (telemetryStore && tempEvery.Due(nowMs)) {
                    const long long t = tel::UtcMsNow();
                    const long long sid = tel::SessionId();
                    if (std::isfinite(focCNow)) tel::Emit(tel::TemperatureRow("focuser", focCNow, t, sid));
                    if (std::isfinite(camCNow)) tel::Emit(tel::TemperatureRow("camera", camCNow, t, sid));
                    if (areaWx.fresh) {
                        const std::string src = areaWx.source;
                        if (areaWx.tempC)      tel::Emit(tel::TemperatureRow("area_air", *areaWx.tempC, t, sid, src));
                        if (areaWx.dewPointC)  tel::Emit(tel::TemperatureRow("area_dew_point", *areaWx.dewPointC, t, sid, src));
                        if (areaWx.humidityPct) tel::Emit(tel::EnvSampleRow("humidity_pct", *areaWx.humidityPct, "%", t, sid, src));
                        if (areaWx.cloudPct)   tel::Emit(tel::EnvSampleRow("cloud_pct", *areaWx.cloudPct, "%", t, sid, src));
                        if (areaWx.windMs)     tel::Emit(tel::EnvSampleRow("wind_ms", *areaWx.windMs, "m/s", t, sid, src));
                    }
                    int fp = 0;
                    if (focuser.IsOpen() && focuser.TryGetPosition(fp))
                        tel::Emit(tel::EnvSampleRow("focuser_pos", (double)fp, "steps", t, sid, "app"));
                }
            }

            // Phase 197.0: USB telemetry, once a second: the snapshot's
            // changes to the log and telemetry.db, the stand-ins measured,
            // the advice and the device lines to the CAMERA tab.
            {
                static tel::Every usbEvery(1000);
                static usbt::DropBurstCorrelator usbBurst;
                static usbt::ChurnTracker usbChurn;
                static std::vector<usbt::Node> usbPrev;
                static unsigned usbGen = 0;
                static bool usbFirst = true;
                static std::string usbAdvice, usbScanError;
                static long long lastDrops = -1, lastFrames = -1, lastErrs = -1, lastBytes = -1;
                static std::deque<std::array<long long, 3>> usbMinute;   // frames, drops, errors a second
                const long long steadyMs = (long long)std::chrono::duration_cast<std::chrono::milliseconds>(
                    now.time_since_epoch()).count();
                if (usbEvery.Due(steadyMs)) {
                    const bool rec = capturer.IsRecording();
                    usbMonitor.SetQuiet(rec);
                    auto delta = [](long long v, long long& last) {
                        const long long d = (last < 0 || v < last) ? 0 : v - last;   // a reset counts as 0
                        last = v;
                        return d;
                    };
                    const auto& cs = capture.Stats();
                    const long long dDrops  = delta((long long)cs.droppedFrames.load(), lastDrops);
                    const long long dFrames = delta((long long)cs.framesCaptured.load(), lastFrames);
                    const long long dErrs   = delta((long long)(cs.errors.load() + cs.timeouts.load()), lastErrs);
                    const long long dBytes  = delta((long long)capturer.BytesWritten(), lastBytes);
                    if (rec) usbBurst.AddSecond(dDrops, dBytes);
                    else     usbBurst.Reset();
                    // 207.0b: what reached the disk in that second, for the
                    // dock's FRAMES line while recording (-1: not recording).
                    preview.SetWriteRate(rec ? (double)dBytes / 1.0e6 : -1.0);
                    // Phase 212.0: the deck's one-a-second series (histogram,
                    // sharpness, seeing, what reached the disk).
                    deck.PushSecond(lastAnalysis.valid ? &lastAnalysis : nullptr,
                                    seeingNow.ok ? (double)seeingNow.arcsec : NAN,
                                    rec ? (double)dBytes / 1.0e6 : NAN);
                    usbMinute.push_back({ dFrames, dDrops, dErrs });
                    while (usbMinute.size() > 60) usbMinute.pop_front();

                    const std::string mountPort =
                        (!useEmulator && mountProxy.IsConnected()) ? mountProxy.ConnectionId() : std::string();
                    const unsigned gen = usbMonitor.Generation();
                    if (gen != usbGen) {
                        usbGen = gen;
                        usbt::UsbMonitor::Snapshot snap = usbMonitor.Get();
                        for (auto& n : snap.nodes) n.role = usbt::Classify(n, mountPort);
                        const auto ci = usbt::ControllerIndex(snap.nodes);
                        auto ctrlOf = [&](const usbt::Node& n) {
                            auto it = ci.find(n.rootId);
                            return it == ci.end() ? 0 : it->second;
                        };
                        const long long t = tel::UtcMsNow();
                        if (snap.error != usbScanError) {
                            usbScanError = snap.error;
                            if (!snap.error.empty()) {
                                Log("[USB] scan failed: %s\n", snap.error.c_str());
                                if (telemetryStore) tel::Emit(usbt::EventRow("scan_error", nullptr, snap.error, t, tel::SessionId()));
                            }
                        }
                        if (usbFirst) {
                            usbFirst = false;
                            for (const auto& n : snap.nodes) {
                                Log("[USB] %s\n", usbt::LogLine(n, ctrlOf(n)).c_str());
                                if (telemetryStore) tel::Emit(usbt::DeviceRow(n, ctrlOf(n), t, tel::SessionId()));
                            }
                        } else {
                            const usbt::Diff d = usbt::Compare(usbPrev, snap.nodes);
                            for (const auto& n : d.arrived) {
                                Log("[USB] plugged in: %s\n", usbt::LogLine(n, ctrlOf(n)).c_str());
                                if (telemetryStore) {
                                    tel::Emit(usbt::DeviceRow(n, ctrlOf(n), t, tel::SessionId()));
                                    tel::Emit(usbt::EventRow("arrive", &n, usbt::WhereText(n, ctrlOf(n)), t, tel::SessionId()));
                                }
                            }
                            for (const auto& n : d.removed) {
                                usbChurn.Removed(n, steadyMs);
                                Log("[USB] unplugged: %s %s\n", usbt::RoleName(n.role), n.name.c_str());
                                if (telemetryStore) tel::Emit(usbt::EventRow("remove", &n, "", t, tel::SessionId()));
                            }
                            for (const auto& [n, what] : d.changed) {
                                Log("[USB] changed: %s %s: %s\n", usbt::RoleName(n.role), n.name.c_str(), what.c_str());
                                if (telemetryStore) {
                                    tel::Emit(usbt::DeviceRow(n, ctrlOf(n), t, tel::SessionId()));
                                    tel::Emit(usbt::EventRow("change", &n, what, t, tel::SessionId()));
                                }
                            }
                        }
                        usbPrev = std::move(snap.nodes);
                    }

                    usbChurn.Trim(steadyMs);
                    usbt::Inputs in;
                    in.nodes = usbPrev;
                    in.mountPort = mountPort;
                    in.cameraOpen = cam.IsOpen();
                    in.focuserOpen = focuser.IsOpen();
                    in.emulator = useEmulator;
                    in.recording = rec;
                    in.cameraFps = cs.fps.load();
                    in.frameBytes = (double)roiWidth * roiHeight * (roiBits == 16 ? 2.0 : 1.0);
                    in.usbPercent = controls.UsbPercent();
                    for (const auto& m : usbMinute) {
                        in.framesLastMin += m[0];
                        in.dropsLastMin  += m[1];
                        in.errorsLastMin += m[2];
                    }
                    in.burst = usbBurst.Evaluate();
                    in.churn = &usbChurn;
                    in.nowMs = steadyMs;
                    const usbt::Verdict v = usbt::Analyze(in);
                    if (v.advice != usbAdvice) {
                        usbAdvice = v.advice;
                        Log("[USB] advice: %s\n", v.advice.c_str());
                        if (telemetryStore && v.worst >= usbt::Sev::Watch)
                            tel::Emit(usbt::EventRow("advice", nullptr, v.advice, tel::UtcMsNow(), tel::SessionId()));
                    }
                    std::vector<std::pair<std::wstring, int>> lines;
                    for (const auto& l : usbt::PanelLines(in, v, 66, ControlPanel::kUsbLines))
                        lines.push_back({ raduk::core::ToWide(l.text), (int)l.tone });
                    controls.SetUsbLines(lines);
                }
            }

            controls.UpdateReadouts();
            mountCtrl.UpdateReadouts();
            altAzDrain();   // phase 176.2
            // 2026-12-19: the model's state in MOUNT CONTROL, under Drift.
            {
                std::wstring line; bool amber = false;
                if (!altAzModelOn) line = L"Model: off, ALIGN syncs HC";
                else {
                    std::lock_guard<std::mutex> lk(altAzMx);
                    const size_t n = altAzModel.Points().size();
                    wchar_t b[96];
                    if (n == 0) std::swprintf(b, 96, L"Model: no points yet");
                    else if (!altAzModel.Confirmed()) {
                        std::swprintf(b, 96, L"Model: %zu old, unchecked", n);
                        amber = true;
                    } else
                        std::swprintf(b, 96, L"Model: %zu pts, %d terms, %.1f'", n,
                                      altAzModel.TermsUsed(), altAzModel.RmsArcmin());
                    line = b;
                }
                mountCtrl.SetModelLine(line, amber);
            }
            // 2026-12-06: a held, centred lock on a named target is a fresh
            // pointing measurement wherever the target has got to; one
            // every few degrees (core/TrackLearn.h). The stored position
            // decides the spacing; the catalog's current one goes in the
            // point, so a planet's own motion since the GoTo is not counted
            // as pointing error.
            if (altAzModelOn) {
                // Centred: the smoothed guide error under 5" (3 % of the
                // short side of the frame; a point's own error is then
                // far below the model's arcminutes).
                const bool held = lastGoTo.valid && tracker.GuideErrArcsec() < 5.0f &&
                                  tracker.Stage() == raduk::core::AcquisitionStage::Locked;
                double ta = 0, tz = 0;
                if (held) altAzTrueNow(lastGoTo.raH, lastGoTo.decDeg, ta, tz);
                const double nowS = (double)std::time(nullptr);
                if (trackLearn.Due(held, ta, tz, nowS)) {
                    double ra = lastGoTo.raH, dec = lastGoTo.decDeg;
                    gotoPanel.LookupNow(lastGoTo.name, ra, dec);   // keeps the GoTo's if not found
                    if (altAzQueuePoint(ra, dec, "track", lastGoTo.name)) {
                        trackLearn.Took(ta, tz, nowS);
                        Log("[POINT] model: along the lock on %s, a point at alt %.1f az %.1f (%d from locks held tonight)\n",
                            lastGoTo.name.c_str(), ta, tz, trackLearn.Count());
                    }
                }
            }
            // Phase 208.1: the same held, centred lock measures where the hand
            // control says it points against where the target is, every 30 s.
            // The next GoTo (and LOCATE's centre) is aimed by it; a jump past
            // 0.05 deg on the same part of the sky is a slip: ALIGN on a star.
            {
                static double lastOffS = -1e18;
                const bool held = lastGoTo.valid && tracker.GuideErrArcsec() < 5.0f &&
                                  tracker.Stage() == raduk::core::AcquisitionStage::Locked;
                const double nowS = (double)std::time(nullptr);
                if (held && nowS - lastOffS >= 30.0 && mount && mount->IsConnected() &&
                    raduk::core::RigConfig::Get().SiteIsSet()) {
                    lastOffS = nowS;
                    double ra = lastGoTo.raH, dec = lastGoTo.decDeg, ta = 0, tz = 0, ma = 0, mz = 0;
                    gotoPanel.LookupNow(lastGoTo.name, ra, dec);
                    altAzTrueNow(ra, dec, ta, tz);
                    if (ta > 0 && mount->GetAltAz(ma, mz)) {
                        raduk::core::PointingOffsetSample ps;
                        ps.t = nowS; ps.dAltDeg = ma - ta;
                        ps.dAzDeg = raduk::core::PointingOffsetKeeper::Wrap180(mz - tz);
                        ps.altDeg = ta; ps.azDeg = tz; ps.target = lastGoTo.name;
                        double step = 0;
                        raduk::core::PointingOffsetKeeper::Note note;
                        { std::lock_guard<std::mutex> lk(ptOffsetMx); note = ptOffset.Add(ps, &step); }
                        if (note == raduk::core::PointingOffsetKeeper::Note::First)
                            Log("[OFFSET] %s: the hand control says alt %.3f az %.3f, the target is at alt %.3f az %.3f: "
                                "%+.1f' alt, %+.1f' az (%.2f deg on the sky); the next GoTo is aimed by it\n",
                                ps.target.c_str(), ma, mz, ta, tz, ps.dAltDeg * 60.0, ps.dAzDeg * 60.0, ps.OnSkyDeg());
                        else if (note == raduk::core::PointingOffsetKeeper::Note::Stepped) {
                            Log("[OFFSET] %s: the hand control's offset jumped %.2f deg since the last centred lock "
                                "(now %+.1f' alt, %+.1f' az): the drive slipped; ALIGN on a star when you can\n",
                                ps.target.c_str(), step, ps.dAltDeg * 60.0, ps.dAzDeg * 60.0);
                            slog.Mount("Pointing offset jumped %.2f deg: ALIGN on a star", step);
                            wchar_t wb[200];
                            swprintf(wb, 200, L"The mount's pointing jumped %.2f deg since the last lock (the drive slipped). "
                                              L"GoTos are corrected for it; ALIGN on a star when you can.", step);
                            notifBar.NotifyWarn(wb);
                        } else if (note == raduk::core::PointingOffsetKeeper::Note::Refused)
                            Log("[OFFSET] %s: %.1f deg from where the hand control says it points: not the target, not kept\n",
                                ps.target.c_str(), ps.OnSkyDeg());
                    }
                }
            }
            // Phase 201: the same held, centred lock is a sky fix for the
            // drift readout: where the target really is, against where the
            // counts say the scope points. Every two minutes while it holds.
            {
                static double lastSkyFixS = -1e18;
                const bool held = lastGoTo.valid && tracker.GuideErrArcsec() < 5.0f &&
                                  tracker.Stage() == raduk::core::AcquisitionStage::Locked;
                const double nowS = homeSteadyS();
                if (held && nowS - lastSkyFixS >= 120.0) {
                    lastSkyFixS = nowS;
                    double ra = lastGoTo.raH, dec = lastGoTo.decDeg, ta = 0, tz = 0;
                    gotoPanel.LookupNow(lastGoTo.name, ra, dec);   // the target's position now
                    altAzTrueNow(ra, dec, ta, tz);
                    std::unique_lock<std::mutex> lk(homeMx, std::try_to_lock);
                    if (lk.owns_lock()) {
                        const bool edge = pointDrift.AddSkyFix(ta, tz, nowS, lastGoTo.name);
                        if (pointDrift.HasSkyFix())
                            Log("[DRIFT] sky fix on %s at alt %.2f az %.2f: %.2f deg from where the %s it points, "
                                "%.2f deg of change in %.0f min since the first fix after home\n",
                                lastGoTo.name.c_str(), ta, tz, pointDrift.SkyOffsetDeg(),
                                pointDrift.FromCounts() ? "motor counts say" : "hand control says",
                                pointDrift.SkyChangeDeg(), pointDrift.SkyMinutesSpanned());
                        if (edge) {
                            Log("[DRIFT] %s\n", pointDrift.Warning().c_str());
                            slog.Mount("Drift: %s", pointDrift.Warning().c_str());
                            notifBar.NotifyWarn(L"The pointing has drifted on the sky since the first lock after home, "
                                                L"and the mount did not see it move: check the clutches and the tripod.");
                        }
                    }
                }
            }
            if (archiveMover.Running()) {   // phase 183.7
                archiveMover.SetBusy(capturer.IsRecording() || capturer.Flushing() || capturer.BufferPending() > 0);
                archiveMover.SetFastRoot(controls.GetOutputDir());
                std::vector<std::string> notes;
                archiveMover.DrainNotes(notes);
                for (const std::string& n : notes) Log("[ARCHIVE] %s\n", n.c_str());
            }
            if (!altAzAdvice.empty()) {   // phase 176.4
                notifBar.NotifyInfo(raduk::core::ToWide(altAzAdvice));
                altAzAdvice.clear();
            }
            // Phase 176.5: LOCATE's button. Pressable to start only when it
            // could start; pressable to stop while it runs.
            if (locate.Active()) mountCtrl.SetLocateState(true, L"STOP LOC");
            else                 mountCtrl.SetLocateState(locateCanStart(nullptr), L"LOCATE");

            // Phase 184.0: a GoTo the Sun guard refused, from any panel or
            // thread, said once each.
            {
                static unsigned seenRefusals = 0;
                const unsigned n = mountProxy.GoToRefusals();
                if (n != seenRefusals) {
                    seenRefusals = n;
                    const std::string r = mountProxy.LastGoToRefusal();
                    Log("[SUNGUARD] Slew refused: %s\n", r.c_str());
                    slog.Mount("Slew refused by the Sun guard: %s", r.c_str());
                    notifBar.NotifyError(raduk::core::ToWide("Slew refused by the Sun guard: " + r).c_str());
                    std::lock_guard<std::mutex> lk(eventsMutex);
                    pendingEvents.push_back({"Sun guard: GoTo refused - " + r, "err"});   // 184.1: Dash
                }
            }
            // Debt S4: a solar session ends at sunset (or after 12 hours with
            // no site), and the status bar says it is on while it runs.
            {
                static auto lastSolarCheck = std::chrono::steady_clock::time_point{};
                const auto tnow = std::chrono::steady_clock::now();
                if (solarSession.Active() && tnow - lastSolarCheck > std::chrono::seconds(5)) {
                    lastSolarCheck = tnow;
                    const bool site = raduk::core::RigConfig::Get().SiteIsSet();
                    double salt = 0.0;
                    if (site) {
                        double sra = 0.0, sdec = 0.0, saz = 0.0;
                        raduk::sky::SunRADec(raduk::core::CurrentJulianDate(), sra, sdec);
                        raduk::core::RADecToAltAzNow(sra, sdec, salt, saz);
                    }
                    const std::string why = solarSession.Tick(raduk::core::CurrentJulianDate(), site, salt);
                    if (!why.empty()) {
                        Log("[SUNGUARD] Solar session ended: %s\n", why.c_str());
                        slog.Mount("Solar session ended: %s. The Sun guard is back on.", why.c_str());
                        notifBar.NotifyInfo(raduk::core::ToWide("Solar session ended: " + why +
                                                                ". The Sun guard is back on.").c_str());
                        std::lock_guard<std::mutex> lk(eventsMutex);
                        pendingEvents.push_back({"Solar session ended: " + why + ". The Sun guard is back on.", "info"});
                    }
                }
                statusBar.SetSolarSession(solarSession.Active());
            }
            // Debt S5: the mount driver locks moves when its link is lost or
            // its watchdog fires. Said once when it locks and once when it
            // lifts; STOP (Space or Esc) lifts it once the mount answers again.
            {
                static auto lastLockCheck = std::chrono::steady_clock::time_point{};
                static std::string lockShown;
                const auto tnow = std::chrono::steady_clock::now();
                if (tnow - lastLockCheck > std::chrono::milliseconds(500)) {
                    lastLockCheck = tnow;
                    const std::string lockWhy = mount ? mount->MoveLockReason() : std::string();
                    if (lockWhy != lockShown) {
                        if (!lockWhy.empty()) {
                            Log("[SAFETY] Mount moves locked: %s\n", lockWhy.c_str());
                            slog.Safety("Mount moves locked: %s", lockWhy.c_str());
                            notifBar.NotifyError(raduk::core::ToWide("Mount moves locked: " + lockWhy +
                                ". Nothing will GoTo, jog or guide. When the mount answers again, press Space or Esc (STOP) to unlock.").c_str());
                            std::lock_guard<std::mutex> lk(eventsMutex);
                            pendingEvents.push_back({"Mount moves locked: " + lockWhy, "err"});
                        } else {
                            Log("[SAFETY] Mount moves unlocked\n");
                            slog.Safety("Mount moves unlocked");
                            std::lock_guard<std::mutex> lk(eventsMutex);
                            pendingEvents.push_back({"Mount moves unlocked", "info"});
                        }
                        lockShown = lockWhy;
                    }
                }
            }
            // Phase 184.1: manual motion near the Sun -- arrows, gamepad,
            // Mount Control, anything that is not a GoTo -- is warned, four
            // times a second off the mount's cached position.
            {
                static raduk::core::SunProximityWatch sunWatch;
                static auto lastSunCheck = std::chrono::steady_clock::time_point{};
                const auto tnow = std::chrono::steady_clock::now();
                if (mount && mount->IsConnected() && tnow - lastSunCheck > std::chrono::milliseconds(250)) {
                    lastSunCheck = tnow;
                    double ra = 0.0, dec = 0.0;
                    if (mount->GetRADec(ra, dec)) {
                        double sra = 0.0, sdec = 0.0;
                        raduk::sky::SunRADec(raduk::core::CurrentJulianDate(), sra, sdec);
                        bool up = true;   // no site: taken as up, as the guard does
                        if (raduk::core::RigConfig::Get().SiteIsSet()) {
                            double salt = 0.0, saz = 0.0;
                            raduk::core::RADecToAltAzNow(sra, sdec, salt, saz);
                            up = salt > raduk::core::SunGuardConfig{}.sunUpAltDeg;
                        }
                        bool off = solarSession.Active();
#ifdef RADUK_EMULATOR
                        off = off || emuSunGuardOff;
#endif
                        const double sep = raduk::core::sunguard_detail::SepDeg(dec, ra * 15.0, sdec, sra * 15.0);
                        const std::string w = sunWatch.Tick(sep, up, off);
                        if (!w.empty()) {
                            Log("[SUNGUARD] %s\n", w.c_str());
                            slog.Mount("Sun guard warning: %s", w.c_str());
                            notifBar.NotifyError(raduk::core::ToWide("Sun guard: " + w).c_str());
                            std::lock_guard<std::mutex> lk(eventsMutex);
                            pendingEvents.push_back({"Sun guard: " + w, "err"});
                        }
                    }
                }
            }
            // 2026-11-24: a GoTo that "completed" with nothing in the frame.
            {
                std::string miss;
                {
                    std::lock_guard<std::mutex> lk(gotoMissMx);
                    miss = gotoMiss.Tick(gotoMissNow(), lastAnalysis.valid && lastAnalysis.targetFound);
                }
                if (!miss.empty()) {
                    Log("[GOTO] %s\n", miss.c_str());
                    notifBar.NotifyWarn(raduk::core::ToWide(miss).c_str());
                }
            }

            // Screen-burn rotation: put off while a mouse button is held
            // (something is being dragged or resized).
            const bool screensDue = screenRotation.Due(steadySec(),
                                   (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0 || GetCapture() != nullptr);
            if (screensDue)
                rotateScreens();
            // Phase 214.0: the object panel's next fact, with the screen
            // rotation (or on its own timer: FactRotateMinutes, or the
            // rotation off). A string swap and a fade; it never waits on
            // the model, whose next line is asked for on the next readout.
            {
                const bool own = factRotateMin > 0 || !screenRotation.Enabled();
                const bool factDue = own ? factTimer.Due(steadySec(), false) : screensDue;
                if (factDue && objectFacts.Advance())
                    Log("[FACTS] next fact on %s: %s (%zu queued)\n", objectFacts.Target().c_str(),
                        objectFacts.Current().kind == ofx::FactKind::History ? "this telescope's log"
                        : objectFacts.Current().worded ? "the knowledge base, worded by the local AI"
                                                       : "the knowledge base, verbatim",
                        objectFacts.Queued());
            }

            // Phase 140.3: the display stretch from the target, twice a
            // second. Display only: the analyser, histogram and recording
            // keep raw data.
            if (autoStretch && lastAnalysis.valid) {
                const auto sp = raduk::core::AutoStretchFor(lastAnalysis.targetFound,
                    lastAnalysis.targetSkyDN, lastAnalysis.targetHighlightDN);
                if (sp.apply && (sp.black != preview.StretchBlack() ||
                                 sp.white != preview.StretchWhite() || !preview.StretchEnabled())) {
                    preview.SetStretch(sp.black, sp.white);
                    preview.SetStretchEnabled(true);
                    preview.SetStretchAuto(true);
                    controls.SetStretchPoints(preview.StretchBlack(), preview.StretchWhite());
                    stretchStatus();
                }
            }

            // Phase 139.3: can autofocus work on this frame?
            {
                raduk::core::AfReadyIn ri;
                ri.focuserOpen   = focuser.IsOpen();
                // Phase 161.0b: the second leg of a one-sided move is
                // commanded here, every 500 ms, whoever else is asking.
                if (focuser.IsOpen()) focuser.Service();
                // Phase 157.0e: reads failing for 2 s mean the focuser was
                // unplugged; re-open it every 3 s (close, find by serial,
                // open) and judge its number again. No move is ever made.
                {
                    const double nowS = core.Clock().Now();
                    bool tryNow = false;
                    if (focuser.IsOpen()) {
                        int fp = 0;
                        readoutFocPosOk = focuser.TryGetPosition(fp);
                        if (readoutFocPosOk) readoutFocPos = fp;
                        tryNow = focuserRecovery.OnRead(readoutFocPosOk, nowS);
                    } else if (focuserLost) {
                        tryNow = focuserRecovery.OnRead(false, nowS);
                    }
                    if (tryNow && !core.afCtl.Busy()) {
                        if (!focuserLost) {
                            Log("[FOCUS] the focuser stopped answering: re-opening it\n");
                            slog.Focuser("Stopped answering: re-opening");
                            notifBar.NotifyWarn(L"Focuser: not answering, trying to reconnect");
                            window.SetNotifBarHeight(notifBar.Height());
                        }
                        focuserLost = true;
                        if (focuser.Reconnect()) {
                            focuserLost = false;
                            focuserRecovery.Reset();
                            configureFocuser();
                            Log("[FOCUS] reconnected, pos=%d\n", focuser.GetPosition());
                            slog.Focuser("Reconnected at %d", focuser.GetPosition());
                            logIdentity('F', focuser.Identity());
                            if (focuser.PositionTrusted())
                                notifBar.NotifyInfo(L"Focuser reconnected at " + std::to_wstring(focuser.GetPosition()));
                            announceFocuserTrust("after a reconnect");
                            window.SetNotifBarHeight(notifBar.Height());
                        }
                    }
                }
                ri.focuserMoving = focuser.IsOpen() && focuser.IsMoving();
                ri.afRunning     = core.afCtl.Busy();
                ri.recording     = capturer.IsRecording();
                ri.targetFound   = lastAnalysis.valid && lastAnalysis.targetFound;
                ri.focusValid    = lastAnalysis.valid && lastAnalysis.focusValid;
                ri.hfdPx         = lastAnalysis.focusHfdPx;
                ri.framePct      = lastAnalysis.targetFramePct;
                ri.clipPct       = lastAnalysis.targetClipPct;
                ri.peakDN        = (float)lastAnalysis.centroidPeak;
                ri.cx = lastAnalysis.centroidX; ri.cy = lastAnalysis.centroidY;
                ri.fw = (int)lastAnalysis.width; ri.fh = (int)lastAnalysis.height;
                ri.tracking = tracker.IsRunning() ||
                              (mount && mount->IsConnected() && mount->GetTrackingMode() != IMount::OFF);
                ri.fading = std::chrono::steady_clock::now() - lastFadeAt < std::chrono::minutes(2);
                ri.filled = lastAnalysis.valid && lastAnalysis.surfaceTracked;
                ri.edgeOnlyOk = raduk::core::RigConfig::Get().autofocusFineStage;
                {   // 2026-12-19: autofocus sets its own exposure for a target with a standard
                    const auto& rigAf = raduk::core::RigConfig::Get();
                    const TargetProfile* ap = profiles.Active();
                    ri.afSetsExposure = ap && rigAf.autofocusExposure != "auto" &&
                        raduk::profiles::FocusPresetFor(ap->name, ap->targetType, rigAf.focusPresets).known;
                }
                afReady = raduk::core::AutofocusReadiness(ri);
                if (!ri.afRunning)
                    controls.SetAutofocusReady(afReady.ready,
                                               std::wstring(afReady.why.begin(), afReady.why.end()));
            }
            // Phase 12 — Auto-Exposure: feed analysis, tick, apply/display
            if (ae.IsEnabled() && lastAnalysis.valid && cam.IsOpen()) {
                long curGain = cam.GetControlValue(ControlId::Gain);
                long curExpUs = cam.GetControlValue(ControlId::ExposureUs);
                double curExpMs = curExpUs / 1000.0;

                // Phase 112: see AutoExposureAssistant::SetHold.
                // Phase 140.1: it steers by the target's own highlight and
                // clipping. With no target clear of the sky it holds: the
                // whole-frame figure it used to fall back to is the sky's,
                // which is what pushed exposure up on small planets.
                // Phase 161: not held while autofocus has parked at the
                // coarse focus and asked for AE (AutofocusController).
                ae.SetHold(core.afCtl.ExposureHold() ? "autofocus"
                         : capturer.IsRecording() ? "recording"
                         : !lastAnalysis.targetFound ? "no target in the frame" : nullptr);
                ae.Feed(lastAnalysis.targetHighlightDN,
                        lastAnalysis.meanBrightness,
                        lastAnalysis.targetClipPct,
                        curGain, curExpMs);
                auto sug = ae.Tick();

                // Update panel status text
                wchar_t aeBuf[80];
                MultiByteToWideChar(CP_UTF8, 0, sug.text.c_str(), -1, aeBuf, 80);
                controls.SetAEStatus(aeBuf);

                // Apply suggestions if AUTO mode
                if (ae.IsAuto()) {
                    if (sug.gain >= 0 && sug.gain != (int)curGain) {
                        cam.SetGain(sug.gain);
                        controls.UpdateSlider(false, sug.gain);
                    }
                    // Any real change. This was 0.05 ms, a flat figure
                    // that discarded the assistant's own small steps
                    // at the short end.
                    if (sug.exposureMs > 0 &&
                        fabs(sug.exposureMs - curExpMs) >= 0.001) {
                        cam.SetExposure(sug.exposureMs);
                        controls.UpdateSlider(true, (int)(sug.exposureMs * 1000.0));
                    }
                }
            }

            // Phase 112: the sweep starts when AE is done, or when it
            // is plainly not going to be. A rig that cannot reach its
            // target still needs focusing, on the settings it has.
            // Phase 161: AE between autofocus's stages. Outside the AE
            // block above, so a tick where AE could not run still answers.
            core.afCtl.ExposureTicked(capturer.IsRecording());
            if (core.afCtl.WaitingForAE())   // phase 153.1: the controller's
                core.afCtl.Tick(capturer.IsRecording(),
                                lastAnalysis.valid && lastAnalysis.surfaceTracked,
                                raduk::core::RigConfig::Get().autofocusFineStage);

            // Phase 113. After the autofocus wait above, so the sweep it
            // asks for has started by the next time it looks.
            {
                const double nowSec = std::chrono::duration<double>(
                    now.time_since_epoch()).count();
                core.arCtl.Tick(nowSec, capturer.IsRecording(), core.afCtl.Busy(),
                                capturer.FramesRecorded());   // phase 153.3
                // Phase 162: the Moon map's run, on the same tick.
                moonMap.Tick(nowSec, capturer.IsRecording(), core.afCtl.Busy(),
                             capturer.FramesRecorded());
                {   // phase 162e: what the tile maker finished
                    std::vector<std::string> notes;
                    { std::lock_guard<std::mutex> l(moonTileMx); notes.swap(moonTileNotes); }
                    for (const auto& n : notes) Log("%s", n.c_str());
                }
                nightPlan.Tick();   // phase 163
                // Phase 156.2a: the park slew, and a move off the park.
                park.Tick(core.Clock().Now());
                // Phase 156.2b: a sky-run recording ends at its length, normally.
                if (skyRec.active.load() && capturer.IsRecording() && core.Clock().Now() >= skyRec.until)
                    endRecording(true, "sky run: its length");
                {   // phase 200.0: a rig check's recording is ended at its length by the same watch
                    std::lock_guard<std::mutex> lk(rigMx);
                    skyRec.active = skyRun.phase() == raduk::app::SkyRunController::Phase::Running ||
                                    skyRun.phase() == raduk::app::SkyRunController::Phase::Holding ||
                                    rigCheck.phase() == raduk::app::RigCheckController::Phase::Running;
                    rigCheck.Tick(core.Clock().Now());
                }
                skyRun.Tick(core.Clock().Now());
                // Phase 156.2c: the app's own SKY RUN window. Here, not in the
                // telemetry block, which runs only while Dash is connected.
                {   // phase 195.0; 2026-12-06: with what to set up, rig.ini read again once a second while shown
                    static auto lastSkyKeys = std::chrono::steady_clock::time_point{};
                    const auto tk = std::chrono::steady_clock::now();
                    if (skyRunWindow.IsVisible() && tk - lastSkyKeys > std::chrono::seconds(1)) {
                        lastSkyKeys = tk;
                        if (!raduk::app::SkyRunActive(skyRun.phase())) raduk::core::RigConfig::RefreshSkyKeys();
                    }
                    const sr::SetupView setup = selfTestSetup();
                    std::lock_guard<std::mutex> lk(rigMx);   // phase 200.0: RIG CHECK in the same window
                    skyRunWindow.Update(raduk::app::WithRigCheck(raduk::app::SelfTestLines(raduk::app::BuildSelfTestView(
                        skyRun, selfTestSel, &setup, mount && mount->IsConnected())),
                        rigCheck, core.Clock().Now(), raduk::app::SkyRunActive(skyRun.phase())));
                }
                {   // 2026-12-14: the focal length, set once per train (looked at every 2 s)
                    static auto lastFocal = std::chrono::steady_clock::time_point{};
                    const auto nowFocal = std::chrono::steady_clock::now();
                    if (nowFocal - lastFocal > std::chrono::seconds(2)) {
                        lastFocal = nowFocal;
                        applyFocalCalibration();
                        startFocalCalibration();
                    }
                }
                {   // phase 171: how a report's sending went, from its thread
                    std::vector<std::pair<bool, std::wstring>> q;
                    { std::lock_guard<std::mutex> lk(reportNotices.mx); q.swap(reportNotices.q); }
                    for (auto& [warn, t] : q) {
                        Log("[REPORT] %s\n", raduk::core::ToUtf8(t).c_str());
                        if (warn) notifBar.NotifyWarn(t); else notifBar.NotifyInfo(t);
                    }
                }
                // Phase 203.6: the delete screen, while its work runs.
                if (serDeleteWindow.IsVisible()) serDeleteWindow.Update(serDelete.View());
                // Phase 206.0: the databases. A recording starting stops a
                // backup; auto backup (off by default) is decided here. The
                // emulator never backs up: its telemetry is never written.
                if (!useEmulator) dbVault.Tick(capturer.IsRecording());
                for (const auto& n : dbVault.TakeNotices()) {
                    if (n.warn) notifBar.NotifyWarn(raduk::core::ToWide(n.text));
                    else notifBar.NotifyInfo(raduk::core::ToWide(n.text));
                }
                if (dbWindow.IsVisible()) dbWindow.Update(dbVault.View());
                if (collimateWindow.IsVisible()) collimateWindow.Update(raduk::app::BuildCollimationView(collimate));   // phase 187.1
                if (rigModelWindow.IsVisible()) rigModelWindow.Update(rigModel.View(raduk::core::CurrentTempUnit()));   // phase 205.0
                // Phase 166.1: the weather window, from the same reading the
                // Status row and Dash use.
                {
                    const int64_t nowU = (int64_t)std::time(nullptr);
                    weatherWindow.Update(raduk::app::BuildWeatherView(weatherNow(nowU), wxMode,
                                                                      RigConfig::Get().offline != 0, nowU));
                }
                // Phase 166.2: the same state on the mount window's PARK, and
                // a failure said once, with its reason (Dash used to be the
                // only place that showed either).
                {
                    using PS = raduk::app::ParkController::State;
                    static PS lastPark = PS::Idle;
                    const PS ps = park.state();
                    const wchar_t* label = ps == PS::Slewing ? L"PARKING..." : ps == PS::Parked ? L"PARKED"
                                         : ps == PS::Failed ? L"PARK FAILED"
                                         : (!RigConfig::Get().skyParkAltAz.empty() ? L"PARK" : L"PARK (unset)");
                    mountCtrl.SetParkLabel(label);
                    if (ps == PS::Failed && lastPark != PS::Failed)
                        notifBar.NotifyWarn(L"Park failed: " + raduk::core::ToWide(park.reason()));
                    if (ps == PS::Parked && lastPark != PS::Parked)
                        notifBar.NotifyInfo(L"Parked: tracking off");
                    lastPark = ps;
                }
                homeUi();   // phase 199.0: HOME's own button
                if (park.parked() && mount && mount->IsConnected()) {
                    double pAlt = 0, pAz = 0;
                    if (mount->GetAltAz(pAlt, pAz)) park.WatchPosition(pAlt, pAz);
                }
                // A hand recording of a section the map's GOTO went to.
                if (moonRec.donePending) {
                    moonRec.donePending = false;
                    const std::string sec = moonRec.manual;
                    moonRec.manual.clear();
                    if (moonRec.doneNormal && !sec.empty() && capturer.FramesRecorded() > 0 &&
                        !moonMap.runner.Running())
                        moonMap.Mark(sec, moonRec.donePath, capturer.FramesRecorded());
                }
                // Phase 162h: a recording on the Moon, by where it was: the
                // sections it holds go green, its footprint is kept.
                {
                    raduk::sky::LunarFootprint f;
                    std::string path;
                    bool go = false;
                    {
                        std::lock_guard<std::mutex> lk(moonFp.mx);
                        if (moonFp.donePending) {
                            moonFp.donePending = false;
                            go = moonFp.doneNormal;
                            f = moonFp.fp;
                            path = moonFp.donePath;
                        }
                    }
                    if (go && capturer.FramesRecorded() > 0 && moonMap.HasProject())
                        moonMap.NoteRecording(f, path, capturer.FramesRecorded());
                }
                // Phase 162h: the focuser moved, by hand or by autofocus,
                // with the scope on the Moon: that part of the map is
                // focused on, and lights yellow.
                {
                    static int lastFocusPos = INT_MIN;
                    static auto lastFocusNote = std::chrono::steady_clock::time_point{};
                    const int pos = focuser.IsOpen() ? focuser.GetPosition() : INT_MIN;
                    if (pos != INT_MIN && lastFocusPos != INT_MIN && pos != lastFocusPos &&
                        !capturer.IsRecording() && moonMap.HasProject() && moonFootprintNow &&
                        mount && mount->IsConnected() && now - lastFocusNote > std::chrono::seconds(2)) {
                        double ra = 0.0, dec = 0.0;
                        if (mount->GetRADec(ra, dec)) {
                            const raduk::sky::LunarFootprint f = moonFootprintNow(ra, dec, roiWidth, roiHeight, 1);
                            if (f.valid && f.onDisc) {
                                lastFocusNote = now;
                                moonMap.NoteFocus(f);
                            }
                        }
                    }
                    lastFocusPos = pos;
                }
                // The terminator moves half a degree an hour.
                if (now - lastMoonMapSky > std::chrono::seconds(30)) {
                    lastMoonMapSky = now;
                    if (moonMap.HasProject() && !moonMap.runner.Running()) {
                        moonMap.RefreshSky();
                        moonMapWindow.Refresh();
                    }
                }
            }

            // GoTo panel — refresh planet positions and slew status.
            // Slew-completion detection must run even while the panel is
            // hidden: the sky-map-click GoTo flow (panel hidden by default)
            // relies on it to fire GoToComplete and arm auto-acquisition.
            if (gotoPanel.IsVisible())
                gotoPanel.Tick();
            else
                gotoPanel.TickSlewStatus();

            // Phase 121: maps follow the scope while a pass is flown.
            for (auto* m : kMaps) m->SetFollowMount(gotoPanel.Satellites().Tracking());

            // Sky maps — update mount crosshair and redraw
            for (auto* m : kMaps)
                if (m->IsVisible()) m->Tick();

            // Centroid tracker — dispatch callbacks on main thread
            if (tracker.Stage() != raduk::core::AcquisitionStage::Off)
                tracker.Tick();
            // Phase 202.2: after an abandon, lock again by itself.
            {
                raduk::core::RelockInputs ri;
                ri.now = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
                ri.searching  = tracker.Stage() == raduk::core::AcquisitionStage::Searching;
                ri.planetSeen = tracker.LastCentroidValid();
                ri.recording  = capturer.IsRecording();
                ri.slewing    = raduk::core::GoToInFlight(relockGoToStart.load(), relockGoToArrive.load(), ri.now);
                // The planet's altitude rate, read at most every 5 s and only while a relock waits.
                static double relockAltAt = -1e9, relockAltRate = raduk::core::kRelockRateUnknown;
                if (relock.pending && ri.searching && ri.now - relockAltAt >= 5.0) {
                    relockAltAt = ri.now;
                    relockAltRate = raduk::core::kRelockRateUnknown;
                    double ma = 0.0, mz = 0.0, pa = 0.0, pz = 0.0;
                    if (raduk::core::RigConfig::Get().SiteIsSet() && mount && mount->IsConnected() &&
                        mount->GetAltAz(ma, mz) &&
                        raduk::core::AxisRatesAt(ma, mz, raduk::core::RigConfig::Get().siteLatDeg, pa, pz))
                        relockAltRate = std::fabs(pa);
                }
                ri.altRateAs = relockAltRate;
                const raduk::core::RelockStep step = relock.Decide(ri);
                if (step == raduk::core::RelockStep::Go) {
                    std::string why;
                    if (tracker.PromoteToAutoAcquire(why)) {
                        Log("[RELOCK] try %d of %d after the hand-back: calibrating and locking again\n",
                            relock.tries, raduk::core::kRelockMaxTries);
                        slog.Mount("Locking again after the hand-back (try %d of %d)", relock.tries,
                                   raduk::core::kRelockMaxTries);
                        notifBar.NotifyInfo(L"Locking again after the hand-back");
                    } else {
                        Log("[RELOCK] could not lock again: %s\n", why.c_str());
                        slog.Mount("Could not lock again after the hand-back: %s", why.c_str());
                    }
                } else if (step == raduk::core::RelockStep::Resume) {
                    // Phase 218.0: the calibration was kept; nothing moves the
                    // mount to measure, so a recording may go on.
                    std::string why;
                    if (tracker.ResumeKeptLock(why)) {
                        Log("[RELOCK] try %d of %d: the lock resumes on the kept calibration (no calibration moves)\n",
                            relock.tries, raduk::core::kRelockMaxTries);
                        slog.Mount("Lock resumed on the kept calibration (try %d of %d)", relock.tries,
                                   raduk::core::kRelockMaxTries);
                        notifBar.NotifyInfo(L"Lock resumed: the altitude motor fell behind, and the lock took the planet back");
                    } else {
                        Log("[RELOCK] could not resume on the kept calibration: %s - waiting to calibrate instead\n", why.c_str());
                        slog.Mount("Could not resume the lock: %s", why.c_str());
                        relock.OnResumeFailed();
                    }
                } else if (step == raduk::core::RelockStep::SlowAlt) {
                    Log("[RELOCK] waiting: the planet's altitude rate is %.2f \"/s, under %.1f, so a calibration "
                        "would fail in the gears' slack; the hand control tracks meanwhile\n",
                        ri.altRateAs, raduk::core::kRelockMinAltRateAs);
                    slog.Mount("Locking again waits for the altitude axis to speed up (%.2f \"/s now)", ri.altRateAs);
                    notifBar.NotifyInfo(L"Locking again once the planet is past the meridian "
                                        L"(the altitude axis is too slow to calibrate now)");
                } else if (step == raduk::core::RelockStep::GiveUp) {
                    Log("[RELOCK] the lock was lost %d times in %.0f minutes: left to PLANET LOCK\n",
                        raduk::core::kRelockMaxTries + 1, raduk::core::kRelockWindowSec / 60.0);
                    slog.Mount("Lock lost again: not retried, press PLANET LOCK when ready");
                    notifBar.NotifyWarn(L"The lock was lost again soon after - press PLANET LOCK when ready "
                                        L"(the hand control is tracking)");
                }
            }
                stepWide();   // phase 157.0c: back to the profile's frame when it ends
                stepSlewFrame();   // phase 217.0: the profile's frame once the planet is locked

            {   // Phase 204.0: the FLIGHTS indicator
                const auto fi = raduk::net::MakeFlightIndicator(flights.Get(), raduk::net::FlightClient::NowUnix());
                statusBar.SetFlights(fi.text, fi.light == raduk::net::FlightLight::Green ? 1
                                            : fi.light == raduk::net::FlightLight::Red ? 2 : 0);
            }
            // Camera — always update (never blocks)
            statusBar.SetCameraStats(
                stats.fps.load(),
                (int)stats.droppedFrames.load(),
                cam.IsOpen() ? cam.GetTemperatureC() : 0.0f,
                // roiBits, not 8: the bar said RAW8 all night on 2026-11-22
                // while 16-bit files were written (the recording reads roiBits).
                roiWidth, roiHeight, roiBits);

            // Phase 58: surface camera faults (USB drop / wedge) once per
            // transition — CaptureThread keeps retrying recovery itself.
            {
                static bool lastCamFault = false;
                bool camFault = stats.cameraFault.load();
                if (camFault != lastCamFault) {
                    lastCamFault = camFault;
                    if (camFault) {
                        Log("[CAMERA] FAULT — no frames (USB drop?); auto-recovery running\n");
                        slog.Camera("FAULT: frames stopped — auto-recovery running");
                    } else {
                        Log("[CAMERA] Recovered — frames flowing again\n");
                        slog.Camera("Recovered after fault (%u restarts, %u re-opened after unplug)",
                                    stats.restarts.load(), stats.reconnects.load());
                    }
                }
            }

            // EAF — only poll if USB manager allows (never blocks for long)
            if (focuser.IsOpen() && usbMgr.ShouldPollFocuser())
                statusBar.SetFocuserStats(focuser.GetPosition(),
                    focuser.GetTemperature(), focuser.IsMoving());

            // Mount — reads from NexStarMount cache (instant) or ASCOM (fast property)
            if (mount && mount->IsConnected() && usbMgr.ShouldPollMount()) {
                static int mountTick = 0;
                if (++mountTick % 4 == 0) {  // still gate at 2s for ASCOM
                    double ra = 0, dec = 0;
                    if (mount->GetRADec(ra, dec)) {
                        // Phase 175.1: after a hand-back, the mount should hold
                        // its RA/Dec; say so if it does not.
                        {
                            static raduk::core::HandBackWatch hbw;
                            static unsigned seenHandBacks = 0;
                            const double tNowSec = std::chrono::duration<double>(
                                std::chrono::steady_clock::now().time_since_epoch()).count();
                            if (tracker.HandBackCount() != seenHandBacks) {
                                seenHandBacks = tracker.HandBackCount();
                                hbw.Start(ra, dec, tNowSec);
                            }
                            switch (hbw.Tick(ra, dec, tNowSec)) {
                            case raduk::core::HandBackWatch::Result::Moving:
                                Log("[GUIDE] after the hand-back the mount moved %.0f\" in under a minute: "
                                    "it is not tracking as it says\n", hbw.MovedArcsec());
                                slog.Mount("Mount moving after tracking was handed back (%.0f\")", hbw.MovedArcsec());
                                notifBar.NotifyWarn(L"The mount is moving after tracking was handed back: "
                                                    L"press STOP, then turn tracking on at the hand control");
                                break;
                            case raduk::core::HandBackWatch::Result::Held:
                                Log("[GUIDE] after the hand-back the mount held (%.0f\" in a minute)\n",
                                    hbw.MovedArcsec());
                                break;
                            default: break;
                            }
                        }
                        statusBar.SetMountStats(
                            IMount::FormatRA(ra),
                            IMount::FormatDec(dec),
                            // Phase 69: "UNKNOWN" when the mode could not be
                            // read. Showing OFF for an unreadable mount is a
                            // claim about the hardware we cannot support, and
                            // it sent a whole session chasing a tracking bug
                            // that was really a comms failure.
                            // 2026-11-22: and "APP (lock)" while PLANET LOCK
                            // drives the axes with the hand control OFF on
                            // purpose (core/TrackingState.h).
                            tracker.IsAppDriving()
                                ? std::string("APP (lock)")
                                : mount->TrackingModeKnown()
                                ? std::string(IMount::TrackingModeName(mount->GetTrackingMode()))
                                : std::string("UNKNOWN"),
                            true);
                    }
                    // GetAltAz is a serial round-trip — run it on a dedicated thread
                    // so it never stalls the render loop. Cached result read back here.
                    static std::atomic<float> cachedAlt{-1.0f};
                    // Phase 67: azimuth was fetched here and thrown away.
                    // It is what cord wrap is measured from, and without
                    // it the Az readout could never be anything but "--".
                    static std::atomic<float> cachedAz{-1.0f};
                    static std::atomic<bool>  altPending{false};
                    if (!altPending.load()) {
                        altPending.store(true);
                        const bool started = workers.Spawn([&]() {
                            double alt = 0, az = 0;
                            const bool zOk = mount && mount->IsConnected() && mount->GetAltAz(alt, az);
                            if (zOk) {
                                cachedAlt.store((float)alt);
                                cachedAz.store((float)az);
                            }
                            // Phase 199.0: the motor counts HOME keeps, in the same round.
                            double eAz = 0, eAlt = 0;
                            const bool eOk = mount && mount->IsConnected() && mount->GetAxisPositions(eAz, eAlt);
                            {
                                std::lock_guard<std::mutex> lk(homeFeed.mx);
                                homeFeed.seq++;
                                homeFeed.zOk = zOk; homeFeed.zAlt = alt; homeFeed.zAz = az;
                                homeFeed.eOk = eOk; homeFeed.eAz = eAz; homeFeed.eAlt = eAlt;
                            }
                            altPending.store(false);
                        });
                        if (!started) altPending.store(false);
                    }
                    float alt = cachedAlt.load();
                    float az  = cachedAz.load();
                    homePoll();   // phase 199.0: feed the count, watch the alignment
                    // Phase 75: mount source for the motion plot. This is
                    // the 500ms poll (2s while capturing), so it is the
                    // coarse fallback - MotionMonitor ignores it whenever
                    // fresh centroid samples are arriving.
                    if (az >= 0.0f)
                        mountCtrl.FeedMountMotion(
                            alt, az,
                            std::chrono::duration<double>(
                                std::chrono::steady_clock::now()
                                    .time_since_epoch()).count());
                    // Phase 47b: the measured half of the rose. Set
                    // from the guide calibration whenever there is
                    // one, cleared when there is not, so a stale
                    // arrow cannot outlive the measurement it came
                    // from. Four floats, so it is cheaper to resend
                    // than to track whether it changed.
                    if (tracker.HasCalibration()) {
                        const auto cal = tracker.Calibration();
                        preview.SetJogResponse(cal.exPerMs, cal.eyPerMs,
                                               cal.nxPerMs, cal.nyPerMs);
                    } else {
                        preview.ClearJogResponse();
                    }

                    // Phase 47b: how fast this mount is rotating the
                    // field right now, rather than the flat default.
                    //
                    // 15.04 deg/hr * cos(lat) * cos(az) / cos(alt), the
                    // standard alt-az field rotation rate. Both inputs
                    // are already polled for the cord wrap and the
                    // airmass, so this costs nothing extra.
                    //
                    // fabs makes the azimuth convention moot: the rate
                    // peaks near both north and south and the sign only
                    // says which way the field turns, which a staleness
                    // budget does not care about.
                    //
                    // Near the zenith cos(alt) collapses and the rate
                    // runs away, which is physically true -- an alt-az
                    // mount really cannot track through the zenith --
                    // so it is capped rather than allowed to make the
                    // readout expire instantly on a rounding error.
                    if (alt >= 0.0f && az >= 0.0f) {
                        const double D2R = 3.14159265358979 / 180.0;
                        const double lat =
                            raduk::core::RigConfig::Get().siteLatDeg;
                        const double cAlt = std::cos(alt * D2R);
                        double rate = 90.0;
                        if (cAlt > 0.02)
                            rate = std::fabs(15.041 * std::cos(lat * D2R)
                                 * std::cos(az * D2R) / cAlt);
                        if (rate > 90.0) rate = 90.0;
                        preview.SetFieldRotationRate(rate);
                    }

                    if (az >= 0.0f) {
                        cordWrap.Sample(az);
                        controls.SetMountAltAz(alt, az, true,
                                               cordWrap.CumulativeDeg(),
                                               cordWrap.WorthShowing(),
                                               cordWrap.OverLimit());
                        // Warn once per crossing rather than every poll.
                        static bool warned = false;
                        if (cordWrap.OverLimit() && !warned) {
                            warned = true;
                            Log("[CORDWRAP] %+.0f deg of travel since the cables "
                                "were dressed (limit %.0f) - check them before "
                                "slewing further\n",
                                cordWrap.CumulativeDeg(), cordWrap.Limit());
                            slog.Mount("Cord wrap %+.0f deg - check cables",
                                       cordWrap.CumulativeDeg());
                            notifBar.NotifyWarn(L"Cord wrap - check the cables "
                                                L"before slewing further");
                        } else if (!cordWrap.OverLimit()) {
                            warned = false;
                        }
                    }
                    // How much atmosphere the scope is looking through.
                    // Measured from the mount's own reports rather than
                    // ephemeris, so it is right even pointing somewhere
                    // unplanned.
                    //
                    // Fed on ANY valid reading, including a negative
                    // altitude. The ADC readout below is gated on being
                    // above the horizon because dispersion means nothing
                    // underneath it; "you are pointing below the horizon"
                    // is the single most useful thing this row can say,
                    // and gating it the same way would have hidden it.
                    // az < 0 is the sentinel for no reading yet.
                    if (az >= 0.0f) {
                        skyTracker.Push(alt, az,
                            std::chrono::duration<double>(
                                std::chrono::steady_clock::now()
                                    .time_since_epoch()).count());
                    }
                    if (alt >= 0.0f) {
                        preview.SetMountAltitude(alt);
                        g_focusAltDeg.store((float)alt);   // phase 174.0
                        auto adcResult = raduk::core::ADCAssistant::Compute(alt);
                        auto adcText   = raduk::core::ADCAssistant::SuggestionText(adcResult);
                        wchar_t adcBuf[64];
                        MultiByteToWideChar(CP_UTF8, 0, adcText.c_str(), -1, adcBuf, 64);
                        // Only when there is a corrector to act on it.
                        // Without one the figure is still true -- the
                        // atmosphere disperses regardless -- but it
                        // reads as something to go and adjust, and the
                        // owner asked for all of it to stay dark until
                        // an ADC is in the train.
                        controls.SetADCStatus(
                            raduk::core::RigConfig::Get().adcFitted
                                ? adcBuf : L"ADC: not fitted");
                        // Log the band with the figure. The same
                        // number means different things through
                        // different filters, and nothing else on
                        // screen says which one is fitted.
                        Log("[ADC] alt=%.1f  %.2f arcsec  band %.0f-%.0fnm (%s)\n",
                            alt, adcResult.separationArcsec,
                            adcResult.bandLowNm, adcResult.bandHighNm,
                            raduk::core::RigConfig::Get().filterName.c_str());
                    }
                }
            }

            // ── The Focus and temperature window's reading ─────
            // Phase 174.4: a closed device (and the EAF's -273 while its motor
            // is turned by hand) is a gap now; it plotted as 0 C. 174.10: the
            // preview's lower-right panel draws from this same history (the
            // old 120-sample CAM/FOC chart beside it is gone).
            {
                fe::Sample es;
                es.unixMs = (int64_t)std::time(nullptr) * 1000;
                if (focuser.IsOpen() && readoutFocPosOk) es.focPos = readoutFocPos;
                es.sharpPct = lastAnalysis.valid ? (double)lastAnalysis.sharpnessPct : NAN;   // 174.6
                es.focC = focCNow; es.camC = camCNow;
                if (areaWx.fresh) {
                    es.airC = wxVal(areaWx.tempC); es.dewC = wxVal(areaWx.dewPointC);
                    es.humPct = wxVal(areaWx.humidityPct); es.cloudPct = wxVal(areaWx.cloudPct);
                }
                fe::WeatherNote wn;
                if (areaWx.fresh) {
                    wn.source = areaWx.source;
                    wn.ageS = areaWx.fetchedUnix > 0 ? (int64_t)std::time(nullptr) - areaWx.fetchedUnix : -1;
                } else {
                    wn.state = areaWx.configured ? areaWx.state : "weather off";
                }
                tempWindow.PushNow(es, wn, areaWx.dewRisk);
                // Phase 174.7: the window's figures on the main view too.
                auto hud = tempWindow.Hud((int64_t)std::time(nullptr));
                deck.SetPanel(hud.panel);   // phase 212.0: the dock's lanes, in 3D
                // Phase 189.1: thermal readiness in the log when its state
                // changes, and every ten minutes while it has a verdict, for
                // the sky check (the forecast against the Detail meter).
                {
                    namespace thf = raduk::core::thermalfeed;
                    static thf::State lastState = thf::State::NoFocuser;
                    static int64_t lastLogMs = 0;
                    const thf::Now& th = hud.thermal;
                    // At most one a minute, so a state at a threshold does
                    // not fill the log.
                    const int64_t since = es.unixMs - lastLogMs;
                    if ((th.state != lastState && since >= 60000) ||
                        (th.state != thf::State::NoFocuser && since >= 600000)) {
                        Log("[THERMAL] %s\n", thf::LogLine(th).c_str());
                        lastState = th.state;
                        lastLogMs = es.unixMs;
                    }
                }
                preview.SetFocusHud(std::move(hud));
                // The right-hand chart follows the target and filter in use.
                static std::string modelKey = "\x01";
                const std::string tgt = targetNow(), flt = raduk::core::RigConfig::Get().filterName;
                std::string rigNow;   // 174.6: the run view is by rig, set once the loop has run
                { std::lock_guard<std::mutex> lk(focusCtx.mx); rigNow = focusCtx.at.rig; }
                if (tgt + "|" + flt + "|" + rigNow != modelKey) {
                    modelKey = tgt + "|" + flt + "|" + rigNow;
                    refreshFocusModel(tgt, flt);
                }
            }

            // ── FC-style status bars ───────────────────────────
            {
                float fps      = (float)stats.fps.load();
                int   lost     = (int)stats.droppedFrames.load();
                uint64_t bufU  = capturer.BufferPending();
                uint64_t bufT  = capturer.BufferTotal();
                float bufPct   = (bufT > 0) ? (float)bufU / bufT * 100.0f : 0.0f;
                int   bufFr    = (int)bufU;
                int   bufTot   = (int)bufT;
                float diskGB   = capturer.IsRecording()
                                 ? (float)capturer.BytesWritten() / 1e9f : 0.0f;
                // [TO SER]: the batch's progress on the bar, and a
                // recording always wins the disk.
                {
                    static unsigned seen = 0;
                    static bool wasRunning = false;
                    if (fitsBatch.Running() && capturer.IsRecording()) {
                        fitsBatch.Cancel();
                        notifBar.NotifyWarn(L"FITS conversion stopped: a recording needs the disk");
                        Log("[TOSER] Cancelled: recording started\n");
                    }
                    const auto st = fitsBatch.Get();
                    if (st.version != seen) {
                        seen = st.version;
                        if (st.running) {
                            notifBar.UpdateInfo(L"TO SER " + std::to_wstring(st.index) + L" of " +
                                                std::to_wstring(st.total) + L": " +
                                                raduk::core::ToWide(st.file) + L" -- " +
                                                raduk::core::ToWide(st.line));
                        } else if (wasRunning) {
                            Log("[TOSER] Done: %d converted, %d failed\n", st.done, st.failed);
                            const std::wstring msg = L"FITS to SER: " + std::to_wstring(st.done) +
                                L" converted" + (st.failed ? L", " + std::to_wstring(st.failed) +
                                L" failed or stopped" : std::wstring());
                            if (st.failed) notifBar.NotifyWarn(msg);
                            else notifBar.NotifyInfo(msg, raduk::core::ToWide(st.folder));
                        }
                        wasRunning = st.running;
                    }
                }
                // Phase 132.8: the record tones, on the state's edges.
                {
                    static bool wasRecording = false;
                    const bool rec = capturer.IsRecording();
                    if (rec != wasRecording)
                        raduk::gui::audio::Play(rec ? raduk::core::tone::Cue::Start
                                                    : raduk::core::tone::Cue::Stop);
                    wasRecording = rec;
                }
                controls.UpdateStatus(fps, lost, bufPct, bufFr, bufTot, diskGB,
                                      capturer.IsRecording());

                // Let the capture manager size its write buffer against
                // the rate actually being delivered rather than a guess.
                if (fps > 1.0f) capturer.SetObservedFps(fps);

                // Which drive tonight lands on, so the status window can
                // mark that row. Taken from the live capture config
                // rather than rig.ini, because the output directory can
                // be changed from the Capture card mid-session.
                const std::string& outDir = capturer.Config().outputDir;
                char capDrive = 0;
                if (outDir.size() >= 2 && outDir[1] == ':')
                    capDrive = (char)toupper((unsigned char)outDir[0]);

                // The rest of the preview's LIVE line. Not fps or lost
                // again -- the status window already carries those on
                // its REC and BUF rows.
                raduk::gui::StatusWindow::Data sd;
                sd.fps          = fps;
                sd.framesLost   = lost;
                sd.bufferPct    = bufPct;
                sd.bufferFrames = bufFr;
                sd.bufferTotal  = bufTot;
                sd.diskUsedGB   = diskGB;
                sd.recording    = capturer.IsRecording();
                sd.captureDrive = capDrive;
                sd.roiWidth     = roiWidth;
                sd.roiHeight    = roiHeight;
                sd.bitDepth     = roiBits;
                sd.frames       = capturer.FramesRecorded();
                sd.streaming    = cam.IsCapturing();

                // ── Phase 98: the recording clock ──────────────
                //
                // Elapsed is the capturer's own. Remaining is -1 when
                // no limit is set, exact on a time limit, and
                // estimated from the rate ACHIEVED SO FAR on a frame
                // limit -- the nominal frame rate is not what a run
                // with drops is delivering, and a figure derived from
                // it would quietly lie by however many frames were
                // lost. Withheld for the first second, because a
                // prediction off half a second of run is noise with a
                // decimal point.
                {
                    const auto& ccfg = capturer.Config();
                    sd.elapsedSec        = capturer.ElapsedSec();
                    sd.remainingSec      = -1.0;
                    sd.remainingEstimated = false;
                    if (capturer.IsRecording()) {
                        if (ccfg.limitType == LimitType::Time &&
                            ccfg.limitTimeSec > 0.0) {
                            double left = ccfg.limitTimeSec - sd.elapsedSec;
                            sd.remainingSec = (left > 0.0) ? left : 0.0;
                        } else if (ccfg.limitType == LimitType::Frames &&
                                   ccfg.limitFrames > 0 &&
                                   sd.elapsedSec > 1.0 && sd.frames > 0) {
                            const double rate = sd.frames / sd.elapsedSec;
                            const double togo = (ccfg.limitFrames > sd.frames)
                                ? (double)(ccfg.limitFrames - sd.frames) : 0.0;
                            sd.remainingSec = (rate > 0.0) ? togo / rate : 0.0;
                            sd.remainingEstimated = true;
                        }
                    }
                }

                // Phase 98: and the panel's own copy. This call had NO
                // CALLERS AT ALL -- the function that formats the
                // "REC mm:ss" line and the frames-against-limit line
                // was written and never wired, and its first statement
                // bails on a label that was never created. That one
                // dead function is why there was no timer and why the
                // RECORD button stayed depressed after a run stopped
                // on its own limit.
                controls.UpdateCaptureStatus(
                    capturer.IsRecording(), capturer.FramesRecorded(),
                    capturer.FramesDropped(), capturer.ElapsedSec(),
                    capturer.BufferPending(), capturer.BufferTotal(),
                    capturer.Config().limitFrames,
                    capturer.Config().limitTimeSec,
                    capturer.Config().limitType == LimitType::Frames,
                    capturer.Config().outputDir);
                sd.sky          = skyTracker.Evaluate();

                // The weather (phase 165.2: from whichever source
                // WeatherSource picks): into the status window, and -- when
                // fresh with pressure and temperature -- into the ADC model
                // as the real air above the scope, reduced from sea level
                // to station pressure.
                {
                    const int64_t nowU = (int64_t)std::time(nullptr);
                    const wx::SiteWeather cw = weatherNow(nowU);
                    auto& w = sd.wx;
                    w.configured = cw.configured;
                    w.fresh = cw.fresh;
                    const wx::StatusRowText row = wx::StatusRow(cw, nowU);
                    strncpy_s(w.line, row.bar.c_str(), _TRUNCATE);
                    strncpy_s(w.air, row.air.c_str(), _TRUNCATE);
                    strncpy_s(w.dewRisk, cw.dewRisk.c_str(), _TRUNCATE);
                    strncpy_s(w.verdict, cw.verdict.c_str(), _TRUNCATE);
                    w.score  = cw.imagingScore;
                    w.ageMin = cw.fresh ? (int)((nowU - cw.fetchedUnix) / 60) : -1;
                    const auto stHpa = cw.fresh ? cw.StationHpa(RigConfig::Get().siteElevationM)
                                                : std::optional<double>{};
                    if (stHpa) {
                        raduk::core::ADCAssistant::SetLiveAir(*stHpa, *cw.tempC + 273.15,
                                                              cw.fetchedUnix);
                        if (!wxAirLogged) {
                            Log("[WX] ADC now uses live air (%s): %.1f hPa at the site "
                                "(%.1f at sea level), %.1f C\n", cw.source.c_str(),
                                *stHpa, *cw.pressureMslHpa, *cw.tempC);
                            wxAirLogged = true;
                        }
                    } else if (wxAirLogged) {
                        Log("[WX] No fresh air reading - ADC back on the standard atmosphere\n");
                        wxAirLogged = false;
                    }
                    // "both": the parity line every 10 minutes, when both
                    // sources have a fresh reading to compare.
                    if (wxMode == wx::WeatherMode::Both && nowU >= wxCmpNext) {
                        wxCmpNext = nowU + 600;
                        const std::string cmp = wx::WxCompareLine(wxInternal(nowU), wxLeoben(nowU));
                        if (!cmp.empty()) slog.WxCmp("%s", cmp.c_str());
                    }
                }

                // Both places, as asked: the status window for the
                // desk, the mount panel's lamp for the eyepiece.
                mountCtrl.SetSkyQuality(sd.sky);
                lastSkyWindow = sd.sky.valid ? (int)sd.sky.window : -1;   // phase 182.0

                // Into the SER sidecar too, while recording. Altitude
                // is the biggest thing separating two runs of the same
                // target on the same night.
                if (sd.sky.valid) {
                    const auto adc = raduk::core::ADCAssistant::Compute(
                                         sd.sky.altitudeDeg);
                    capturer.NoteSky(sd.sky.altitudeDeg, sd.sky.azimuthDeg,
                                     sd.sky.airmass, sd.sky.seeingFactor,
                                     adc.separationArcsec);
                }
                // Phase 186.1b: how many seconds retro-record holds now.
                {
                    const double ringBytes = (double)g_retro.Capacity() * (double)g_retro.FrameBytes();
                    const raduk::core::RetroStatus rs = raduk::core::RetroStatusFor(
                        RigConfig::Get().retroSeconds,
                        g_retroOn.load() ? g_retro.SpanSeconds() : 0.0,
                        g_retroOn.load() ? g_retroCapSec.load() : 0.0,
                        ringBytes, g_retroSaving.load(), g_retroRamLimited.load());
                    sd.retro.show = rs.show;
                    sd.retro.pct  = rs.pct;
                    sd.retro.warn = rs.warn;
                    strncpy_s(sd.retro.bar, rs.bar.c_str(), _TRUNCATE);
                    strncpy_s(sd.retro.ram, rs.ram.c_str(), _TRUNCATE);
                }
                // Phase 188.1b: seeing in arcseconds, the figure the HUD shows.
                {
                    const raduk::core::SeeingStatus ss = raduk::core::SeeingStatusFor(seeingNow);
                    sd.seeing.show = ss.show;
                    sd.seeing.pct  = ss.pct;
                    sd.seeing.tone = ss.tone;
                    strncpy_s(sd.seeing.bar, ss.bar.c_str(), _TRUNCATE);
                    strncpy_s(sd.seeing.value, ss.right.c_str(), _TRUNCATE);
                }
                statusWindow.Update(sd);
                deck.SetStatus(sd);   // phase 212.0

                // Every tick, not only while a panel is up:
                // CurrentTargetName tells a GoTo from a profile pick by
                // which changed since it last looked, so if it looked
                // only now and then, two changes in between would be
                // taken in the wrong order.
                (void)targetNow();

                // ── Phase 89: the share view's caption ─────────
                // Only when it is up. Everything here is already read
                // on this tick for something else, so the whole cost
                // of the feature on an ordinary night is this branch.
                if (shareView.IsVisible()) {
                    raduk::gui::ShareView::Caption sc;
                    // What it is, not what the files are called. The
                    // capture prefix defaults to "Capture", and a
                    // screen showing a crowd a planet labelled
                    // "Capture" is worse than one labelled nothing.
                    // The active profile IS the target on this rig --
                    // the profiles are per-object -- so it is the right
                    // thing to fall back to.
                    sc.target = targetNow();
                    sc.rig       = raduk::core::RigConfig::Get().Train().RigLine();   // phase 149.0
                    sc.fps       = fps;
                    sc.recording = sd.recording;
                    if (cam.IsOpen()) {
                        sc.gain       = (int)cam.GetControlValue(ControlId::Gain);
                        sc.exposureMs = cam.GetControlValue(ControlId::ExposureUs) / 1000.0;
                    }
                    sc.haveAltitude = sd.sky.valid;
                    sc.altitudeDeg  = sd.sky.altitudeDeg;
                    shareView.SetCaption(sc);
                }

                // ── Phase 92: the object panel's content ───────
                //
                // Same target string the share view's caption uses,
                // resolved against the knowledge base. Only while the
                // panel is up: a Lookup is four small queries and
                // there is no reason to run them for a window nobody
                // is looking at.
                if (objectPanel.IsVisible()) {
                    raduk::gui::ObjectPanel::Content oc;
                    // The GoTo target; else the planet the mount is on;
                    // else, only then, the active profile's name.
                    //
                    // Then the last target of an earlier session: after
                    // a restart on Saturn the panel said Jupiter, the
                    // startup profile, and with the mount's pointing
                    // model ~8 deg off (2026-11-07) PlanetAtMount found
                    // nothing either. Remembered in rig.ini [Session].
                    oc.target = targetNow();

                    // Resolve only when the name has changed. The
                    // record does not change while the telescope is
                    // pointed at the same thing, and the live figures
                    // below are what actually move.
                    static std::string lastResolved;
                    static raduk::core::ObjectKnowledgeDB::ObjectRecord lastRec;
                    if (oc.target != lastResolved) {
                        lastResolved = oc.target;
                        lastRec = aiChat.GetKnowledgeDB().Lookup(oc.target);
                        Log("[OBJECT] %s -> %s\n", oc.target.c_str(),
                            lastRec.found ? lastRec.name.c_str()
                                          : "not in the catalogue");
                    }
                    oc.rec = lastRec;

                    // ── Phase 214.0: the fact up now ──
                    // A new target gets a fresh deck from the knowledge
                    // base, one of its facts up at once verbatim, and its
                    // history asked for off this thread.
                    static std::string factsFor;
                    if (oc.target != factsFor) {
                        factsFor = oc.target;
                        std::string shown = !lastRec.commonName.empty() ? lastRec.commonName
                                          : (!lastRec.name.empty() ? lastRec.name : oc.target);
                        if (const size_t comma = shown.find(','); comma != std::string::npos)
                            shown = shown.substr(0, comma);
                        ofx::KnowledgeText kt;
                        kt.summary   = lastRec.summary;
                        kt.discovery = lastRec.discoveryNotes;
                        kt.mythology = lastRec.mythology;
                        kt.imaging   = lastRec.imagingNotes;
                        auto facts = ofx::KnowledgeFacts(kt);
                        const size_t nk = facts.size();
                        const bool summaryRefused = !lastRec.summary.empty() &&
                                                    !ofx::SummaryUsable(lastRec.summary);
                        const uint64_t gen = objectFacts.SetTarget(shown, std::move(facts),
                                                                   (uint32_t)GetTickCount());
                        factWorker.PostHistory(gen, { oc.target, lastRec.name, shown }, shown);
                        Log("[FACTS] %s: %zu fact(s) from the knowledge base%s\n", shown.c_str(), nk,
                            summaryRefused ? " (its summary is another article's and is not shown)" : "");
                    }
                    // The answers: history joins the deck, a worded line or
                    // its source joins the queue.
                    {
                        ofx::FactWorker::Result fr;
                        while (factWorker.Poll(fr)) {
                            if (fr.history) {
                                const size_t n = fr.facts.size();
                                objectFacts.AddFacts(fr.gen, std::move(fr.facts));
                                if (n && fr.gen == objectFacts.Generation())
                                    Log("[FACTS] %zu fact(s) from this telescope's log\n", n);
                            } else {
                                objectFacts.Worded(fr.gen, fr.factId, fr.line, fr.worded);
                                Log("[FACTS] queued %s%s%s\n", fr.worded ? "a checked wording" : "a fact verbatim",
                                    fr.why.empty() ? "" : ": ", fr.why.c_str());
                            }
                        }
                    }
                    // Never while recording: cancel one in flight, ask for
                    // none. Otherwise keep three ready; a new one is asked
                    // for only after a rotation takes one.
                    if (capturer.IsRecording()) {
                        if (factWorker.WordingBusy()) factWorker.CancelWording();
                    } else if (factWording) {
                        std::vector<ofx::Fact> cands;
                        if (objectFacts.WantWording(cands))
                            factWorker.PostWording(objectFacts.Generation(), objectFacts.Target(),
                                                   std::move(cands), factModel, factThreads);
                    }
                    oc.fact       = objectFacts.Current().text;
                    oc.factKind   = (int)objectFacts.Current().kind;
                    oc.factWorded = objectFacts.Current().worded;

                    oc.haveAltitude = sd.sky.valid;
                    oc.altitudeDeg  = sd.sky.altitudeDeg;
                    oc.airmass      = sd.sky.airmass;
                    oc.plateScaleArcsecPx =
                        raduk::core::RigConfig::Get().plateScaleArcsecPx;
                    oc.roiWidth  = roiWidth;
                    oc.roiHeight = roiHeight;
                    objectPanel.SetContent(oc);
                }
            }

            // ── ADC alignment (Phase 35) ───────────────────────
            //
            // Only while the window is up. It is a full-frame pass over
            // two channels per frame, and there is no reason to spend it
            // on a window nobody is looking at.
            if (adcAlignWindow.IsVisible()) {
                raduk::gui::ADCAlignWindow::Data ad;
                ad.frameAvailable = adcHaveFrame;
                if (ad.frameAvailable) {
                    const float plate =
                        raduk::core::RigConfig::Get().plateScaleArcsecPx;
                    ad.measured = adcAlign.Smoothed(plate);
                    ad.samples  = adcAlign.SampleCount();

                    // What the model says SHOULD be there, so the
                    // measurement can be read as a fraction corrected
                    // rather than as a bare number.
                    const double altDeg = preview.MountAltitude();
                    if (altDeg > 0.0) {
                        auto adc = raduk::core::ADCAssistant::Compute(altDeg);
                        ad.predictedArcsec = adc.separationArcsec;
                        ad.altitudeDeg     = (float)altDeg;
                    }
                }
                adcAlignWindow.Update(ad);
            }

            // 2026-11-24: a stop whose drain is still running finishes here,
            // on this thread, and the panel says FLUSHING until it does.
            {
                const bool wasFlushing = controls.Flushing();
                if (capturer.ServiceStop())
                    Log("[REC] flush finished: the recording is closed\n");
                const bool flushing = capturer.Flushing();
                controls.SetFlushStatus(flushing, flushing
                    ? raduk::core::FlushLine(capturer.FlushPending(), capturer.FlushStartPending(),
                                             capturer.FlushElapsedSec())
                    : std::wstring());
                if (wasFlushing && !flushing) notifBar.NotifyInfo(L"Recording written to disk");
            }
            // 2026-11-24: the owner's own limit back once the recording
            // that ran to the derotation window has ended.
            if (ownLimit.active && !capturer.IsRecording()) {
                ownLimit.active = false;
                controls.SetCaptureLimit(ownLimit.byFrames, ownLimit.frames, ownLimit.sec);
                Log("[DEROT] limit back to %u frames / %.0f s\n", ownLimit.frames, ownLimit.sec);
            }
            // Capture status panel
            bool limitByFrames = (capturer.GetLimitType() == LimitType::Frames);
            controls.UpdateCaptureStatus(
                capturer.IsRecording(),
                capturer.FramesRecorded(),
                capturer.FramesDropped(),
                capturer.ElapsedSec(),
                capturer.BufferPending(),
                capturer.BufferTotal(),
                capturer.LimitFrames(),
                capturer.LimitTimeSec(),
                limitByFrames,
                capturer.Config().outputDir);

            // Profile
            const TargetProfile* active = profiles.Active();
            if (active) statusBar.SetProfile(active->name);

            // Log sharpness score periodically (every ~5s) to session log
            // when not recording — during capture the session log is for events
            static int sharpLogTick = 0;
            if (++sharpLogTick >= 10 && lastAnalysis.valid && !capturer.IsRecording()) {
                sharpLogTick = 0;
                slog.System("Seeing: %.1f/10  Sharpness: %.0f%%",
                    lastAnalysis.seeingScore, lastAnalysis.sharpnessPct);
            }

            // ── Session summary accumulators ───────────────────
            // Detect end of a capture run (was recording, now stopped)
            bool nowRecording = capturer.IsRecording();
            if (summaryWasRecording && !nowRecording) {
                // Run just finished — snapshot totals
                summaryFramesRecorded += capturer.FramesRecorded();
                summaryFramesDropped  += capturer.FramesDropped();
                summaryElapsedSec     += capturer.ElapsedSec();
                summaryBytesWritten   += capturer.BytesWritten();
                ++summaryRunCount;

                // Notification bar — show frame count + file size
                uint64_t bytes = capturer.BytesWritten();
                double   mb    = bytes / (1024.0 * 1024.0);
                wchar_t  nbuf[256];
                if (mb >= 1024.0)
                    swprintf(nbuf, 256, L"\u2714 Capture complete: %u frames  %.2f GB",
                             capturer.FramesRecorded(), mb / 1024.0);
                else
                    swprintf(nbuf, 256, L"\u2714 Capture complete: %u frames  %.0f MB",
                             capturer.FramesRecorded(), mb);
                // Open folder link — use output dir from controls
                std::string outDirA = controls.GetOutputDir();
                std::wstring outDirW(outDirA.begin(), outDirA.end());
                notifBar.NotifyInfo(nbuf, outDirW);

                // Warn if frames were dropped
                if (capturer.FramesDropped() > 0) {
                    wchar_t wbuf[128];
                    swprintf(wbuf, 128, L"\u26A0 %u frames dropped — the disk did not keep up",   // write-buffer overruns (157.0d), not USB
                             capturer.FramesDropped());
                    notifBar.NotifyWarn(wbuf);
                }
            }
            summaryWasRecording = nowRecording;
            // Session average uses sharpnessPct, NOT seeingScore.
            // seeingScore became relative to the best recent frame, so it
            // self-normalises: averaging it yields roughly the same figure
            // every session whatever the conditions, which is worse than
            // useless in a summary someone compares across nights.
            // sharpnessPct is the absolute measure and is what belongs
            // here.
            if (lastAnalysis.valid && lastAnalysis.sharpnessPct > 0.0f) {
                summarySeeingAcc += lastAnalysis.sharpnessPct;
                ++summarySeeingCount;
            }

            // ── APEX WebSocket telemetry broadcast (M12) ───────────
            if (wsServer.IsRunning() && wsServer.ClientCount() > 0) {
                telemetry.rc_running     = true;
                telemetry.fps            = stats.fps.load();
                telemetry.exposure_ms    = cam.IsOpen() ? cam.GetControlValue(ControlId::ExposureUs)/1000.0 : 8.0;
                telemetry.gain           = cam.IsOpen() ? (int)cam.GetControlValue(ControlId::Gain)    : 100;
                telemetry.gamma          = cam.IsOpen() ? (int)cam.GetControlValue(ControlId::Gamma)   : 50;
                telemetry.wb_red         = cam.IsOpen() ? (int)cam.GetControlValue(ControlId::WhiteBalanceRed)    : 52;
                telemetry.wb_blue        = cam.IsOpen() ? (int)cam.GetControlValue(ControlId::WhiteBalanceBlue)    : 47;
                telemetry.usb_bw         = cam.IsOpen() ? (int)cam.GetControlValue(ControlId::UsbBandwidth) : 80;
                telemetry.sensor_temp    = cam.IsOpen() ? cam.GetTemperatureC() : 0.0f;
                telemetry.width          = roiWidth;
                telemetry.height         = roiHeight;
                telemetry.bit_depth      = roiBits;   // what the camera granted (was a fixed 8; Dash shows it)
                telemetry.frames_dropped = (int)stats.droppedFrames.load();

                // Disk free space on capture drive
                {
                    ULARGE_INTEGER freeBytesAvail{};
                    const std::string& outDir = capturer.Config().outputDir;
                    std::wstring wDir(outDir.begin(), outDir.end());
                    if (GetDiskFreeSpaceExW(wDir.c_str(), &freeBytesAvail, nullptr, nullptr))
                        telemetry.disk_free_gb = (double)freeBytesAvail.QuadPart / 1e9;
                }

                // Current capture file name
                if (capturer.IsRecording())
                    telemetry.capture_file = capturer.CurrentFile();

                if (focuser.IsOpen()) {
                    telemetry.eaf_position = focuser.GetPosition();
                    telemetry.eaf_temp     = focuser.GetTemperature();
                    telemetry.eaf_moving   = focuser.IsMoving();
                }
                // Phase 189.1: thermal readiness, for Dash's focuser card.
                {
                    namespace thf = raduk::core::thermalfeed;
                    const auto th = tempWindow.Thermal();
                    const double nan = std::numeric_limits<double>::quiet_NaN();
                    const bool ran = th.state != thf::State::NoFocuser && th.state != thf::State::NoAir;
                    telemetry.thermal_state = thf::StateKey(th.state);
                    telemetry.thermal_tube_air_c = ran ? th.v.tubeDeltaC : nan;
                    telemetry.thermal_mirror_air_c = th.v.fitted ? th.v.mirrorDeltaC : nan;
                    telemetry.thermal_ready_min = th.ReadyInMin();
                    telemetry.thermal_air_rate_cph = th.v.fitted ? th.v.airRateCPerHour : nan;
                    telemetry.thermal_trail_c = th.v.fitted ? th.v.steadyLagC : nan;
                }
                // Phase 157.0e: Dash's focuser-trust card.
                telemetry.eaf_trusted        = !focuser.IsOpen() || focuser.PositionTrusted();
                telemetry.eaf_saved_position = focuser.IsOpen() ? focuser.SavedPosition() : -1;
                telemetry.eaf_trust_problem  = telemetry.eaf_trusted ? std::string() : focuser.TrustProblem();
                // Phase 165.4: the weather the app uses, for Dash to show
                // rather than fetch its own; and the offline switch, so Dash
                // asks the internet nothing when the app does not.
                {
                    const int64_t nowU = (int64_t)std::time(nullptr);
                    const wx::SiteWeather cw = weatherNow(nowU);
                    const double nan = std::numeric_limits<double>::quiet_NaN();
                    auto v = [&](const std::optional<double>& o) { return o ? *o : nan; };
                    telemetry.wx_configured   = cw.configured;
                    telemetry.wx_fresh        = cw.fresh;
                    telemetry.wx_source       = cw.source;
                    telemetry.wx_state        = cw.state;
                    telemetry.wx_age_min      = cw.fresh ? (int)((nowU - cw.fetchedUnix) / 60) : -1;
                    telemetry.wx_fetched_unix = cw.fresh ? cw.fetchedUnix : 0;
                    telemetry.wx_cloud_pct    = v(cw.cloudPct);
                    telemetry.wx_temp_c       = v(cw.tempC);
                    telemetry.wx_humidity_pct = v(cw.humidityPct);
                    telemetry.wx_wind_ms      = v(cw.windMs);
                    telemetry.wx_gust_ms      = v(cw.gustMs);
                    telemetry.wx_dew_c        = v(cw.dewPointC);
                    telemetry.wx_msl_hpa      = v(cw.pressureMslHpa);
                    telemetry.wx_seeing_7timer = v(cw.seeing7Timer);
                    telemetry.wx_dew_risk     = cw.dewRisk;
                    telemetry.wx_verdict      = cw.verdict;
                    telemetry.wx_score        = cw.imagingScore;
                    telemetry.net_offline     = RigConfig::Get().offline != 0;
                }
                // Phase 156.2a: park.
                telemetry.park_state  = raduk::app::ParkController::Name(park.state());
                telemetry.park_reason = park.reason();
                telemetry.park_set    = !RigConfig::Get().skyParkAltAz.empty();
                // Phase 156.2a: the sky run.
                {
                    std::string ref;
                    for (const auto& x : skyRun.Refusals()) ref += (ref.empty() ? "" : "; ") + x;
                    telemetry.skyrun_phase    = raduk::app::SkyRunController::PhaseName(skyRun.phase());
                    telemetry.skyrun_step     = skyRun.StepText();
                    telemetry.skyrun_refusals = ref;
                    telemetry.skyrun_rows     = skyRun.PlanRows();
                    telemetry.skyrun_reason   = skyRun.Supervisor().StopReason();
                }

                if (mount && mount->IsConnected()) {
                    double ra=0, dec=0;
                    mount->GetRADec(ra, dec);
                    telemetry.mount_ra       = IMount::FormatRA(ra);
                    telemetry.mount_dec      = IMount::FormatDec(dec);
                    // Dash shows the same as the app's status bar (166's rule).
                    telemetry.mount_tracking = tracker.IsAppDriving()
                        ? "APP_LOCK"
                        : IMount::TrackingModeName(mount->GetTrackingMode());
                }

                telemetry.recording        = capturer.IsRecording();
                telemetry.frames_recorded  = capturer.FramesRecorded();
                telemetry.elapsed_sec      = capturer.ElapsedSec();
                telemetry.ram_used_slots   = (int)capturer.BufferPending();
                telemetry.ram_total_slots  = (int)capturer.BufferTotal();

                const CaptureConfig& cfg = capturer.Config();
                telemetry.output_dir   = cfg.outputDir;
                telemetry.file_prefix  = cfg.filePrefix;
                telemetry.limit_frames = cfg.limitFrames;

                // Phase 163: the night plan, for Dash. Rows are
                // "slew|runs|target|why|state|visit", one a visit or a target
                // not planned, joined by ';'.
                {
                    auto join = [](const std::vector<std::string>& v) {
                        std::string out;
                        for (const auto& x : v) { if (!out.empty()) out += '|'; out += x; }
                        return out;
                    };
                    telemetry.nightplan_running    = nightPlan.runner.Running();
                    telemetry.nightplan_state      = nightPlan.StateLine();
                    telemetry.nightplan_target     = nightPlan.CurrentTarget();
                    telemetry.nightplan_ticked     = join(gotoPanel.NightTicked());
                    telemetry.nightplan_candidates = join(gotoPanel.NightCandidates());
                    telemetry.nightplan_paused     = nightPlan.Paused();   // 163b
                    std::string rows;
                    // ';' and '|' are the separators: none may be inside a field.
                    auto field = [](std::string t) {
                        for (auto& ch : t) if (ch == ';' || ch == '|') ch = ',';
                        return t;
                    };
                    for (const auto& r : nightPlan.Rows()) {
                        if (!rows.empty()) rows += ';';
                        rows += field(r.slew) + "|" + field(r.runs) + "|" + field(r.name) + "|" +
                                field(r.why) + "|" + field(r.state) + "|" +
                                (r.visit >= 0 ? std::to_string(r.visit + 1) : std::string());   // 182.2
                    }
                    telemetry.nightplan_rows = rows;
                    telemetry.nightplan_visit_min = raduk::core::RigConfig::Get().nightPlanVisitMin;   // 182.2
                }

                // Phase 162: the Moon map, for Dash.
                telemetry.moonmap_name.clear();
                telemetry.moonmap_cells.clear();
                telemetry.moonmap_side = telemetry.moonmap_captured = 0;
                telemetry.moonmap_total = telemetry.moonmap_lit = 0;
                telemetry.moonmap_ready = false;
                telemetry.moonmap_running = moonMap.runner.Running();
                telemetry.moonmap_section = moonMap.CurrentSection();
                telemetry.moonmap_phase =
                    raduk::core::MoonMapRunner::PhaseName(moonMap.runner.State());
                telemetry.moonmap_selected = moonMap.Selected();
                if (moonMap.HasProject()) {
                    const auto& mp = moonMap.Active();
                    telemetry.moonmap_name     = mp.Name();
                    telemetry.moonmap_side     = mp.PerSide();
                    telemetry.moonmap_captured = mp.Captured();
                    telemetry.moonmap_total    = mp.Total();
                    telemetry.moonmap_lit      = moonMap.CapturableNow();
                    telemetry.moonmap_ready    = mp.Complete();
                    const bool sky = moonMap.HaveSky();
                    for (size_t i = 0; i < mp.Sections().size(); ++i) {
                        char ch = 'D';
                        if (mp.IsCaptured(mp.Sections()[i].id)) ch = 'C';
                        else if (sky && moonMap.Sky((int)i).Capturable()) ch = 'L';
                        else if (sky && moonMap.Sky((int)i).visible &&
                                 moonMap.Sky((int)i).litFraction > 0.0) ch = 'T';
                        telemetry.moonmap_cells += ch;
                    }
                }

                if (lastAnalysis.valid) {
                    telemetry.seeing_score = lastAnalysis.seeingScore;
                    telemetry.seeing_rms   = lastAnalysis.sharpnessPct;
                    telemetry.histogram    = lastAnalysis.histogram;
                }
                // Phase 188.1b: seeing in arcseconds, for Dash (the app's own
                // status window and HUD show it first).
                telemetry.seeing_arcsec   = seeingNow.ok ? seeingNow.arcsec : std::numeric_limits<double>::quiet_NaN();
                telemetry.seeing_mode     = raduk::core::SeeingModeName(seeingNow.mode);
                telemetry.seeing_rough    = seeingNow.ok && seeingNow.rough;
                telemetry.seeing_shake_hz = seeingNow.ok ? seeingNow.shakeHz : 0.0;
                telemetry.seeing_text     = seeingNow.text;

                // Planet lock / centroid tracking state
                {
                    auto stage = tracker.Stage();
                    telemetry.night_vision = raduk::gui::Theme::NightVisionOn();   // 132.10d
                    telemetry.planet_lock  = (stage == raduk::core::AcquisitionStage::Centering ||
                                              stage == raduk::core::AcquisitionStage::Locked);
                    telemetry.drift_ra_as  = tracker.DriftRA();
                    telemetry.roi_w        = roiWidth;          // 157.0c
                    telemetry.roi_h        = roiHeight;
                    telemetry.acquire_wide = wideAcq.Wide();
                    telemetry.drift_dec_as = tracker.DriftDec();
                }

                // Flush pending session events
                {
                    std::lock_guard<std::mutex> lk(eventsMutex);
                    telemetry.session_events = pendingEvents;
                    pendingEvents.clear();
                }

                wsServer.Broadcast(telemetry.ToJSON());
                telemetry.session_events.clear();
            }

            // Phase 75: log the motion plot only while something is
            // actually moving. Logging every 500ms regardless would
            // bury the rest of the session log, and a line here is only
            // interesting as after-the-fact evidence that a command did
            // something - which is the whole question this answers.
            // Review pass 2: this used to print a fourth figure,
            // net = raw - noise, which Sharpness.h documents at length as
            // meaningless here and deliberately never subtracts: the crop
            // is filled by the planet, so the "noise floor" is the
            // darkest decile of the DISC and net comes out negative. It
            // was printed beside the real numbers as though it were the
            // answer, which is an invitation to try subtracting it a
            // fourth time. The diagnostic itself stays, renamed to what
            // it actually measures.
            // The sharpness ceiling checks itself. SHARP_CEIL scales
            // every reading, the seeing score, the capture gate and the
            // autofocus curve, and it has been wrong twice -- once
            // calibrated on a noiseless emulator frame, which cost 500
            // steps of focus error the moment real noise appeared. The
            // clear-night checklist asks the user to watch this log for
            // pinning or crowding; this watches instead, over a long
            // enough run that a focus sweep cannot trigger it, and says
            // so once.
            if (lastAnalysis.valid) {
                static int  sharpHigh = 0, sharpLow = 0, sharpSeen = 0;
                static bool sharpSaid = false;
                const float spct = lastAnalysis.sharpnessPct;
                sharpSeen++;
                if (spct >= 95.0f) sharpHigh++;
                if (spct <= 10.0f) sharpLow++;
                if (!sharpSaid && sharpSeen >= 400) {
                    if (sharpHigh * 2 > sharpSeen) {
                        Log("[SHARP] CEILING TOO LOW: %d of %d readings at "
                            "or above 95%%. The curve is clipped and "
                            "autofocus cannot find a peak - raise "
                            "SHARP_CEIL in core/Sharpness.h\n",
                            sharpHigh, sharpSeen);
                        sharpSaid = true;
                    } else if (sharpLow * 10 > sharpSeen * 9) {
                        Log("[SHARP] CEILING TOO HIGH: %d of %d readings "
                            "at or below 10%%. Almost all resolution is "
                            "being thrown away - lower SHARP_CEIL in "
                            "core/Sharpness.h\n", sharpLow, sharpSeen);
                        sharpSaid = true;
                    }
                }
            }
            if (lastAnalysis.valid)
                Log("[SHARP] pct=%.2f  seeing=%.1f/10  raw=%.1f  "
                    "darkest-decile-gradient=%.1f (diagnostic, not subtracted)\n",
                    lastAnalysis.sharpnessPct, lastAnalysis.seeingScore,
                    lastAnalysis.sharpRaw, lastAnalysis.sharpNoise);

            if (mountCtrl.MotionSpeed() > 0.5f)
                Log("[MOTION] src=%s  %.2f arcsec/s  samples=%d\n",
                    mountCtrl.MotionSourceName(), mountCtrl.MotionSpeed(),
                    mountCtrl.MotionSamples());

            // Phase 74: quick-look stacker. Both numbers come from the same
            // metric over the same window, so STACK above LIVE means the
            // alignment and the quality gate are genuinely buying detail.
            // Before this, the stack was an unaligned mean of every frame
            // and read BELOW the live frame — it was smearing, not stacking.
            // Phase 185.1: the Detail meter on the quick-look stack. The
            // optics are re-sent each tick, so a plate-scale solve or a
            // rig.ini change is picked up without a restart.
            // Phase 185.1b: while a run records, the meter's own stack reads
            // it every 2 s whether or not a STACK mode is on; each reading
            // goes to the capture, which writes the run's best into the
            // observation record and the FITS header at the stop.
            {
                const auto& rc = raduk::core::RigConfig::Get();
                preview.SetDetailOptics(rc.plateScaleArcsecPx, rc.apertureMm);
                const bool rec = capturer.IsRecording();
                preview.SetRunDetailWanted(rec);
                static bool wasRec = false;
                static int  runReadings = 0;
                if (rec && !wasRec) runReadings = 0;   // a new run: a fresh stack
                const auto& dr = preview.QuickLookDetail();
                if (preview.QuickLookActive() && dr.valid && dr.finestPeriodArcsec > 0.0)
                    Log("[DETAIL] finest %.2f\" (%.1f px, window %d)  limit %.2f\"  %.0f%%\n",
                        dr.finestPeriodArcsec, dr.finestPeriodPx, dr.windowPx,
                        dr.opticalLimitArcsec, 100.0 * dr.fractionOfLimit);
                if (rec && preview.RunDetailReadings() != runReadings) {
                    runReadings = preview.RunDetailReadings();
                    const auto& rr = preview.RunDetail();
                    if (rr.valid && rr.finestPeriodArcsec > 0.0) {
                        capturer.NoteDetail(rr);
                        Log("[DETAIL] run %.2f\" (%.1f superpixels)  limit %.2f\"  %.0f%%\n",
                            rr.finestPeriodArcsec, rr.finestPeriodPx, rr.opticalLimitArcsec,
                            100.0 * rr.fractionOfLimit);
                    } else {
                        Log("[DETAIL] run: no reading (%s)\n",
                            rr.valid ? "no plate scale in rig.ini" : rr.why);
                    }
                }
                if (wasRec && !rec) {
                    const auto best = capturer.RunDetail();
                    if (best.Has())
                        Log("[DETAIL] run best %.2f\" (%.0f%% of %.2f\"), %d readings, on record\n",
                            best.finestArcsec, 100.0 * best.fraction, best.limitArcsec, best.measured);
                    else
                        Log("[DETAIL] run: not measured (too short, no target found, no plate scale, "
                            "or no detail above the noise)\n");
                }
                wasRec = rec;
            }
            if (preview.QuickLookActive()) {
                if (preview.QuickLookLearning())
                    Log("[QL] live=%.3f  learning (%d admitted)\n",
                        preview.QuickLookLive(), preview.QuickLookAdmitted());
                else
                    Log("[QL] live=%.3f  stack=%.3f  depth=%d  admitted=%d%s%s\n",
                        preview.QuickLookLive(), preview.QuickLookStack(),
                        preview.QuickLookDepth(), preview.QuickLookAdmitted(),
                        preview.QuickLookReason()[0] ? "  skip: " : "",
                        preview.QuickLookReason());
            }

            darkRun.Tick(darkNow());   // phase 173
            solveShot.Tick(darkNow()); // phase 209.1
            tputTest.Tick(darkNow());  // phase 146.4
            // Phase 174.0: the conditions a sweep starts from (held while one
            // runs), and the owner's hand moves after one.
            {
                namespace fh = raduk::core::focushist;
                const bool afBusy = core.afCtl.Busy();
                fh::Followup fu;
                bool done = false;
                fh::Followup open;      // phase 198.6
                bool openNew = false;
                {
                    std::lock_guard<std::mutex> lk(focusCtx.mx);
                    if (!afBusy) {
                        auto& c = focusCtx.at;
                        c.target = targetNow();
                        c.filter = raduk::core::RigConfig::Get().filterName;
                        const auto* ap = profiles.Active();
                        c.profile = ap ? ap->name : "";
                        c.train = FocusTrainNow();   // phase 174.6
                        c.exposureMs = cam.IsOpen() ? cam.GetControlValue(ControlId::ExposureUs) / 1000.0 : NAN;
                        c.gain = cam.IsOpen() ? (double)cam.GetControlValue(ControlId::Gain) : NAN;
                        c.width = roiWidth; c.height = roiHeight; c.bitDepth = roiBits;
                        c.focuserTempC = focCNow;   // phase 174.4: no reading is NaN, never -273
                        c.sensorTempC = camCNow;
                        c.altDeg = (double)g_focusAltDeg.load();
                        c.seeing = lastAnalysis.valid ? (double)lastAnalysis.seeingScore : NAN;
                        c.sharpnessPct = lastAnalysis.valid ? (double)lastAnalysis.sharpnessPct : NAN;
                        // Phase 174.4: the air around the scope, paired with
                        // the sweep, and how settled the tube was.
                        c.areaAirC = areaWx.fresh ? wxVal(areaWx.tempC) : NAN;
                        c.areaDewPointC = areaWx.fresh ? wxVal(areaWx.dewPointC) : NAN;
                        c.areaHumidityPct = areaWx.fresh ? wxVal(areaWx.humidityPct) : NAN;
                        c.areaCloudPct = areaWx.fresh ? wxVal(areaWx.cloudPct) : NAN;
                        c.weatherSource = areaWx.fresh ? areaWx.source : "";
                        c.weatherAgeS = (areaWx.fresh && areaWx.fetchedUnix > 0)
                                            ? (double)((int64_t)std::time(nullptr) - areaWx.fetchedUnix) : NAN;
                        c.tubeMinusAirC = c.focuserTempC - c.areaAirC;
                        c.focuserRateCPerH = tempWindow.FocuserRateCPerHour();
#ifdef RADUK_EMULATOR
                        c.rig = "emulator";   // same focus_history.jsonl: the model leaves these out
#else
                        c.rig = "hardware";
#endif
                    }
                    done = focusFollow.Tick((int64_t)std::time(nullptr), afBusy,
                                            focuser.IsOpen() ? focuser.GetPosition() : 0,
                                            lastAnalysis.valid ? (double)lastAnalysis.sharpnessPct : NAN, fu);
                    // Phase 198.6: a hand rest after an autofocus is written at
                    // once, as it stands, so the database and the next REFINE
                    // see the correction within seconds, not after the window.
                    openNew = !done && focusFollow.TakeNewRest() && focusFollow.Peek(open) && !open.rests.empty();
                }
                if (openNew) {
                    tel::Emit(tel::FocusFollowupRow(open, fh::FollowupJson(open)));
                    Log("[FOCUSHIST] hand correction after %s %s (%s): rested at %d, %+d steps from its result (a %s)\n",
                        open.runKind.empty() ? "sweep" : open.runKind.c_str(), open.sweepId.c_str(),
                        open.runDecision.empty() ? "?" : open.runDecision.c_str(), open.rests.back().pos,
                        open.rests.back().pos - open.sweepResult, fh::CorrectionKind(open));
                }
                if (done) {
                    appendFocusLine(fh::FollowupJson(fu));
                    tel::Emit(tel::FocusFollowupRow(fu, fh::FollowupJson(fu)));   // phase 196.1
                    Log("[FOCUSHIST] after sweep %s: %zu hand rest(s), settled at %d\n", fu.sweepId.c_str(),
                        fu.rests.size(), fu.rests.empty() ? fu.sweepResult : fu.rests.back().pos);
                }
            }
            lastReadout = now;
        }
    });

    // Phase 174.0: a followup still open is written as it stands.
    {
        raduk::core::focushist::Followup fu;
        bool done;
        { std::lock_guard<std::mutex> lk(focusCtx.mx); done = focusFollow.Close("app closing", fu); }
        if (done) {
            appendFocusLine(raduk::core::focushist::FollowupJson(fu));
            tel::Emit(tel::FocusFollowupRow(fu, raduk::core::focushist::FollowupJson(fu)));   // phase 196.1
        }
    }
    // ── Cleanup ────────────────────────────────────────────────
    Log("\nShutting down...\n");
    // Roadmap item 1 (2026-12-13): the recording is finished FIRST, while
    // everything its end writes to is still open: the log, the session log,
    // the telemetry queue, Dash, and the callbacks that point into this
    // function. Unhook the recorder from the capture thread, end any run
    // (not normal: no auto-stack), and wait for the write buffer to reach
    // the disk, the trailer, the sidecar and the record included. A STOP
    // pressed just before EXIT is still draining, and is finished here too.
    // In AppCore since phase 157.0d, so the fault test quits mid-run through
    // this same code.
    {
        const bool runOpen = summaryWasRecording || capturer.IsRecording() || capturer.Flushing();
        if (capturer.IsRecording() || capturer.Flushing())
            Log("[EXIT] finishing the recording before closing: %llu frames still in RAM\n",
                (unsigned long long)(capturer.IsRecording() ? 0 : capturer.FlushPending()));
        const auto t0 = std::chrono::steady_clock::now();
        const uint64_t pending = core.StopForExit();
        const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        if (runOpen) {
            Log("[EXIT] recording finished: %u frames in %s (%llu were waiting, %.1f s)\n",
                capturer.FramesRecorded(), capturer.LastFilePath().c_str(),
                (unsigned long long)pending, secs);
            // The render loop counts a run when it sees it end; this one
            // ended after the loop's last pass.
            if (summaryWasRecording) {
                summaryFramesRecorded += capturer.FramesRecorded();
                summaryFramesDropped  += capturer.FramesDropped();
                summaryElapsedSec     += capturer.ElapsedSec();
                summaryBytesWritten   += capturer.BytesWritten();
                ++summaryRunCount;
                summaryWasRecording = false;
            }
        }
    }
    // Debt C4: the side jobs next, while everything they touch (the mount,
    // the tracker, the window, the notification bar) is still here. A
    // retro save still writing is waited for whole: its SER used to be
    // cut short after two minutes.
    // UNVERIFIED(item 116): close the real app mid retro save and mid hand-off, and read the [SHUTDOWN] and [RETRO] lines
    if (g_retroSaving.load()) Log("[RETRO] waiting for the save to finish before closing\n");
    {
        const auto t0 = std::chrono::steady_clock::now();
        const size_t waited = workers.StopAndJoin();
        if (waited)
            Log("[SHUTDOWN] waited %.0f ms for %zu side job(s) to finish\n",
                std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count(),
                waited);
    }

    usbMonitor.Stop();   // phase 197.0: joins its thread; nothing reads it after this
    gotoPanel.StopSatellite("closing");
    homeAbort("the app is closing");   // phase 199.0: stops the axes before the mount closes
    rigAbort("the app is closing");    // phase 200.0
    { std::lock_guard<std::mutex> lk(homeMx); homeSave(); }
    slog.System("Shutdown");

    // ── Session summary ────────────────────────────────────────
    // A run open at exit was finished and counted at the top of Cleanup.
    {
        float avgSeeing = (summarySeeingCount > 0)
                          ? summarySeeingAcc / (float)summarySeeingCount : 0.0f;
        std::string lastRA = "--", lastDec = "--";
        int   eafPos  = focuser.IsOpen() ? focuser.GetPosition()    : 0;
        float eafTemp = focuser.IsOpen() ? focuser.GetTemperature() : 0.0f;
        if (mount && mount->IsConnected()) {
            double ra = 0, dec = 0;
            mount->GetRADec(ra, dec);
            lastRA  = IMount::FormatRA(ra);
            lastDec = IMount::FormatDec(dec);
        }
        std::string targetName = outputTarget();
        if (targetName.empty()) targetName = "Unknown";

        slog.WriteSummary(targetName,
                          summaryFramesRecorded, summaryFramesDropped,
                          summaryElapsedSec, summaryBytesWritten,
                          summaryRunCount, avgSeeing,
                          eafPos, eafTemp, lastRA, lastDec);
    }

    // Phase 156.4 (the owner, 2026-11-21): a normal night can go to Claude
    // Code too. The hand-off is the owner's to start, so the log says the
    // exact command, for the night that is ending. (After the next launch
    // this log is raduk_log.prev.txt.)
    {
        SYSTEMTIME lt; GetLocalTime(&lt);
        const std::string night = val::NightOf(lt.wYear, lt.wMonth, lt.wDay, lt.wHour);
        Log("[NIGHT] to hand tonight to Claude: python tools\\sky_handoff.py \"%s\\field-results\\%s\" --night %s"
            " --log \"%s\" --logs \"%s\" --captures \"%s\" --rig \"%s\"\n",
            raduk::core::Paths::Root().c_str(), night.c_str(), night.c_str(),
            raduk::core::Paths::LogFile().c_str(), raduk::core::Paths::Logs().c_str(),
            controls.GetOutputDir().c_str(), raduk::core::RigConfig::PublicIniPath().c_str());
    }
    leoben.Stop();
    skyWx.Stop();
    writeValidation();   // phase 155.4: the night so far
    previewStreamer.Stop();   // its sink sends through wsServer
    wsServer.Stop();

    // Shut down Phase 50 AI before hardware teardown
    aiChat.Destroy();

    // The recording was finished at the top of Cleanup (roadmap item 1);
    // the capture thread and the hardware go now.
    // 2026-12-19: the lock's pointing corrector refers to the pointing model,
    // a local of this function that goes before AppCore (and its guide
    // thread) does.
    tracker.SetPointingCorrector(nullptr);
    tracker.Reset();
    analyzer.Stop();
    statusBar.Release();
    statusStrip.Release();
    preview.Release();
    capture.Stop();
    if (mount && mount->IsConnected()) { mount->StopSlew(0); mount->StopSlew(1); mount->Disconnect(); }
    // The atexit emergency stop runs AFTER this function returns, when
    // mountProxy and the mount it owns are already destroyed. It used to
    // call through this pointer into freed memory: a crash on every
    // close (2026-11-07). The mount is disconnected and stopped above.
    g_mountForCrash = nullptr;
    if (focuser.IsOpen()) focuser.Close();
    cam.Close();

    // Phase 196.0: the session's end, then drain the queue (to the database
    // or the spool) after everything above has emitted its last rows.
    if (telemetryStore) {
        tel::Emit(tel::SessionEnd(tel::SessionId(), tel::UtcMsNow()));
        tel::InstallSink(nullptr);
        telemetryStore->Stop();
        const tel::StoreStats ts = telemetryStore->Stats();
        Log("[TELEMETRY] session closed: %llu rows committed, %llu spooled, %llu replayed, %llu bad, %llu dropped%s%s\n",
            (unsigned long long)ts.committed, (unsigned long long)ts.spooled, (unsigned long long)ts.replayed,
            (unsigned long long)ts.bad, (unsigned long long)ts.dropped,
            ts.lastError.empty() ? "" : "; last error: ", ts.lastError.c_str());
    }
    telemetryQuit = true;
    if (telemetryBackup.joinable()) telemetryBackup.join();
    dbVault.Cancel("the app is closing");   // phase 206.0: a backup in progress stops and tidies up
    dbVault.Join();

    slog.System("Done");
    Log("Goodbye.\n");
    if (g_log) fclose(g_log);
    // The drain hook reads the window; it must not outlive it.
    capturer.SetDrainWaitHook(nullptr);
    // Phase 125: the scenario's verdict is the exit code.
    if (g_scenario) return g_scenario->Passed() ? 0 : 1;
    return 0;
}

// ──────────────────────────────────────────────────────────────

#ifdef RADUK_EMULATOR
// ── Phase 125: the sandbox a scenario runs in ──────────────────
//
//   <root>\test_runs\<name>_<stamp>\
//       logs\  captures\  data\  profiles\  shots\
//       rig.ini        the owner's, with the scenario's rig lines over it
//       workspace.ini  the owner's window layout, so windows land as usual
//       report.txt     what happened
//
// The owner's own logs, captures, pointing map and rig.ini are never
// written. Returns 0, or the process exit code to give up with.
static int SetUpScenario(const wchar_t* scriptPathW, raduk::core::ScenarioRunner& sc) {
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path script(scriptPathW);
    std::ifstream in(script, std::ios::binary);
    if (!in) { fwprintf(stderr, L"scenario: cannot read %ls\n", scriptPathW); return 2; }
    std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    std::string why;
    if (!sc.Load(text, why)) { fprintf(stderr, "scenario: %s\n", why.c_str()); return 2; }

    const std::string realRoot = raduk::core::Paths::Resolve();   // not cached
    const std::string exeDir = raduk::core::Paths::ExeDir();
    SYSTEMTIME st; GetLocalTime(&st);
    char stamp[32];
    snprintf(stamp, sizeof(stamp), "%04d%02d%02d_%02d%02d%02d",
             st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    std::string slug = script.stem().string();
    const fs::path box = fs::path(realRoot) / "test_runs" / (slug + "_" + stamp);
    for (const char* sub : { "logs", "captures", "data", "profiles", "shots" })
        fs::create_directories(box / sub, ec);
    if (ec) { fprintf(stderr, "scenario: cannot make %s\n", box.string().c_str()); return 2; }

    // What the app needs to start as it would for the owner.
    for (const auto& e : fs::directory_iterator(fs::path(realRoot) / "profiles", ec))
        if (e.path().extension() == ".ini")
            fs::copy_file(e.path(), box / "profiles" / e.path().filename(), ec);
    fs::copy_file(fs::path(realRoot) / "data" / "object_knowledge.db",
                  box / "data" / "object_knowledge.db", ec);
    fs::copy_file(fs::path(exeDir) / "rig.ini", box / "rig.ini", ec);
    fs::copy_file(fs::path(exeDir) / "workspace.ini", box / "workspace.ini", ec);
    // Phase 127: the satellite elements, so passes need no download.
    fs::copy_file(fs::path(realRoot) / "satellites.tle", box / "satellites.tle", ec);
    const std::string ini = (box / "rig.ini").string();
    for (const auto& kv : sc.Rig())
        WritePrivateProfileStringA("Rig", kv.first.c_str(), kv.second.c_str(), ini.c_str());
    for (const auto& pe : sc.ProfileEdits()) {
        const std::string pf = (box / "profiles" / pe.file).string();
        if (!fs::exists(pf, ec)) { fprintf(stderr, "scenario: no profile %s\n", pe.file.c_str()); return 2; }
        WritePrivateProfileStringA(pe.section.c_str(), pe.key.c_str(), pe.value.c_str(), pf.c_str());
    }
    // The sandbox, not wherever the owner's ini points.
    WritePrivateProfileStringA("Rig", "DataRoot", box.string().c_str(), ini.c_str());

    SetEnvironmentVariableA("RADUK_DATA_ROOT", box.string().c_str());
    SetEnvironmentVariableA("RADUK_RIG_INI", ini.c_str());
    // _putenv_s as well (2026-12-13): getenv reads the C runtime's own copy,
    // taken at start-up, which SetEnvironmentVariable does not change, so a
    // scenario's RADUK_EMU_FAULT (EmuFault.h reads it with getenv) was
    // silently ignored.
    for (const auto& kv : sc.Env()) {
        SetEnvironmentVariableA(kv.first.c_str(), kv.second.c_str());
        _putenv_s(kv.first.c_str(), kv.second.c_str());
    }
    SetCurrentDirectoryW(box.wstring().c_str());   // workspace.ini is read from here
    // Something reads RigConfig before WinMain, which loaded the owner's
    // rig.ini; the next save then wrote those values over the sandbox's
    // overrides. Load again, from the sandbox.
    raduk::core::RigConfig::Reload();

    g_scenarioDir = box.string();
    g_scenarioReport = (box / "report.txt").string();
    return 0;
}
#endif

// 2026-11-28: RadukCapture.exe --tool <name> [args...] runs one of the
// command-line tools (core/ToolRunner.h) with no window and exits with its
// code, writing what it says to stdout (a pipe, a redirect, or the console
// it was started from). For scripts such as tools/focus_mcp.py; at the
// scope the TOOLS button does the same. Returns -1 when not asked.
static int RunToolFromCommandLine() {
    int argc = 0;
    LPWSTR* wargv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!wargv || argc < 3 || wcscmp(wargv[1], L"--tool") != 0) { if (wargv) LocalFree(wargv); return -1; }
    auto narrow = [](const wchar_t* w) {
        const int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
        std::string s(n > 0 ? n - 1 : 0, '\0');
        if (n > 1) WideCharToMultiByte(CP_UTF8, 0, w, -1, s.data(), n, nullptr, nullptr);
        return s;
    };
    const std::string name = narrow(wargv[2]);
    std::vector<std::string> args;
    for (int i = 3; i < argc; ++i) args.push_back(narrow(wargv[i]));
    LocalFree(wargv);
    namespace tl = raduk::core::tools;
    tl::ToolOut o;
    int rc = 2;
    // Phase 183.3: the harness runs AutoStakkert where its output is
    // missing, exactly as AutoStackOnStop does (AutoStakkertRunner.h),
    // and waits for it. AutoStakkertPath in rig.ini, else the usual places.
    tl::AutoStakkertHook() = [](const std::string& ser, std::string& err) {
        raduk::core::AutoStakkertRunner as;
        const std::string& p = raduk::core::RigConfig::Get().autoStakkertPath;
        auto wide = [](const std::string& u) {
            const int n = MultiByteToWideChar(CP_UTF8, 0, u.c_str(), -1, nullptr, 0);
            std::wstring w(n > 0 ? (size_t)n - 1 : 0, L'\0');
            if (n > 1) MultiByteToWideChar(CP_UTF8, 0, u.c_str(), -1, w.data(), n);
            return w;
        };
        if (!p.empty()) as.SetPath(wide(p));
        if (!as.IsAvailable()) { err = "AutoStakkert not found: set AutoStakkertPath in rig.ini"; return false; }
        HANDLE done = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        raduk::core::StackResult res;
        as.StackAsync(wide(ser), [&](raduk::core::StackResult r) { res = r; SetEvent(done); });
        WaitForSingleObject(done, INFINITE);   // the runner has its own timeout
        CloseHandle(done);
        if (!res.ok) err = res.error;
        return res.ok;
    };
    if      (name == "fits2ser")         rc = tl::RunFits2Ser(args, o);
    else if (name == "ser_drop_audit")   rc = tl::RunSerDropAudit(args, o);
    else if (name == "phemu_lightcurve") rc = tl::RunPhemuLightcurve(args, o);
    else if (name == "focus_replay")     rc = tl::RunFocusReplay(args, o);
    else if (name == "stack_replay")     rc = tl::RunStackReplay(args, o);
    else if (name == "tier_move")        rc = tl::RunTierMove(args, o);
    else if (name == "quick_stack")      rc = tl::RunQuickStack(args, o);
    else if (name == "stack_compare")    rc = tl::RunStackCompare(args, o);
    else if (name == "stack_harness")    rc = tl::RunStackHarness(args, o);
    else o.text = "unknown tool " + name + ": fits2ser, ser_drop_audit, phemu_lightcurve, focus_replay, stack_replay, tier_move, quick_stack, stack_compare or stack_harness\n";
    // A GUI program has no console of its own: write to the inherited
    // handle when there is one, else to the console it was started from.
    HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
    if ((!h || h == INVALID_HANDLE_VALUE) && AttachConsole(ATTACH_PARENT_PROCESS))
        h = GetStdHandle(STD_OUTPUT_HANDLE);
    if (h && h != INVALID_HANDLE_VALUE) {
        DWORD wrote = 0;
        WriteFile(h, o.text.data(), (DWORD)o.text.size(), &wrote, nullptr);
    }
    return rc;
}

int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
    {   // before any window, DPI or font setup: a tool run has none
        const int toolRc = RunToolFromCommandLine();
        if (toolRc >= 0) return toolRc;
    }
    // Declare Per-Monitor DPI awareness so Direct2D coordinates and Win32 pixel
    // measurements stay in sync. Without this, Windows virtualizes coordinates
    // on high-DPI displays (e.g. 125%/150% scaling), causing the preview image
    // to appear off-center, the status bar text to be misaligned, and the
    // reticle to not bisect the image correctly.
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    // Phase 119.1: before any window, because each one caches its fonts.
    raduk::gui::Fonts::LoadBundled();

#ifdef RADUK_EMULATOR
    // Phase 125: --scenario <file>. Must run before the first Paths or
    // RigConfig call, since both cache what they find.
    static raduk::core::ScenarioRunner scenario;
    {
        int argc = 0;
        LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
        for (int i = 1; argv && i + 1 < argc; ++i) {
            if (wcscmp(argv[i], L"--scenario") != 0) continue;
            const int code = SetUpScenario(argv[i + 1], scenario);
            if (code != 0) { LocalFree(argv); return code; }
            g_scenario = &scenario;
            // From the first line on: startup is part of what is checked.
            raduk::core::ProbeHook() = [](const std::string& s) {
                if (!g_scenario) return;
                g_scenario->Observe(s, ScenarioNow());
                // Into the sandbox log too, so a run can be read afterwards.
                // Session lines are in the session log already.
                if (g_log && s.rfind("[SESSION]", 0) != 0) { fprintf(g_log, "%s\n", s.c_str()); fflush(g_log); }
            };
            break;
        }
        if (argv) LocalFree(argv);
    }
    const char* MUTEX_NAME = "RadukCapture_Emulator_SingleInstance";
#else
    const char* MUTEX_NAME = "RadukCapture_SingleInstance";
#endif
    HANDLE hMutex = CreateMutexA(nullptr, TRUE, MUTEX_NAME);
    if (hMutex && GetLastError() == ERROR_ALREADY_EXISTS && g_scenario) {
        // Never alongside the owner's copy: they would share the log.
        if (FILE* f = fopen(g_scenarioReport.c_str(), "w")) {
            fputs("Result: NOT RUN\nWhy: the emulator is already open; close it first.\n", f);
            fclose(f);
        }
        CloseHandle(hMutex);
        return 3;
    }
    if (hMutex && GetLastError() == ERROR_ALREADY_EXISTS) {
        MessageBoxA(nullptr,
            "RadukCapture is already running.\n\nClose the existing instance first.",
            "RadukCapture", MB_ICONWARNING | MB_OK);
        CloseHandle(hMutex);
        return 0;
    }

    Timestamp::Init();
    LogInit();
    // The mount and tracker log through CoreLog; their lines carry their
    // own timestamps and go wherever Log goes.
    raduk::core::CoreLogHook() = [](const char* line) { Log("%s", line); };
    SetUnhandledExceptionFilter(CrashHandler);
    // 2026-11-09: an exception escaping a std::thread goes straight to
    // terminate(), past the filter above. Say what it was before abort.
    std::set_terminate([]() {
        std::string what = "no exception in flight";
        try {
            if (auto e = std::current_exception()) std::rethrow_exception(e);
        } catch (const std::exception& x) {
            what = std::string("std::exception: ") + x.what();
        } catch (...) {
            what = "a non-std exception";
        }
        Log("\n[CRASH] std::terminate: %s\n[CRASH] Built %s %s. Stack:\n",
            what.c_str(), __DATE__, __TIME__);
        for (const std::string& f : raduk::core::crash::StackLines())
            Log("[CRASH]   %s\n", f.c_str());
        if (g_log) fflush(g_log);
        std::abort();
    });

#ifdef RADUK_EMULATOR
    Log("[STARTUP] Emulator build\n");
    int result = RunApp(true);
#else
    Log("[STARTUP] Hardware build\n");
    HardwareStatus hw = CheckHardware();
    bool useEmulator = false;
    if (!hw.AllPresent()) {
        // Release mutex before showing dialog — if user picks Start Emulators,
        // the emulator exe needs to acquire its own mutex without us holding it.
        if (hMutex) { CloseHandle(hMutex); hMutex = nullptr; }
        bool wantsEmulator = ShowStartupDialog(hw);
        if (wantsEmulator || !hw.AllPresent()) {
            // Either emulator was launched (wantsEmulator=true and the exe was
            // spawned) or user exited the dialog — either way, this process exits.
            if (hMutex) CloseHandle(hMutex);
            if (g_log) fclose(g_log);
            return 0;
        }
        useEmulator = wantsEmulator;
    }
    int result = RunApp(useEmulator);
#endif

    if (hMutex) CloseHandle(hMutex);
    if (g_log) fclose(g_log);
    return result;
}
