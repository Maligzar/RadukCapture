#pragma once
// ============================================================
// RigConfig.h — Phase 55: per-rig configuration
//
// Single source of truth for the constants that were previously
// scattered as literals (review T17): observing site, nominal
// plate scale, and guide rate. A Barlow / bin / site change is
// now one INI edit instead of a source hunt — and the tracking
// chain (pulse sizing, deadbands, ASTAP FOV hint) stays in sync.
//
// Persisted as rig.ini next to the executable, same Win32
// GetPrivateProfileString mechanism ProfileManager uses. A
// missing file yields the defaults below (site 0,0 — set your
// own coordinates in rig.ini; optics default to 8SE + ASI678MC
// at f/10, NexStar guide rate 1 ≈ 0.5x sidereal).
//
// NOTE: the nominal plate scale seeds UI overlays and solver
// hints only — the CentroidTracker's correction loop uses the
// MEASURED Phase 51 calibration, never this value.
// ============================================================

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX  // keep windows.h min/max macros away from std::min/max
#endif
#include "ImagingTrain.h"   // phase 149.0
#include <windows.h>
#include <string>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <cmath>
#include "CoreLog.h"
#include "IniKeep.h"   // 2026-12-06: a hand edit is not overwritten
#include "CacheGuard.h"   // phase 210.0

namespace raduk::core {

struct RigConfig {
    // Observing site
    // 0,0 by default — deliberately not a real location. Set your
    // observing site in rig.ini (alt/az math and the planner need it).
    double siteLatDeg = 0.0;    // +N
    double siteLonDeg = 0.0;    // +E (negative = west)

    // Phase 66: 0,0 is both the default AND a legal coordinate (it is a
    // real spot in the Gulf of Guinea), so the two were indistinguishable
    // and an absent rig.ini looked exactly like a deliberate site on the
    // equator. Nothing could tell "unset" from "set to zero", and a wrong
    // site was pushed to the mount in silence. Track it explicitly.
    bool        siteValid  = false;
    // How the site was obtained: manual | windows | mount | gps.
    // An explicit "manual" entry must never be replaced by an estimate.
    std::string siteSource;
    // Metres above sea level. Feeds the ADC pressure model, which
    // otherwise derives pressure from a constant tied to one town.
    double      siteElevationM = 0.0;

    static constexpr double UNKNOWN_ELEV = -1.0e9;

    bool SiteIsSet() const { return siteValid; }

    // Known filters and the band each passes, nm. Edges are the
    // practical limits of the filter AND the sensor together - the
    // IMX678 still responds past 1000nm but weakly enough that it
    // contributes little to where the dispersion extremes sit.
    struct FilterPreset { const char* name; float lowNm; float highNm; };
    static const FilterPreset* Presets(int& count) {
        static const FilterPreset kP[] = {
            { "UV/IR cut",     400.0f,  700.0f },
            { "None",          380.0f, 1000.0f },
            { "IR pass 685",   685.0f, 1000.0f },
            { "Methane 889",   880.0f,  900.0f },
        };
        count = (int)(sizeof(kP)/sizeof(kP[0]));
        return kP;
    }
    // Set the band from a preset name. Returns false and leaves the
    // band alone if the name is unknown, so a hand-edited rig.ini
    // with custom edges is not silently overwritten.
    bool ApplyFilterPreset(const std::string& name) {
        int n = 0; const FilterPreset* p = Presets(n);
        for (int i = 0; i < n; i++) {
            if (_stricmp(name.c_str(), p[i].name) == 0) {
                filterName   = p[i].name;
                filterLowNm  = p[i].lowNm;
                filterHighNm = p[i].highNm;
                return true;
            }
        }
        return false;
    }

    // Phase 66: accept a site derived at runtime (mount, Windows
    // Location, GPS). Refuses to overwrite one the user set by hand --
    // a surveyed coordinate must not be replaced by a WiFi estimate.
    // Returns true if the value was taken. Persists so the next launch
    // starts from it rather than rediscovering.
    bool AdoptSite(double latDeg, double lonDeg, double elevM,
                   const char* source) {
        if (siteValid && siteSource == "manual") {
            raduk::core::CoreLog("[RigConfig] Keeping the manual site; ignoring %s\n", source);
            return false;
        }
        if (latDeg < -90 || latDeg > 90 || lonDeg < -180 || lonDeg > 180)
            return false;
        siteLatDeg     = latDeg;
        siteLonDeg     = lonDeg;
        // Pass UNKNOWN_ELEV when the source has no vertical fix. A
        // WiFi position reports altitude 0.0, and treating that as sea
        // level would overwrite a correct elevation and skew the ADC
        // pressure model.
        if (elevM != UNKNOWN_ELEV && elevM > -500.0 && elevM < 9000.0)
            siteElevationM = elevM;
        siteSource     = source;
        siteValid      = true;
        raduk::core::CoreLog("[RigConfig] Site adopted from %s: %.1f%c %.1f%c\n", source,
               latDeg < 0 ? -latDeg : latDeg, latDeg < 0 ? 'S' : 'N',
               lonDeg < 0 ? -lonDeg : lonDeg, lonDeg < 0 ? 'W' : 'E');
        Save();
        return true;
    }

    // Great-circle distance in km to another site — used to decide
    // whether two sources genuinely disagree or merely differ in
    // precision.
    double DistanceKmTo(double latDeg, double lonDeg) const {
        constexpr double R = 6371.0, D2R = 3.14159265358979 / 180.0;
        double dLat = (latDeg - siteLatDeg) * D2R;
        double dLon = (lonDeg - siteLonDeg) * D2R;
        double a = std::sin(dLat/2) * std::sin(dLat/2)
                 + std::cos(siteLatDeg * D2R) * std::cos(latDeg * D2R)
                 * std::sin(dLon/2) * std::sin(dLon/2);
        return 2.0 * R * std::asin(std::sqrt(a < 0 ? 0 : (a > 1 ? 1 : a)));
    }

    // Optics / sensor. Phase 149.0: plateScaleArcsecPx is the EFFECTIVE
    // scale every caller reads, set by ApplyTrain() from the imaging train:
    // the measured figure when there is one, else derived from the camera's
    // pixel size and the focal length. It is still written to rig.ini, for
    // reading, but no longer read back as a setting.
    // UNVERIFIED(item 3): plate-solve one frame; the derived 0.203"/px has never met a solve
    float  plateScaleArcsecPx = 0.203f;
    float  focalLengthMm = 2032.0f;          // FocalLengthMm
    float  focalReducer  = 1.0f;             // FocalReducer: 0.63 reducer, 2 Barlow
    float  plateScaleMeasuredArcsecPx = 0.0f;// PlateScaleMeasuredArcsecPx; 0 = not measured
    std::string telescopeName = "Celestron 8SE";   // TelescopeName
    // 2026-12-14: the focal length, set once per optical train.
    // TrainOptics: what else is in the light path between the telescope
    // and the camera, in the owner's words (the T-adapter today). With
    // the telescope, camera, FocalReducer and ADCFitted it makes the
    // train's key; a change to any of them is a new train, and a new
    // focal length is set from its next Jupiter session.
    std::string trainOptics = "Celestron T-adapter";
    float  focalOverrideMm = 0.0f;           // FocalLengthOverrideMm; 0 = none
    std::string focalSetTrain;               // FocalLengthSetTrain: the key it was set for
    bool   focalSetAdopted = false;          // FocalLengthSetAdopted
    float  focalSetMeasuredMm = 0.0f;        // FocalLengthSetMeasuredMm
    float  focalSetSigmaMm = 0.0f;           // FocalLengthSetSigmaMm
    std::string focalSetWhen;                // FocalLengthSetWhen
    std::string focalSetFrom;                // FocalLengthSetFrom
    int    focalMeasureRequests = 0;         // not saved: "Measure again" adds one, and the app measures again
    // The last camera seen (CameraName, CameraWidth, CameraHeight,
    // CameraPixelUm, CameraColor). First-run defaults: this rig's camera,
    // until one connects and NoteCamera() replaces them.
    std::string cameraName    = "ZWO ASI678MC";
    int         cameraWidth   = 3840;
    int         cameraHeight  = 2160;
    float       cameraPixelUm = 2.0f;
    bool        cameraColor   = true;

    ImagingTrain Train() const {
        ImagingTrain t;
        t.camera = cameraName; t.telescope = telescopeName;
        t.sensorW = cameraWidth; t.sensorH = cameraHeight;
        t.pixelUm = cameraPixelUm; t.color = cameraColor;
        t.focalMm = focalLengthMm; t.reducer = focalReducer;
        t.measuredArcsecPx = plateScaleMeasuredArcsecPx;
        t.trainKey = TrainKey();
        t.overrideFocalMm = focalOverrideMm;
        t.setKey = focalSetTrain;
        t.setAdopted = focalSetAdopted;
        t.setMeasuredMm = focalSetMeasuredMm;
        t.setSigmaMm = focalSetSigmaMm;
        t.setWhen = focalSetWhen;
        t.setFrom = focalSetFrom;
        return t;
    }
    // "Celestron 8SE | Celestron T-adapter | ZWO ASI678MC 2.00 um | x1.00 | no ADC"
    std::string TrainKey() const {
        char b[64];
        snprintf(b, sizeof(b), " %.2f um | x%.2f | %s", cameraPixelUm, focalReducer, adcFitted ? "ADC" : "no ADC");
        return telescopeName + " | " + (trainOptics.empty() ? std::string("nothing") : trainOptics) + " | " +
               cameraName + b;
    }
    // The focal length keys, written by the app when it sets them.
    void SaveFocal() const {
        const std::string p = IniPath();
        char buf[64];
        snprintf(buf, sizeof(buf), "%.1f", focalOverrideMm);   WriteOwn("FocalLengthOverrideMm", buf, p);
        WriteOwn("FocalLengthSetTrain", focalSetTrain.c_str(), p);
        WriteOwn("FocalLengthSetAdopted", focalSetAdopted ? "1" : "0", p);
        snprintf(buf, sizeof(buf), "%.1f", focalSetMeasuredMm); WriteOwn("FocalLengthSetMeasuredMm", buf, p);
        snprintf(buf, sizeof(buf), "%.1f", focalSetSigmaMm);    WriteOwn("FocalLengthSetSigmaMm", buf, p);
        WriteOwn("FocalLengthSetWhen", focalSetWhen.c_str(), p);
        WriteOwn("FocalLengthSetFrom", focalSetFrom.c_str(), p);
        snprintf(buf, sizeof(buf), "%.4f", plateScaleArcsecPx); WriteOwn("PlateScaleArcsecPx", buf, p);
    }
    // Sets the effective plate scale from the train.
    void ApplyTrain() {
        const double s = Train().ArcsecPx();
        if (s > 0.01 && s < 20.0) plateScaleArcsecPx = (float)s;
    }
    // A camera connected: remember it, recompute the scale, save those keys.
    // Returns true when anything changed.
    bool NoteCamera(const std::string& name, int w, int h, double pixelUm, bool color) {
        if (w <= 0 || h <= 0 || !(pixelUm > 0)) return false;
        const bool same = name == cameraName && w == cameraWidth && h == cameraHeight &&
                          std::fabs(pixelUm - cameraPixelUm) < 1e-3 && color == cameraColor;
        cameraName = name; cameraWidth = w; cameraHeight = h;
        cameraPixelUm = (float)pixelUm; cameraColor = color;
        ApplyTrain();
        if (!same) SaveCamera();
        return !same;
    }
    void SaveCamera() const {
        const std::string p = IniPath();
        char buf[64];
        WriteOwn("CameraName", cameraName.c_str(), p.c_str());
        snprintf(buf, sizeof(buf), "%d", cameraWidth);  WriteOwn("CameraWidth", buf, p.c_str());
        snprintf(buf, sizeof(buf), "%d", cameraHeight); WriteOwn("CameraHeight", buf, p.c_str());
        snprintf(buf, sizeof(buf), "%.3f", cameraPixelUm); WriteOwn("CameraPixelUm", buf, p.c_str());
        WriteOwn("CameraColor", cameraColor ? "1" : "0", p.c_str());
        snprintf(buf, sizeof(buf), "%.4f", plateScaleArcsecPx); WriteOwn("PlateScaleArcsecPx", buf, p.c_str());
    }
    // Phase 108: sets the resolution a run can lose to rotation.
    float  apertureMm = 203.0f;
    // Phase 188.1: how seeing in arcseconds is measured (the owner's
    // choice, 2026-12-05). "planet": from the target's own image motion,
    // nothing on the telescope, rough on a disc. "dimm": a printed
    // two-hole mask splits a star, and the mount cancels out; set the
    // holes' diameter and centre-to-centre spacing.
    //   SeeingMode=planet
    //   DimmHoleMm=50
    //   DimmSeparationMm=140
    std::string seeingMode = "planet";
    // Phase 186.1: retro-record, the last seconds always kept in RAM so
    // Ctrl+Shift+K can save what already happened. 0 is off (the default:
    // it takes RAM). RetroRamPercent caps it at a share of the RAM free
    // when it is set up, whatever the seconds ask for.
    //   RetroSeconds=60
    //   RetroRamPercent=25
    float  retroSeconds = 0.0f;
    float  retroRamPercent = 25.0f;
    float  dimmHoleMm = 0.0f;
    float  dimmSeparationMm = 0.0f;
    // Phase 161.3: the central obstruction as a fraction of the aperture's
    // diameter. CALIBRATE FOCUS turns the growth of a defocused image into
    // focal-plane travel per step, and the size of the hole in that image
    // is part of the sum. 0.34 is the 8SE's secondary baffle over its 203
    // mm; a refractor is 0.
    //   CentralObstruction=0.34
    // UNVERIFIED(item 59): the 8SE's obstruction, measured on a defocused star (hole diameter over disc diameter)
    float  centralObstruction = 0.34f;
    // Phase 77: hand each finished recording to AutoStakkert
    // automatically. Off by default - stacking is minutes of CPU and
    // should be opted into, not sprung on someone mid-session.
    // ── Optical bandpass (Phase 82) ───────────────────────────
    //
    // Which filter is physically on the camera, and the band it
    // passes. This is not bookkeeping: ADCAssistant computes
    // atmospheric dispersion between the band edges, and it used to
    // hardcode 450-700nm - which IS a UV/IR cut passband. So the
    // dispersion model silently assumed the filter was fitted. Take
    // it off and the IMX678 sees past 1000nm, the real extremes are
    // much further apart, and the ADC advice is understated in the
    // unsafe direction.
    //
    // Persisted, unlike the readiness check's manual ticks. A dust
    // cap being off last night says nothing about tonight; a filter
    // stays on the camera until it is deliberately changed.
    std::string filterName   = "UV/IR cut";
    float       filterLowNm  = 400.0f;
    float       filterHighNm = 700.0f;

    // "ser", "fits" or "avi" (phase 147). SER is the default: it is
    // what the stacking chain reads.
    std::string captureFormat = "ser";

    // Phase 148: what TAKE TIFF writes, "raw" (the mosaic as sent) or
    // "rgb" (debayered).
    std::string stillMode = "raw";

    // Phase 107: move the ROI to hold a locked target.
    bool        roiFollow = false;
    // 2026-12-12: who centres the planet while FOLLOW holds it, with
    // PLANET LOCK locked: "center" (the mount, the default), "auto" (the
    // window above roiFollowHighAltDeg or when the mount struggles, with
    // a warm handoff either way) or "window" (the mount gets no
    // corrections). See FollowHandoff in RoiFollower.h.
    std::string roiFollowHandoff    = "center";
    float       roiFollowHighAltDeg = 75.0f;

    // Phase 108: stop at the derotation window instead of only warning,
    // and rename finished Lights for WinJUPOS.
    bool        derotationStop = false;
    bool        winJuposNames  = true;
    // Phase 192.1: WinJUPOS-ready packaging. "WinJUPOS", "PVOL" or "off"
    // (the default: phase 108's rename above goes on as before). On, a
    // finished Light is renamed to the convention's name (packageRename)
    // or keeps its name with the convention's in the sidecar, and
    // <base>_winjupos.txt is written beside it. observerCode is the
    // name's observer field (WinJUPOS's own observer code).
    std::string nameConvention = "off";
    bool        packageRename  = true;
    std::string observerCode;

    // Phase 210.0: stop a recording when its RAM cache (the write buffer)
    // is this full, percent, and write out what it holds (CacheGuard.h).
    // Set in Settings (PREFS), 50 to 100 in 5% steps; 95 by default. A
    // hand edit is held to 50..100: nothing in rig.ini turns it off.
    int         cacheStopPct = kCacheStopDefaultPct;
    void SaveCacheStop() const {
        WriteOwn("CacheStopPct", std::to_string(cacheStopPct).c_str(), IniPath());
    }

    // Phase 157.0c: an auto-acquire (PLANET LOCK) finds and calibrates on a
    // wide frame, then returns to the profile's frame once it ends. Max
    // 0 means the whole sensor.
    bool        acquireWide     = true;
    int         acquireWideMaxW = 0;
    int         acquireWideMaxH = 0;

    // Phase 162: the Moon map. Sections along one side of a quadrant; 0
    // sizes them for the frame, so one always fits at any camera angle.
    int         moonMapSectionsPerSide = 0;
    // Lock on the surface before each section's run, and a focus sweep
    // every so many sections (0 never). Starting figures, not measured.
    bool        moonMapLock         = true;
    int         moonMapRefocusEvery = 10;
    float       moonMapSettleSec    = 8.0f;

    // Phase 163: the Tonight tab's night plan for planets and stars. Each
    // ticked target gets one visit in GOOD (45-60) or PRIME (60+): an
    // overhead of slew + lock + focus, then this much imaging. The Sun
    // limit is off at 90 (daylight allowed); the Sun distance is safety.
    // Starting figures, not measured.
    // Phase 182.2: 0 asks for each target's whole window; no upper cap but
    // a day. PLAN TONIGHT's length box writes it.
    float       nightPlanVisitMin     = 20.0f;
    float       nightPlanMinVisitMin  = 5.0f;
    // Phase 182.2: a visit's RUNS go on for its whole slot (1), rather than
    // stopping after AutorunRuns runs (0, as before 3.3.149).
    bool        nightPlanRunsFill     = true;
    float       nightPlanSettleSec    = 20.0f;   // after a slew; the slew itself at SatSlewDegPerSec
    float       nightPlanLockSec      = 180.0f;
    float       nightPlanFocusSec     = 120.0f;
    float       nightPlanSunMaxDeg    = 90.0f;
    float       nightPlanSunAvoidDeg  = 30.0f;
    float       nightPlanPassMarginSec = 120.0f;
    // Plan only this many hours from now; 0 plans to astronomical dawn.
    float       nightPlanHours         = 0.0f;

    // Phase 113: a sequence of runs. Starting figures, not measured ones.
    int         autorunRuns         = 10;
    float       autorunGapSec       = 15.0f;
    int         autorunRefocusEvery = 3;
    float       autorunMinAltDeg    = 20.0f;
    // Phase 114: the bar as a percentage of tonight's best. 0 never waits.
    // UNVERIFIED(item 37): seeing figure logged beside the eye through a change in the sky
    // 2026-12-06: 0 by default (it was 80). The seeing figure is not yet
    // calibrated, and on 2026-12-05 the wait held every run for 3 minutes
    // against one good moment early in the night.
    int         autorunSeeingPct     = 0;
    float       autorunSeeingHoldSec = 180.0f;
    // Phase 144: on Jupiter, a due focus sweep waits out a prime spell
    // (the Red Spot near the meridian, a moon or shadow on the disc) for
    // this many minutes at most. 0 never waits. A starting figure.
    float       autorunPrimeDeferMin = 30.0f;
    // 2026-11-24: RUNS is pressed centred and in focus, and that focuser
    // position is the sequence's baseline. A refocus that fails, or ends
    // further than this many steps from it, goes back to the baseline.
    // UNVERIFIED(item 65): refocus results logged against the baseline over a sequence
    int         runsFocusMaxDrift    = 2000;
    // 2026-12-06 (the owner): "The Goto option is a problem since it
    // introduces alignment to just use auto runs. Until we master
    // alignment it just makes it frustrating." GOTO + RUNS on the GoTo
    // tab is hidden unless this is 1; RUN on the OUTPUT tab needs no GoTo.
    bool        goToRunsShown        = false;
    // Phase 128: near-Earth objects fainter than this stay off the sky
    // map. 16 is a guess at what the 8SE and the 678MC show in a few
    // seconds of video; the night will say.
    float       neoMagLimit = 16.0f;
    // Phase 123: correct GoTos from the pointing map. 0 off, 1 the map
    // from every night, 2 tonight's only. Off until the score in the
    // log says one helps on this mount.
    int         pointingMapApply = 0;

    bool        autoStackOnStop = false;
    std::string autoStakkertPath;       // blank = probe the usual places

    // Mount guide rate behind PulseGuide, on-sky arcsec/second
    float  guideRateArcsecPerSec = 7.5f;

    // Optional pin for the NexStar hand control's serial port, e.g.
    // "COM4". Empty (the default) means auto-detect: SerialPortScan
    // probes the ports Windows reports as present and keeps the one
    // that answers the NexStar echo. Set this only to override a
    // scan that picks the wrong device; a stale value falls back to
    // auto-detect rather than failing the connect.
    // Phase 67: degrees of cumulative azimuth travel before the cord-wrap
    // warning fires. Depends on cable length and how they are dressed, so
    // it is per-rig rather than a constant.
    // Phase 67 step 4: bearing FROM the mount TO where the observer
    // stands, degrees true. One number, because everything the align
    // helper says is relative to it -- and it is a question answerable
    // in the dark, unlike "which way is north".
    // -1 means unasked; 0 is a legal bearing (due north).
    double observerBearingDeg = -1.0;
    bool ObserverBearingSet() const { return observerBearingDeg >= 0.0; }
    // Set by "Don't show again" on the align helper.
    bool showAlignHelper = true;
    // Phase 68: the readiness dialog appears only on a failure. This
    // turns even that off, because a tool that cannot be silenced is
    // one people learn to resent.
    bool showReadinessCheck = true;

    // Phase 26 step 2: night vision survives a restart. Its own spec
    // asked for this and it was never stored, so the one setting whose
    // whole purpose is protecting dark adaptation had to be switched on
    // again every time the app was reopened -- in the dark, which is
    // exactly when a bright screen does the damage.
    bool nightVision = false;
    // Phase 132.4: interface motion (the toast's rise, the notification's
    // slide, the fades). Off makes every transition instant.
    bool uiMotion = true;
    // Phase 132.8: short tones for record start, record stop and fault.
    // Off by default; AudioCues=1 turns them on.
    bool audioCues = false;
    // Phase 132.6b: Windows' dark scrollbars on the list views and the
    // app's own scrolling windows. DarkScrollbars=0 keeps the classic ones.
    bool darkScrollbars = true;
    // Phase 132.10a: [BRWSR] opens the dashboard as an Edge app window (no
    // address bar). DashboardAppWindow=0 uses the default browser instead.
    bool dashboardAppWindow = true;
    // Phase 134.1: panels snap to each other and to the screen edge while
    // dragged or sized. PanelSnap=0 turns it off; Shift does it per drag.
    bool panelSnap = true;
    // Phase 212.0: the telemetry deck's frame rates, at rest and while
    // recording, and whether it draws at all while recording (0: it holds
    // its last picture until the recording ends). It spends to a budget
    // either way (core/DeckBudget.h).
    int  telemetryDeckFps = 20;
    int  telemetryDeckRecFps = 5;
    bool telemetryDeckWhileRecording = true;
    // Preview overlay telemetry (histogram / temperature / sharpness
    // drawn on the image). Remembered, because on a multi-screen desk
    // it gets turned off once and should stay off.
    bool overlayTelemetry = true;

    // Is an atmospheric dispersion corrector actually in the imaging
    // train? Default NO, because most trains do not have one and a
    // readout about a part you do not own is noise at best and, in the
    // case of the alignment tool, a number inviting you to adjust
    // something that is not there. Ticked on the readiness dialog when
    // one is fitted. Everything ADC -- the preview arrow, the FOCUSER
    // readout and the Shift+A alignment window -- keys off this.
    bool adcFitted = false;
    // Phase 168: where the zenith lies in the camera's frame, degrees
    // clockwise from the frame's top, for the preview's RGB ALIGN. On an
    // alt-az mount it is fixed to the camera: jog up in altitude and watch
    // which way the target moves in the frame; the zenith is the opposite.
    // 180 (zenith toward the bottom) is what RGB ALIGN always assumed.
    //   CameraZenithAngleDeg=180
    float cameraZenithAngleDeg = 180.0f;

    // Phase 12b: unprompted advice from the local LLM. Off by default --
    // it costs GPU time and not everyone wants a running commentary.
    bool advisoryEnabled = false;
    int  advisoryIntervalS = 180;

    // ── Last session's camera state ───────────────────────────
    // Phase 88. Startup used to write hardcoded values over whatever
    // the rig was last doing: gain 100, 8 ms, full frame, 8-bit. A
    // night's tuning survived only if it had been saved into a profile
    // first, and the capture format did not survive at all. These hold
    // the live state instead, so a relaunch comes back where you left.
    //
    // -1 / 0 means "never stored", and then the old defaults apply, so
    // a first run and an upgrade both behave as before.
    int   lastRoiWidth   = 0;
    int   lastRoiHeight  = 0;
    int   lastBitDepth   = 0;
    int   lastGain       = -1;
    float lastExposureMs = -1.0f;
    int   lastGamma      = -1;
    int   lastWbRed      = -1;
    int   lastWbBlue     = -1;
    int   lastUsb        = -1;
    bool  HasLastCamera() const { return lastGain >= 0; }
    bool  HasLastFormat() const { return lastRoiWidth > 0 && lastRoiHeight > 0; }

    // Phase 67 step 6: an obstruction sector in azimuth - a house, a
    // wall, a tree. Degrees true, running CLOCKWISE from start to end.
    // Equal values mean no arc, which is the default: most sites do
    // not need one and an accidental sector would be worse than none.
    double keepOutStartDeg = 0.0;
    double keepOutEndDeg   = 0.0;
    bool KeepOutSet() const { return keepOutStartDeg != keepOutEndDeg; }

    double wrapLimitDeg = 360.0;

    // Phase 116: where the tube may go while it flies a satellite pass.
    // The ceiling keeps the camera off the base and the azimuth axis out
    // of the keyhole. Starting figures, until someone has looked.
    double satMinAltDeg  = 15.0;
    double satMaxAltDeg  = 80.0;
    double satMaxRateDeg = 3.0;

    // Phase 118: what a changeover between passes costs. A slew's speed
    // is a guess until measured, and every pass logs what it really took.
    double satSlewDegPerSec = 2.4;
    double satSettleSec     = 15.0;
    double satBufferSec     = 20.0;

    std::string mountPort;
    // 2026-12-23: the Smart DewHeater 2x's COM port, read only. Empty means
    // the port with its USB id (core/DewHeaterLink.h).
    std::string dewHeaterPort;
    // What is on each heater port: short names for the panel, the lanes
    // and telemetry (the owner: the dew ring and a camera strap).
    std::string dewHeater1Name = "RING", dewHeater2Name = "CAMERA";

    // Pin an exact ASCOM telescope ProgID, skipping discovery.
    // Empty means discover, which is what it has always done.
    //
    // This exists because discovery refuses a set of drivers by
    // name, and two of the reasons are about this machine rather
    // than about the drivers: ASIMount grabs COM3 here, DeviceHub
    // was misconfigured here. Both are right for this rig and
    // neither is a fact about ASCOM. Naming a ProgID is not
    // discovery, so the refusal list does not apply to it: set
    // this to ASCOM.Simulator.Telescope to exercise the generic
    // path with no mount on the desk, or to ASIMount on a rig that
    // actually has one.
    std::string ascomProgId;

    // P5.6: the WebSocket server's shared secret. 64 hex characters,
    // generated on first run by main.cpp. Deliberately NOT written by
    // Save(): it has one writer, SaveWsToken(), so saving the rest of
    // the rig can never change or clear it. Never log it.
    std::string wsToken;

    void SaveRoiFollow() const {
        WriteOwn("RoiFollow", roiFollow ? "1" : "0",
                                   IniPath().c_str());
        WriteOwn("RoiFollowHandoff", roiFollowHandoff.c_str(), IniPath().c_str());
    }

    void SaveDerotationStop() const {
        WriteOwn("DerotationStop",
                                   derotationStop ? "1" : "0",
                                   IniPath().c_str());
    }

    void SaveCaptureFormat() const {
        WriteOwn("CaptureFormat", captureFormat.c_str(),
                                   IniPath().c_str());
    }

    void SaveStillMode() const {
        WriteOwn("StillMode", stillMode.c_str(), IniPath().c_str());
    }

    void SaveWsToken() const {
        WriteOwn("WsToken", wsToken.c_str(), IniPath().c_str());
    }

    // The home network (owner's decision, 2026-10-25). Hand-set in
    // rig.ini and, like WsToken, never written by Save().
    //   WsLan=1      listen on the home network, not only this PC.
    //                RADUK_WS_LAN=1 in the environment still does it too.
    //   WsLanOpen=1  a client on a PRIVATE network address needs no
    //                token. Loopback and public addresses still do --
    //                ws::PeerExemptFromToken is the whole rule.
    bool wsLan     = false;
    bool wsLanOpen = false;

    // Leoben, the owner's assistant on another PC, as a source of
    // weather and sky conditions. Empty URL = off. The token is
    // Leoben's LEOBEN_API_TOKEN; never log it.
    //   LeobenUrl=http://elminster:5000
    //   LeobenToken=<Leoben's API token>
    std::string leobenUrl;
    std::string leobenToken;

    // Phase 165.2: where the weather comes from. internal = RadukCapture
    // fetches it itself (Open-Meteo, 7Timer, NWS; through the Offline
    // switch, never without a site); leoben = Leoben only, as before;
    // both = internal, with Leoben standing in and a WXCMP line in the
    // session log comparing the two; off = none. Unset: "both" when a
    // LeobenUrl is set, else "internal" (core/SiteWeather.h).
    //   WeatherSource=internal
    std::string weatherSource;

    // Phase 156.1: the unattended sky run's hard limits. It refuses to start
    // until all three are set (core/SkyRun.h), and never widens them.
    //   SkyHorizon=0:15,90:25,180:20,270:15   azimuth:lowest altitude, interpolated
    //   SkySlewAltMax=85                      the highest altitude it may slew to
    //   SkySlewAz=0..360                      the azimuth range (0..360: no limit,
    //                                         set on purpose; 300..60 wraps north)
    std::string skyHorizon, skySlewAltMax, skySlewAz;
    // The star-field group's stars, from the owner's list, in his order:
    //   SkyStars=Vega,Arcturus,Capella
    // and the dark window: the run works while the Sun is below this.
    //   SkyDarkSunAltDeg=-10
    std::string skyStars;
    double      skyDarkSunAltDeg = -10.0;
    // Where the run, the PARK button and Dash park the tube: az:alt. The
    // app converts it to RA/Dec for the moment, GoTos it, and turns
    // tracking off. No default (phase 156.2a, the owner, 2026-11-21).
    //   SkyParkAltAz=0:5
    std::string skyParkAltAz;

    // Phase 141.1, the PHEMU event recording. The time server the PC
    // clock is checked against before and after an event (UDP 123, or
    // the port after a colon, Sntp.h SplitHostPort), and
    // the name IMCCE's observation sheet gives this site and telescope:
    // no spaces, and a different name for a different telescope.
    //   TimeServer=pool.ntp.org
    //   PhemuSite=Home_8SE
    std::string timeServer = "pool.ntp.org";

    // Phase 151.0. Offline=1: never try the internet (JPL, CelesTrak,
    // IMCCE, an internet time server). Everything that needs it keeps
    // what it has cached and says it is offline. Without it the app
    // notices a missing network by itself and stops trying for ten
    // minutes at a time. LAN hosts (Leoben, Ollama, a local time server)
    // are unaffected.
    //   Offline=0
    int         offline = 0;
    std::string phemuSite  = "RadukCapture_8SE";

    // Phase 204.0: aircraft near the site, asked for directly from this PC
    // (the owner, 2026-12-19: "never from Elminster"). The status strip's
    // FLIGHTS field is green while the feed answers, red while it does not.
    //   FlightSource=internet     adsb.fi's open data (default); through Offline
    //   FlightSource=receiver     a local ADS-B receiver at FlightReceiverUrl
    //   FlightSource=off          none
    //   FlightReceiverUrl=http://raspberrypi:8080/data/aircraft.json
    //   FlightRadiusKm=40         the circle round the site that is kept
    //   FlightWarn=1              phase 204.4: warn before a plane crosses the field (0 = off)
    std::string flightSource;
    std::string flightReceiverUrl;
    double      flightRadiusKm = 40.0;
    int         flightWarn = 1;

    // Phase 209.1: POINT SOLVE's own frame (the owner, 2026-12-20: "Build
    // it now"). A press takes one frame on the full sensor at this exposure
    // and gain, puts his settings back, and solves it.
    //   SolveExposureMs=2000   0 = off: solve the live frame as it is
    //   SolveGain=350
    double      solveExposureMs = 2000.0;
    double      solveGain = 350.0;

    // Phase 190.1: the TRANSITS tab. How many days ahead it searches
    // (up to 7: the elements are stale long before), and which
    // satellites, by NORAD catalog number, from the cached elements
    // (satellites.tle). The default is ISS, Tianhe and Hubble.
    //   TransitDays=3
    //   TransitSatellites=25544,48274,20580
    double      transitDays = 3.0;
    std::string transitSatellites = "25544,48274,20580";

    // Phase 139. The focuser's backlash in steps: the knob's slack plus
    // the mirror's shift, which autofocus's final approach and every
    // one-sided move go past by. -1 (the default) uses the EAF's own
    // setting, or 200 if that is 0; autofocus logs what each sweep
    // measures ("Backlash measured on this sweep"), and once several
    // agree, that figure belongs here. The EAF's own compensation is set
    // to 0 while the app runs, so it is not applied twice, and put back
    // on disconnect.
    //   FocuserBacklashSteps=-1
    // Phase 139.2: every focuser move ends travelling outward, so a step
    // number is one focus position however it was reached. 0 turns it off.
    //   FocuserOneSidedMoves=1
    int  focuserBacklashSteps = -1;
    bool focuserOneSidedMoves = true;
    // Phase 222: when the EAF's USB cable is out, carry on over its
    // Bluetooth (an EAF with a battery), and go back to USB when the
    // cable is back. 0: USB only, as before.
    //   EafBluetooth=1
    bool eafBluetooth = true;
    // Phase 161.2: how far a one-sided move goes past its target before
    // coming back, in steps. It has only to exceed the knob's real slack;
    // a larger figure costs a little time and nothing else. -1 (the
    // default): three times the backlash figure, at least 1500.
    //   FocuserOvershootSteps=-1
    int  focuserOvershootSteps = -1;
    // Phase 161.0a: the furthest one focuser command may travel, in steps.
    // A longer move is refused and says so; the panel's GO TO asks for a
    // second press and then makes it. Autofocus stays within this of
    // where it started. The default is about two turns of the 8SE's knob.
    // 0 turns the guard off.
    //   FocuserMaxTravelSteps=12000
    int  focuserMaxTravelSteps = 12000;
    // Phase 187.1: how far COLLIMATE takes the focuser out from the last
    // autofocus (or from where it is) so a star becomes a ring big enough
    // to read the shadow in. 400 steps make the emulator's ring about 75 px
    // across; a real 8SE's figure is to be found on the sky (UNVERIFIED).
    //   CollimateDefocusSteps=400
    int  collimateDefocusSteps = 400;
    // Phase 145.4: which way every move ends, "out" (rising step numbers)
    // or "in". Set it so the last travel pushes the 8SE's primary toward
    // the corrector, against gravity; which that is depends on the EAF's
    // mounting and reverse setting (the help says how to check).
    std::string focuserFinalDirection = "out";
    // Phase 145.3: after the coarse HFD sweep, a fine pass on the edge
    // metric; 0 is the routine as it was before.
    bool autofocusFineStage = true;
    // Phase 161.5b: what the fine pass's edge metric scores, "luminance"
    // (all four sites of each Bayer cell, the default) or "green" (the
    // two green sites). Green is worth trying on a target low in the sky,
    // where dispersion draws the colours apart; see FocusMetric.h.
    //   AutofocusChannel=luminance
    std::string autofocusChannel = "luminance";
    // Phase 198.1: what AUTO FOCUS runs. refine (the default): REFINE,
    // autofocus for a planet already in focus, exposure set inside the
    // target's range first, probes one critical focus zone apart, one
    // capped correction. sweep: the old wide V-curve sweep (kept until
    // MVP2, focusing a disc from far out, replaces it).
    //   AutofocusMode=refine
    std::string autofocusMode = "refine";
    // 2026-12-12 (the owner: "Exposure should be dialed in first. Not
    // refined."): what exposure AUTO FOCUS focuses at. standard (the
    // default): the target's standard exposure and gain
    // (profiles/FocusPreset.h), held for the whole run; a target with no
    // standard figure settles AE as before. auto: AE settles it, as before
    // 2026-12-12.
    //   AutofocusExposure=standard
    std::string autofocusExposure = "standard";
    // 2026-12-12: overrides of those standard figures, name:ms:gain,
    // comma separated, each still held inside the target's range. Empty:
    // the built-in figures.
    //   FocusPresets=Jupiter:5:300,Saturn:12:350
    std::string focusPresets;
    // Phase 198.1: the critical focus zone in focuser steps, when CALIBRATE
    // FOCUS has not measured it. 0 (the default): the newest calibration's
    // figure, else the mechanical estimate (about 66 steps at f/10).
    //   FocusZoneSteps=0
    int  focusZoneSteps = 0;
    // 2026-12-13 (wiki/Autofocus.md, tests/af_monte_carlo.cpp): the sweep's
    // fine pass takes its frames in this many batches, this far apart, so
    // a point's error comes from readings that do not all share one
    // stretch of seeing. 1: one burst, as before.
    //   AutofocusFineBatches=4
    //   AutofocusFineBatchGapMs=250
    int  autofocusFineBatches = 4;
    int  autofocusFineBatchGapMs = 250;
    // 2026-12-13: 1 runs the same-sky A/B after every sweep, not only when
    // the result measured a tenth worse than the start.
    //   AutofocusVerifyAlways=0
    bool autofocusVerifyAlways = false;
    // 2026-12-13: REFINE's fit. parabola (the default): the phase-198
    // weighted parabola through 1/score, five probes. asymmetric: seven
    // probes and an asymmetric Lorentzian with a floor, which the Monte
    // Carlo harness preferred (wiki/Autofocus.md); a clear night decides.
    //   AutofocusRefineFit=parabola
    std::string autofocusRefineFit = "parabola";
    // Phase 198.6: when REFINE finds no peak but its probes slope steadily
    // (or it starts far from tonight's baseline), it walks toward focus at
    // most this many steps from where it began. 0: never walk; refuse as
    // before. 8,000 is about 1.4 turns of the knob (5,760 steps a turn).
    //   AutofocusWalkSteps=8000
    int  autofocusWalkSteps = 8000;
    // 2026-12-13: how far, in steps (1 sigma), the focuser lands from the
    // same target when sent there the same way, when it has been measured
    // (wiki/Autofocus.md, the three-part error). -1: not measured.
    //   FocuserRepeatSteps=-1
    int  focuserRepeatSteps = -1;

    // Phase 137. The Great Red Spot's System II longitude, measured on a
    // date, and its drift. Published figures disagree (Sky & Telescope
    // assumed 91 on 2026-06-01, drifting +1.75 deg a month; Project Pluto
    // about 16 deg a year), and each degree moves a transit 1.65 min, so
    // set it from a recent ALPO, BAA or JUPOS measurement. The app warns
    // when the date is more than 60 days old.
    //   GrsLonSys2=91
    //   GrsEpoch=2026-06-01
    //   GrsDriftDegPerMonth=1.75
    double      grsLonSys2 = 91.0;
    std::string grsEpoch   = "2026-06-01";
    double      grsDriftDegPerMonth = 1.75;
    // Phase 225: the three above are the fallback now. The longitude comes
    // from the measurement database (JUPOS's archive, fetched and kept on
    // this PC, sky/GrsData.h) once it has been fetched. The owner's own
    // WinJUPOS measurement files (.mea) in this folder join that table,
    // source "own". Empty: none.
    //   GrsOwnMeaFolder=D:\WinJUPOS\Measurements
    std::string grsOwnMeaFolder;

    // Phase 228.0: where the dew-heater controller is mounted tonight,
    // "tube" (on the tube's front, which moves the balance forward) or
    // "tripod". Named in each night's [LIMITS] lines (core/TrackLimits.h)
    // so the altitude stick-slip of nights with each can be compared.
    // Empty: not said.
    //   HeaterControllerOn=tube
    std::string heaterControllerOn;

    // Singleton — loads rig.ini on first access
    static RigConfig& Get() {
        static RigConfig cfg = LoadFromDisk();
        return cfg;
    }
    // Phase 125: a scenario run moves IniPath to its sandbox after the
    // first Get, so it reads the file again from there.
    static void Reload() { Get() = LoadFromDisk(); }

    // 2026-12-06: what the loader read, so Save can tell a hand edit made
    // while the app ran from its own value (core/IniKeep.h).
    static IniKeep& Keep() { static IniKeep k; return k; }
    // A key the app writes on its own (camera, ROI follow, the site...):
    // its own value, so the next Save does not take it for a hand edit.
    static void WriteOwn(const char* key, const char* text, const std::string& path) {
        WritePrivateProfileStringA("Rig", key, text, path.c_str());
        Keep().Wrote(key, text);
    }

    // 2026-12-06: the sky limits and park, read again from rig.ini, so an
    // edit made there while the app runs counts at the next self-test
    // press (they were read once, at start). The app never writes these
    // in Save, so nothing here can clash with a save.
    static void RefreshSkyKeys() {
        const std::string p = IniPath();
        auto rs = [&](const char* key) {
            char buf[512] = {};
            GetPrivateProfileStringA("Rig", key, "", buf, sizeof(buf), p.c_str());
            return std::string(buf);
        };
        RigConfig& c = Get();
        c.skyHorizon    = rs("SkyHorizon");
        c.skySlewAltMax = rs("SkySlewAltMax");
        c.skySlewAz     = rs("SkySlewAz");
        c.skyParkAltAz  = rs("SkyParkAltAz");
    }

    void Save() const {
        std::string p = IniPath();
        // 2026-12-06: a key edited by hand since it was read is left as the
        // owner wrote it (it was put back at every save before this).
        auto put = [&](const char* key, const char* text) {
            char cur[512] = {};
            GetPrivateProfileStringA("Rig", key, "", cur, sizeof(cur), p.c_str());
            std::string why;
            if (!Keep().MayWrite(key, cur[0] != 0, cur, &why)) {
                if (!why.empty()) raduk::core::CoreLog("[RIG] %s\n", why.c_str());
                return;
            }
            WritePrivateProfileStringA("Rig", key, text, p.c_str());
            Keep().Wrote(key, text);
        };
        auto wf = [&](const char* key, double v) {
            char buf[32];
            snprintf(buf, sizeof(buf), "%.6f", v);
            put(key, buf);
        };
        auto ws = [&](const char* key, const std::string& v) { put(key, v.c_str()); };
        wf("SiteLatDeg", siteLatDeg);
        wf("SiteLonDeg", siteLonDeg);
        wf("PlateScaleArcsecPx", plateScaleArcsecPx);   // the effective figure, for reading
        wf("FocalLengthMm", focalLengthMm);
        wf("FocalReducer", focalReducer);
        wf("PlateScaleMeasuredArcsecPx", plateScaleMeasuredArcsecPx);
        ws("TelescopeName", telescopeName);
        ws("TrainOptics", trainOptics);
        wf("FocalLengthOverrideMm", focalOverrideMm);
        ws("FocalLengthSetTrain", focalSetTrain);
        ws("FocalLengthSetAdopted", focalSetAdopted ? "1" : "0");
        wf("FocalLengthSetMeasuredMm", focalSetMeasuredMm);
        wf("FocalLengthSetSigmaMm", focalSetSigmaMm);
        ws("FocalLengthSetWhen", focalSetWhen);
        ws("FocalLengthSetFrom", focalSetFrom);
        ws("FilterName", filterName);
        wf("FilterLowNm",  filterLowNm);
        wf("FilterHighNm", filterHighNm);
        ws("CaptureFormat", captureFormat);
        ws("StillMode", stillMode);
        ws("RoiFollow", roiFollow ? "1" : "0");
        ws("RoiFollowHandoff", roiFollowHandoff);
        wf("RoiFollowHighAltDeg", roiFollowHighAltDeg);
        ws("DerotationStop", derotationStop ? "1" : "0");
        ws("WinJuposNames", winJuposNames ? "1" : "0");
        ws("NameConvention", nameConvention);
        ws("PackageRename", packageRename ? "1" : "0");
        ws("ObserverCode", observerCode);
        ws("CacheStopPct", std::to_string(cacheStopPct));   // phase 210.0
        ws("AcquireWide", acquireWide ? "1" : "0");
        wf("AcquireWideMaxW", acquireWideMaxW);
        wf("AcquireWideMaxH", acquireWideMaxH);
        wf("AutorunRuns", autorunRuns);
        wf("AutorunGapSec", autorunGapSec);
        wf("AutorunRefocusEvery", autorunRefocusEvery);
        wf("PointingMapApply", pointingMapApply);
        wf("AutorunMinAltDeg", autorunMinAltDeg);
        wf("MoonMapSectionsPerSide", moonMapSectionsPerSide);
        wf("MoonMapLock", moonMapLock ? 1 : 0);
        wf("MoonMapRefocusEvery", moonMapRefocusEvery);
        wf("MoonMapSettleSec", moonMapSettleSec);
        wf("NightPlanVisitMin", nightPlanVisitMin);
        wf("NightPlanMinVisitMin", nightPlanMinVisitMin);
        wf("NightPlanSettleSec", nightPlanSettleSec);
        wf("NightPlanLockSec", nightPlanLockSec);
        wf("NightPlanFocusSec", nightPlanFocusSec);
        wf("NightPlanSunMaxDeg", nightPlanSunMaxDeg);
        wf("NightPlanSunAvoidDeg", nightPlanSunAvoidDeg);
        wf("NightPlanPassMarginSec", nightPlanPassMarginSec);
        wf("NightPlanHours", nightPlanHours);
        wf("NightPlanRunsFill", nightPlanRunsFill ? 1 : 0);
        wf("AutorunSeeingPct", autorunSeeingPct);
        wf("AutorunSeeingHoldSec", autorunSeeingHoldSec);
        wf("AutorunPrimeDeferMin", autorunPrimeDeferMin);
        wf("RunsFocusMaxDrift", runsFocusMaxDrift);
        wf("GoToRunsShown", goToRunsShown ? 1 : 0);
        wf("FocuserBacklashSteps", focuserBacklashSteps);
        ws("FocuserOneSidedMoves", focuserOneSidedMoves ? "1" : "0");
        ws("EafBluetooth", eafBluetooth ? "1" : "0");
        wf("FocuserMaxTravelSteps", focuserMaxTravelSteps);
        wf("CollimateDefocusSteps", collimateDefocusSteps);
        wf("FocuserOvershootSteps", focuserOvershootSteps);
        ws("FocuserFinalDirection", focuserFinalDirection);
        ws("AutofocusFineStage", autofocusFineStage ? "1" : "0");
        ws("AutofocusChannel", autofocusChannel);
        ws("AutofocusMode", autofocusMode);
        ws("AutofocusExposure", autofocusExposure);
        ws("FocusPresets", focusPresets);
        wf("FocusZoneSteps", focusZoneSteps);
        wf("AutofocusFineBatches", autofocusFineBatches);
        wf("AutofocusFineBatchGapMs", autofocusFineBatchGapMs);
        ws("AutofocusVerifyAlways", autofocusVerifyAlways ? "1" : "0");
        ws("AutofocusRefineFit", autofocusRefineFit);
        wf("AutofocusWalkSteps", autofocusWalkSteps);
        wf("FocuserRepeatSteps", focuserRepeatSteps);
        wf("GrsLonSys2", grsLonSys2);
        ws("GrsEpoch", grsEpoch);
        ws("GrsOwnMeaFolder", grsOwnMeaFolder);
        ws("HeaterControllerOn", heaterControllerOn);   // phase 228.0
        wf("GrsDriftDegPerMonth", grsDriftDegPerMonth);
        wf("NeoMagLimit", neoMagLimit);
        wf("ApertureMm", apertureMm);
        wf("CentralObstruction", centralObstruction);
        ws("SeeingMode", seeingMode);
        wf("RetroSeconds", retroSeconds);
        wf("RetroRamPercent", retroRamPercent);
        wf("DimmHoleMm", dimmHoleMm);
        wf("DimmSeparationMm", dimmSeparationMm);
        ws("AutoStackOnStop", autoStackOnStop ? "1" : "0");
        ws("AutoStakkertPath", autoStakkertPath);
        wf("GuideRateArcsecPerSec", guideRateArcsecPerSec);
        wf("SiteElevationM", siteElevationM);
        wf("WrapLimitDeg", wrapLimitDeg);
        wf("SatMinAltDeg",  satMinAltDeg);
        wf("SatMaxAltDeg",  satMaxAltDeg);
        wf("SatMaxRateDeg", satMaxRateDeg);
        wf("SatSlewDegPerSec", satSlewDegPerSec);
        wf("SatSettleSec",     satSettleSec);
        wf("SatBufferSec",     satBufferSec);
        wf("KeepOutStartDeg", keepOutStartDeg);
        wf("KeepOutEndDeg",   keepOutEndDeg);
        wf("ObserverBearingDeg", observerBearingDeg);
        wf("ShowAlignHelper", showAlignHelper ? 1.0 : 0.0);
        wf("ShowReadinessCheck", showReadinessCheck ? 1.0 : 0.0);
        wf("NightVision", nightVision ? 1.0 : 0.0);
        wf("UiMotion", uiMotion ? 1.0 : 0.0);
        wf("AudioCues", audioCues ? 1.0 : 0.0);
        wf("DarkScrollbars", darkScrollbars ? 1.0 : 0.0);
        wf("DashboardAppWindow", dashboardAppWindow ? 1.0 : 0.0);
        wf("PanelSnap", panelSnap ? 1.0 : 0.0);
        wf("TelemetryDeckFps", (double)telemetryDeckFps);
        wf("TelemetryDeckRecFps", (double)telemetryDeckRecFps);
        wf("TelemetryDeckWhileRecording", telemetryDeckWhileRecording ? 1.0 : 0.0);
        wf("OverlayTelemetry", overlayTelemetry ? 1.0 : 0.0);
        wf("ADCFitted", adcFitted ? 1.0 : 0.0);
        wf("AdvisoryEnabled",   advisoryEnabled ? 1.0 : 0.0);
        wf("AdvisoryIntervalS", (double)advisoryIntervalS);
        wf("LastRoiWidth",   (double)lastRoiWidth);
        wf("LastRoiHeight",  (double)lastRoiHeight);
        wf("LastBitDepth",   (double)lastBitDepth);
        wf("LastGain",       (double)lastGain);
        wf("LastExposureMs", (double)lastExposureMs);
        wf("LastGamma",      (double)lastGamma);
        wf("LastWbRed",      (double)lastWbRed);
        wf("LastWbBlue",     (double)lastWbBlue);
        wf("LastUsb",        (double)lastUsb);
        WriteOwn("SiteSource",
                                   siteSource.empty() ? "manual" : siteSource.c_str(),
                                   p.c_str());
        WriteOwn("MountPort",
                                   mountPort.c_str(), p.c_str());
        raduk::core::CoreLog("[RigConfig] Saved %s\n", p.c_str());
    }

public:   // IniPath: main.cpp keeps the last target in [Session] beside the rest
    static std::string PublicIniPath() { return IniPath(); }
private:
    static std::string IniPath() {
        // Phase 125: a scenario run keeps its own.
        char env[MAX_PATH] = {};
        if (GetEnvironmentVariableA("RADUK_RIG_INI", env, MAX_PATH) > 0) return env;
        char exe[MAX_PATH] = {};
        GetModuleFileNameA(nullptr, exe, MAX_PATH);
        std::string p(exe);
        size_t slash = p.find_last_of("\\/");
        if (slash != std::string::npos) p.resize(slash + 1);
        return p + "rig.ini";
    }

    static RigConfig LoadFromDisk() {
        RigConfig cfg;
        std::string p = IniPath();
        auto rs = [&](const char* key, const std::string& def) -> std::string {
            char buf[512] = {};
            GetPrivateProfileStringA("Rig", key, "", buf, sizeof(buf), p.c_str());
            Keep().Loaded(key, buf[0] != 0, buf);   // 2026-12-06
            return buf[0] ? std::string(buf) : def;
        };
        auto rf = [&](const char* key, double def) -> double {
            char buf[64] = {};
            GetPrivateProfileStringA("Rig", key, "", buf, sizeof(buf), p.c_str());
            Keep().Loaded(key, buf[0] != 0, buf);   // 2026-12-06
            if (!buf[0]) return def;
            char* end = nullptr;
            double v = strtod(buf, &end);
            return (end && end != buf) ? v : def;
        };
        // Phase 66: presence, not value. A key that is absent means the
        // site is unknown; a key reading 0.0 means someone chose the
        // equator. Conflating them is what let a wrong site reach the
        // mount silently.
        auto present = [&](const char* key) -> bool {
            char buf[64] = {};
            GetPrivateProfileStringA("Rig", key, "", buf, sizeof(buf), p.c_str());
            return buf[0] != 0;
        };
        bool haveLat = present("SiteLatDeg");
        bool haveLon = present("SiteLonDeg");

        cfg.siteLatDeg            = rf("SiteLatDeg", cfg.siteLatDeg);
        cfg.siteLonDeg            = rf("SiteLonDeg", cfg.siteLonDeg);
        cfg.siteValid             = haveLat && haveLon;
        cfg.siteElevationM        = rf("SiteElevationM", cfg.siteElevationM);
        cfg.wrapLimitDeg          = rf("WrapLimitDeg", cfg.wrapLimitDeg);
        cfg.satMinAltDeg          = rf("SatMinAltDeg",  cfg.satMinAltDeg);
        cfg.satMaxAltDeg          = rf("SatMaxAltDeg",  cfg.satMaxAltDeg);
        cfg.satMaxRateDeg         = rf("SatMaxRateDeg", cfg.satMaxRateDeg);
        cfg.satSlewDegPerSec      = rf("SatSlewDegPerSec", cfg.satSlewDegPerSec);
        cfg.satSettleSec          = rf("SatSettleSec",     cfg.satSettleSec);
        cfg.satBufferSec          = rf("SatBufferSec",     cfg.satBufferSec);
        cfg.keepOutStartDeg       = rf("KeepOutStartDeg", cfg.keepOutStartDeg);
        cfg.keepOutEndDeg         = rf("KeepOutEndDeg",   cfg.keepOutEndDeg);
        cfg.observerBearingDeg    = rf("ObserverBearingDeg", cfg.observerBearingDeg);
        cfg.showAlignHelper       = rf("ShowAlignHelper", 1.0) != 0.0;
        cfg.showReadinessCheck    = rf("ShowReadinessCheck", 1.0) != 0.0;
        cfg.nightVision           = rf("NightVision", 0.0) != 0.0;
        cfg.uiMotion              = rf("UiMotion", 1.0) != 0.0;
        cfg.audioCues             = rf("AudioCues", 0.0) != 0.0;
        cfg.darkScrollbars        = rf("DarkScrollbars", 1.0) != 0.0;
        cfg.dashboardAppWindow    = rf("DashboardAppWindow", 1.0) != 0.0;
        cfg.panelSnap             = rf("PanelSnap", 1.0) != 0.0;
        cfg.telemetryDeckFps      = (std::max)(1, (std::min)(30, (int)rf("TelemetryDeckFps", 20.0)));
        cfg.telemetryDeckRecFps   = (std::max)(1, (std::min)(30, (int)rf("TelemetryDeckRecFps", 5.0)));
        cfg.telemetryDeckWhileRecording = rf("TelemetryDeckWhileRecording", 1.0) != 0.0;
        cfg.overlayTelemetry      = rf("OverlayTelemetry", 1.0) != 0.0;
        cfg.adcFitted             = rf("ADCFitted", 0.0) != 0.0;
        cfg.cameraZenithAngleDeg  = (float)rf("CameraZenithAngleDeg", cfg.cameraZenithAngleDeg);
        cfg.advisoryEnabled       = rf("AdvisoryEnabled", 0.0) != 0.0;
        cfg.advisoryIntervalS     = (int)rf("AdvisoryIntervalS", 180.0);
        if (cfg.advisoryIntervalS < 30 || cfg.advisoryIntervalS > 3600)
            cfg.advisoryIntervalS = 180;
        cfg.lastRoiWidth          = (int)rf("LastRoiWidth",   0.0);
        cfg.lastRoiHeight         = (int)rf("LastRoiHeight",  0.0);
        cfg.lastBitDepth          = (int)rf("LastBitDepth",   0.0);
        cfg.lastGain              = (int)rf("LastGain",      -1.0);
        cfg.lastExposureMs        = (float)rf("LastExposureMs", -1.0);
        cfg.lastGamma             = (int)rf("LastGamma",     -1.0);
        cfg.lastWbRed             = (int)rf("LastWbRed",     -1.0);
        cfg.lastWbBlue            = (int)rf("LastWbBlue",    -1.0);
        cfg.lastUsb               = (int)rf("LastUsb",       -1.0);

        // A stored camera value outside its usable range must not be
        // applied. The emulator discards USB bandwidth and answers 0 for
        // it, so without this a session saved on the bench would restore
        // bandwidth 0 to the real camera and stop it streaming. Each
        // field is checked on its own: one bad number should not discard
        // the rest of a good session.
        auto bad = [](int v, int lo, int hi) { return v < lo || v > hi; };
        if (bad(cfg.lastGain,   0,  600))  cfg.lastGain   = -1;
        if (bad(cfg.lastGamma,  1,  100))  cfg.lastGamma  = -1;
        if (bad(cfg.lastWbRed,  1,   99))  cfg.lastWbRed  = -1;
        if (bad(cfg.lastWbBlue, 1,   99))  cfg.lastWbBlue = -1;
        if (bad(cfg.lastUsb,   40,  100))  cfg.lastUsb    = -1;
        if (cfg.lastExposureMs <= 0.0f || cfg.lastExposureMs > 600000.0f)
            cfg.lastExposureMs = -1.0f;
        // The format is checked against the real sensor by the caller,
        // which reads back what the camera granted; only nonsense is
        // rejected here.
        if (cfg.lastRoiWidth  < 8 || cfg.lastRoiWidth  > 16384 ||
            cfg.lastRoiHeight < 2 || cfg.lastRoiHeight > 16384) {
            cfg.lastRoiWidth = cfg.lastRoiHeight = 0;
        }
        if (cfg.lastBitDepth != 8 && cfg.lastBitDepth != 16)
            cfg.lastBitDepth = 0;
        {
            char sbuf[32] = {};
            GetPrivateProfileStringA("Rig", "SiteSource", "", sbuf, sizeof(sbuf), p.c_str());
            cfg.siteSource = sbuf[0] ? sbuf : (cfg.siteValid ? "manual" : "");
        }
        // Phase 149.0: the imaging train. PlateScaleArcsecPx is no longer
        // read as a setting -- except once, to keep a figure someone set by
        // hand: an old rig.ini whose value is more than 1% from the derived
        // nominal one, with no measured key yet, becomes the measured one.
        cfg.focalLengthMm  = (float)rf("FocalLengthMm", cfg.focalLengthMm);
        cfg.focalReducer   = (float)rf("FocalReducer", cfg.focalReducer);
        cfg.plateScaleMeasuredArcsecPx = (float)rf("PlateScaleMeasuredArcsecPx", -1.0);
        cfg.telescopeName  = rs("TelescopeName", cfg.telescopeName);
        cfg.cameraName     = rs("CameraName", cfg.cameraName);
        cfg.cameraWidth    = (int)rf("CameraWidth", cfg.cameraWidth);
        cfg.cameraHeight   = (int)rf("CameraHeight", cfg.cameraHeight);
        cfg.cameraPixelUm  = (float)rf("CameraPixelUm", cfg.cameraPixelUm);
        cfg.cameraColor    = rs("CameraColor", cfg.cameraColor ? "1" : "0") == "1";
        if (!(cfg.focalLengthMm > 50.0f && cfg.focalLengthMm < 50000.0f)) cfg.focalLengthMm = 2032.0f;
        if (!(cfg.focalReducer > 0.1f && cfg.focalReducer < 10.0f)) cfg.focalReducer = 1.0f;
        if (cfg.cameraWidth <= 0 || cfg.cameraHeight <= 0 || cfg.cameraWidth > 65536 || cfg.cameraHeight > 65536) {
            cfg.cameraWidth = 3840; cfg.cameraHeight = 2160;
        }
        if (!(cfg.cameraPixelUm > 0.5f && cfg.cameraPixelUm < 50.0f)) cfg.cameraPixelUm = 2.0f;
        if (cfg.plateScaleMeasuredArcsecPx < 0.0f) {
            const float legacy = (float)rf("PlateScaleArcsecPx", 0.0);
            cfg.plateScaleMeasuredArcsecPx = 0.0f;
            const double nominal = cfg.Train().NominalArcsecPx();
            if (legacy > 0.01f && legacy < 20.0f && nominal > 0 &&
                std::fabs(legacy - nominal) > 0.01 * nominal)
                cfg.plateScaleMeasuredArcsecPx = legacy;
        }
        if (!(cfg.plateScaleMeasuredArcsecPx > 0.01f && cfg.plateScaleMeasuredArcsecPx < 20.0f))
            cfg.plateScaleMeasuredArcsecPx = 0.0f;
        // 2026-12-14: the focal length set for a train, and the owner's own.
        cfg.trainOptics        = rs("TrainOptics", cfg.trainOptics);
        cfg.focalOverrideMm    = (float)rf("FocalLengthOverrideMm", 0.0);
        cfg.focalSetTrain      = rs("FocalLengthSetTrain", "");
        cfg.focalSetAdopted    = rs("FocalLengthSetAdopted", "0") == "1";
        cfg.focalSetMeasuredMm = (float)rf("FocalLengthSetMeasuredMm", 0.0);
        cfg.focalSetSigmaMm    = (float)rf("FocalLengthSetSigmaMm", 0.0);
        cfg.focalSetWhen       = rs("FocalLengthSetWhen", "");
        cfg.focalSetFrom       = rs("FocalLengthSetFrom", "");
        if (!(cfg.focalOverrideMm > 50.0f && cfg.focalOverrideMm < 50000.0f)) cfg.focalOverrideMm = 0.0f;
        if (!(cfg.focalSetMeasuredMm > 50.0f && cfg.focalSetMeasuredMm < 50000.0f)) {
            cfg.focalSetMeasuredMm = 0.0f;
            cfg.focalSetAdopted = false;
        }
        if (!(cfg.focalSetSigmaMm >= 0.0f && cfg.focalSetSigmaMm < 5000.0f)) cfg.focalSetSigmaMm = 0.0f;
        cfg.ApplyTrain();
        cfg.filterName            = rs("FilterName", cfg.filterName);
        cfg.filterLowNm           = (float)rf("FilterLowNm",  cfg.filterLowNm);
        cfg.filterHighNm          = (float)rf("FilterHighNm", cfg.filterHighNm);
        cfg.captureFormat         = rs("CaptureFormat", cfg.captureFormat);
        cfg.stillMode             = rs("StillMode", cfg.stillMode) == "rgb" ? "rgb" : "raw";
        cfg.roiFollow             = rs("RoiFollow", cfg.roiFollow ? "1" : "0") == "1";
        cfg.roiFollowHandoff      = rs("RoiFollowHandoff", cfg.roiFollowHandoff);
        cfg.roiFollowHighAltDeg   = (float)rf("RoiFollowHighAltDeg", cfg.roiFollowHighAltDeg);
        cfg.derotationStop        = rs("DerotationStop", cfg.derotationStop ? "1" : "0") == "1";
        cfg.winJuposNames         = rs("WinJuposNames", cfg.winJuposNames ? "1" : "0") == "1";
        cfg.nameConvention        = rs("NameConvention", cfg.nameConvention);
        cfg.packageRename         = rs("PackageRename", cfg.packageRename ? "1" : "0") == "1";
        cfg.observerCode          = rs("ObserverCode", cfg.observerCode);
        cfg.cacheStopPct          = ParseCacheStopPct(rs("CacheStopPct", ""));   // phase 210.0
        cfg.acquireWide           = rs("AcquireWide", cfg.acquireWide ? "1" : "0") == "1";
        cfg.acquireWideMaxW       = (int)rf("AcquireWideMaxW", cfg.acquireWideMaxW);
        cfg.acquireWideMaxH       = (int)rf("AcquireWideMaxH", cfg.acquireWideMaxH);
        if (cfg.acquireWideMaxW < 0) cfg.acquireWideMaxW = 0;
        if (cfg.acquireWideMaxH < 0) cfg.acquireWideMaxH = 0;
        cfg.autorunRuns           = (int)rf("AutorunRuns", cfg.autorunRuns);
        cfg.autorunGapSec         = (float)rf("AutorunGapSec", cfg.autorunGapSec);
        cfg.autorunRefocusEvery   = (int)rf("AutorunRefocusEvery", cfg.autorunRefocusEvery);
        cfg.pointingMapApply      = (int)rf("PointingMapApply", cfg.pointingMapApply);
        if (cfg.pointingMapApply < 0 || cfg.pointingMapApply > 2) cfg.pointingMapApply = 0;
        cfg.autorunMinAltDeg      = (float)rf("AutorunMinAltDeg", cfg.autorunMinAltDeg);
        cfg.moonMapSectionsPerSide = (int)rf("MoonMapSectionsPerSide", cfg.moonMapSectionsPerSide);
        if (cfg.moonMapSectionsPerSide < 0 || cfg.moonMapSectionsPerSide > 12) cfg.moonMapSectionsPerSide = 0;
        cfg.moonMapLock           = rf("MoonMapLock", cfg.moonMapLock ? 1 : 0) != 0;
        cfg.moonMapRefocusEvery   = (int)rf("MoonMapRefocusEvery", cfg.moonMapRefocusEvery);
        if (cfg.moonMapRefocusEvery < 0) cfg.moonMapRefocusEvery = 0;
        cfg.moonMapSettleSec      = (float)rf("MoonMapSettleSec", cfg.moonMapSettleSec);
        if (cfg.moonMapSettleSec < 4.0f) cfg.moonMapSettleSec = 4.0f;   // outlasts the GoTo's own 3 s
        auto clampF = [](float v, float lo, float hi, float dflt) {
            return (v >= lo && v <= hi) ? v : dflt;   // NaN fails both
        };
        // Phase 182.2: 0 is the whole window; the old 240-minute cap is gone.
        cfg.nightPlanVisitMin    = clampF((float)rf("NightPlanVisitMin", cfg.nightPlanVisitMin), 0.0f, 1440.0f, 20.0f);
        if (cfg.nightPlanVisitMin > 0.0f && cfg.nightPlanVisitMin < 1.0f) cfg.nightPlanVisitMin = 1.0f;
        cfg.nightPlanMinVisitMin = clampF((float)rf("NightPlanMinVisitMin", cfg.nightPlanMinVisitMin), 1.0f, 240.0f, 5.0f);
        if (cfg.nightPlanVisitMin > 0.0f && cfg.nightPlanMinVisitMin > cfg.nightPlanVisitMin)
            cfg.nightPlanMinVisitMin = cfg.nightPlanVisitMin;
        cfg.nightPlanRunsFill    = rf("NightPlanRunsFill", cfg.nightPlanRunsFill ? 1 : 0) != 0.0;
        cfg.nightPlanSettleSec   = clampF((float)rf("NightPlanSettleSec", cfg.nightPlanSettleSec), 0.0f, 600.0f, 20.0f);
        cfg.nightPlanLockSec     = clampF((float)rf("NightPlanLockSec", cfg.nightPlanLockSec), 0.0f, 1800.0f, 180.0f);
        cfg.nightPlanFocusSec    = clampF((float)rf("NightPlanFocusSec", cfg.nightPlanFocusSec), 0.0f, 1800.0f, 120.0f);
        cfg.nightPlanSunMaxDeg   = clampF((float)rf("NightPlanSunMaxDeg", cfg.nightPlanSunMaxDeg), -90.0f, 90.0f, 90.0f);
        cfg.nightPlanSunAvoidDeg = clampF((float)rf("NightPlanSunAvoidDeg", cfg.nightPlanSunAvoidDeg), 10.0f, 90.0f, 30.0f);
        cfg.nightPlanPassMarginSec = clampF((float)rf("NightPlanPassMarginSec", cfg.nightPlanPassMarginSec), 0.0f, 1800.0f, 120.0f);
        cfg.nightPlanHours       = clampF((float)rf("NightPlanHours", cfg.nightPlanHours), 0.0f, 24.0f, 0.0f);
        cfg.autorunSeeingPct      = (int)rf("AutorunSeeingPct", cfg.autorunSeeingPct);
        cfg.autorunSeeingHoldSec  = (float)rf("AutorunSeeingHoldSec", cfg.autorunSeeingHoldSec);
        cfg.autorunPrimeDeferMin  = (float)rf("AutorunPrimeDeferMin", cfg.autorunPrimeDeferMin);
        if (!(cfg.autorunPrimeDeferMin >= 0.0f) || cfg.autorunPrimeDeferMin > 120.0f) cfg.autorunPrimeDeferMin = 30.0f;
        cfg.runsFocusMaxDrift     = (int)rf("RunsFocusMaxDrift", cfg.runsFocusMaxDrift);
        if (cfg.runsFocusMaxDrift < 100 || cfg.runsFocusMaxDrift > 50000) cfg.runsFocusMaxDrift = 2000;
        cfg.goToRunsShown         = rf("GoToRunsShown", cfg.goToRunsShown ? 1 : 0) != 0.0;
        cfg.focuserBacklashSteps  = (int)rf("FocuserBacklashSteps", cfg.focuserBacklashSteps);
        if (cfg.focuserBacklashSteps < -1 || cfg.focuserBacklashSteps > 20000) cfg.focuserBacklashSteps = -1;
        cfg.focuserOneSidedMoves  = rs("FocuserOneSidedMoves", cfg.focuserOneSidedMoves ? "1" : "0") == "1";
        cfg.eafBluetooth          = rs("EafBluetooth", cfg.eafBluetooth ? "1" : "0") == "1";
        cfg.focuserMaxTravelSteps = (int)rf("FocuserMaxTravelSteps", cfg.focuserMaxTravelSteps);
        if (cfg.focuserMaxTravelSteps < 0 || cfg.focuserMaxTravelSteps > 600000) cfg.focuserMaxTravelSteps = 12000;
        cfg.collimateDefocusSteps = (int)rf("CollimateDefocusSteps", cfg.collimateDefocusSteps);
        if (cfg.collimateDefocusSteps < 50 || cfg.collimateDefocusSteps > 5000) cfg.collimateDefocusSteps = 400;
        cfg.focuserOvershootSteps = (int)rf("FocuserOvershootSteps", cfg.focuserOvershootSteps);
        if (cfg.focuserOvershootSteps < -1 || cfg.focuserOvershootSteps > 20000) cfg.focuserOvershootSteps = -1;
        cfg.focuserFinalDirection = rs("FocuserFinalDirection", cfg.focuserFinalDirection) == "in" ? "in" : "out";
        cfg.autofocusFineStage    = rs("AutofocusFineStage", cfg.autofocusFineStage ? "1" : "0") == "1";
        cfg.autofocusChannel      = rs("AutofocusChannel", cfg.autofocusChannel) == "green" ? "green" : "luminance";
        cfg.autofocusMode         = rs("AutofocusMode", cfg.autofocusMode) == "sweep" ? "sweep" : "refine";
        cfg.autofocusExposure     = rs("AutofocusExposure", cfg.autofocusExposure) == "auto" ? "auto" : "standard";
        cfg.focusPresets          = rs("FocusPresets", cfg.focusPresets);
        cfg.focusZoneSteps        = (int)rf("FocusZoneSteps", cfg.focusZoneSteps);
        if (cfg.focusZoneSteps < 0 || cfg.focusZoneSteps > 5000) cfg.focusZoneSteps = 0;
        cfg.autofocusFineBatches  = (int)rf("AutofocusFineBatches", cfg.autofocusFineBatches);
        if (cfg.autofocusFineBatches < 1 || cfg.autofocusFineBatches > 10) cfg.autofocusFineBatches = 4;
        cfg.autofocusFineBatchGapMs = (int)rf("AutofocusFineBatchGapMs", cfg.autofocusFineBatchGapMs);
        if (cfg.autofocusFineBatchGapMs < 0 || cfg.autofocusFineBatchGapMs > 5000) cfg.autofocusFineBatchGapMs = 250;
        cfg.autofocusVerifyAlways = rs("AutofocusVerifyAlways", cfg.autofocusVerifyAlways ? "1" : "0") == "1";
        cfg.autofocusRefineFit    = rs("AutofocusRefineFit", cfg.autofocusRefineFit) == "asymmetric" ? "asymmetric" : "parabola";
        cfg.autofocusWalkSteps    = (int)rf("AutofocusWalkSteps", cfg.autofocusWalkSteps);
        if (cfg.autofocusWalkSteps < 0 || cfg.autofocusWalkSteps > 30000) cfg.autofocusWalkSteps = 8000;
        cfg.focuserRepeatSteps    = (int)rf("FocuserRepeatSteps", cfg.focuserRepeatSteps);
        if (cfg.focuserRepeatSteps < -1 || cfg.focuserRepeatSteps > 5000) cfg.focuserRepeatSteps = -1;
        cfg.grsLonSys2            = rf("GrsLonSys2", cfg.grsLonSys2);
        cfg.grsEpoch              = rs("GrsEpoch", cfg.grsEpoch);
        cfg.grsOwnMeaFolder       = rs("GrsOwnMeaFolder", cfg.grsOwnMeaFolder);
        cfg.heaterControllerOn    = rs("HeaterControllerOn", cfg.heaterControllerOn);   // phase 228.0
        cfg.grsDriftDegPerMonth   = rf("GrsDriftDegPerMonth", cfg.grsDriftDegPerMonth);
        cfg.neoMagLimit           = (float)rf("NeoMagLimit", cfg.neoMagLimit);
        cfg.apertureMm            = (float)rf("ApertureMm", cfg.apertureMm);
        cfg.seeingMode            = rs("SeeingMode", cfg.seeingMode) == "dimm" ? "dimm" : "planet";
        cfg.retroSeconds          = (float)rf("RetroSeconds", cfg.retroSeconds);
        cfg.retroRamPercent       = (float)rf("RetroRamPercent", cfg.retroRamPercent);
        if (!(cfg.retroSeconds >= 0.0f) || cfg.retroSeconds > 3600.0f) cfg.retroSeconds = 0.0f;
        if (!(cfg.retroRamPercent > 0.0f) || cfg.retroRamPercent > 75.0f) cfg.retroRamPercent = 25.0f;
        cfg.dimmHoleMm            = (float)rf("DimmHoleMm", cfg.dimmHoleMm);
        cfg.dimmSeparationMm      = (float)rf("DimmSeparationMm", cfg.dimmSeparationMm);
        if (!(cfg.dimmHoleMm >= 0.0f) || cfg.dimmHoleMm > 500.0f) cfg.dimmHoleMm = 0.0f;
        if (!(cfg.dimmSeparationMm >= 0.0f) || cfg.dimmSeparationMm > 1000.0f) cfg.dimmSeparationMm = 0.0f;
        cfg.centralObstruction    = (float)rf("CentralObstruction", cfg.centralObstruction);
        if (!(cfg.centralObstruction >= 0.0f) || cfg.centralObstruction > 0.9f) cfg.centralObstruction = 0.34f;
        cfg.autoStackOnStop       = rs("AutoStackOnStop", cfg.autoStackOnStop ? "1" : "0") == "1";
        cfg.autoStakkertPath      = rs("AutoStakkertPath", cfg.autoStakkertPath);
        cfg.guideRateArcsecPerSec = (float)rf("GuideRateArcsecPerSec", cfg.guideRateArcsecPerSec);

        // Optional explicit mount port. Read as a raw string: blank
        // means auto-detect, which is the normal case.
        {
            char pbuf[32] = {};
            GetPrivateProfileStringA("Rig", "MountPort", "", pbuf, sizeof(pbuf), p.c_str());
            cfg.mountPort = pbuf;
            char dbuf[32] = {};
            GetPrivateProfileStringA("Rig", "DewHeaterPort", "", dbuf, sizeof(dbuf), p.c_str());
            cfg.dewHeaterPort = dbuf;
            char nbuf[24] = {};
            GetPrivateProfileStringA("Rig", "DewHeater1Name", "RING", nbuf, sizeof(nbuf), p.c_str());
            cfg.dewHeater1Name = nbuf[0] ? nbuf : "RING";
            GetPrivateProfileStringA("Rig", "DewHeater2Name", "CAMERA", nbuf, sizeof(nbuf), p.c_str());
            cfg.dewHeater2Name = nbuf[0] ? nbuf : "CAMERA";
            for (std::string* n : { &cfg.dewHeater1Name, &cfg.dewHeater2Name })
                for (char& c : *n) if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
        cfg.ascomProgId = rs("AscomProgId", "");
        }
        cfg.wsToken = rs("WsToken", "");
        cfg.wsLan       = rs("WsLan", "0") == "1";
        cfg.wsLanOpen   = rs("WsLanOpen", "0") == "1";
        cfg.leobenUrl   = rs("LeobenUrl", "");
        cfg.leobenToken = rs("LeobenToken", "");
        cfg.weatherSource = rs("WeatherSource", "");
        cfg.skyHorizon    = rs("SkyHorizon", "");
        cfg.skySlewAltMax = rs("SkySlewAltMax", "");
        cfg.skySlewAz     = rs("SkySlewAz", "");
        cfg.skyStars      = rs("SkyStars", "");
        cfg.skyParkAltAz  = rs("SkyParkAltAz", "");
        cfg.skyDarkSunAltDeg = rf("SkyDarkSunAltDeg", cfg.skyDarkSunAltDeg);
        cfg.timeServer  = rs("TimeServer", cfg.timeServer);
        cfg.offline     = (int)rf("Offline", cfg.offline) != 0 ? 1 : 0;
        if (cfg.timeServer.empty()) cfg.timeServer = "pool.ntp.org";
        cfg.flightSource      = rs("FlightSource", "");
        cfg.flightReceiverUrl = rs("FlightReceiverUrl", "");
        cfg.flightRadiusKm    = rf("FlightRadiusKm", cfg.flightRadiusKm);
        if (!(cfg.flightRadiusKm >= 1.0 && cfg.flightRadiusKm <= 400.0)) cfg.flightRadiusKm = 40.0;
        cfg.flightWarn        = (int)rf("FlightWarn", cfg.flightWarn) != 0 ? 1 : 0;
        cfg.solveExposureMs   = rf("SolveExposureMs", cfg.solveExposureMs);
        if (!(cfg.solveExposureMs >= 0.0 && cfg.solveExposureMs <= 30000.0)) cfg.solveExposureMs = 2000.0;
        cfg.solveGain         = rf("SolveGain", cfg.solveGain);
        if (!(cfg.solveGain >= 0.0 && cfg.solveGain <= 1000.0)) cfg.solveGain = 350.0;
        cfg.phemuSite   = rs("PhemuSite", cfg.phemuSite);
        if (cfg.phemuSite.empty()) cfg.phemuSite = "RadukCapture_8SE";
        cfg.transitDays       = rf("TransitDays", cfg.transitDays);
        cfg.transitSatellites = rs("TransitSatellites", cfg.transitSatellites);
        if (cfg.transitSatellites.empty()) cfg.transitSatellites = "25544,48274,20580";

        // Sanity clamps — a corrupted INI must not produce absurd pulse
        // sizing or site math
        // An out-of-range site is corrupt, not zero. Clamping it to 0,0
        // would manufacture exactly the plausible-looking wrong site this
        // phase exists to prevent.
        if (cfg.siteLatDeg < -90 || cfg.siteLatDeg > 90 ||
            cfg.siteLonDeg < -180 || cfg.siteLonDeg > 180) {
            raduk::core::CoreLog("[RigConfig] Site out of range (%.4f,%.4f) - treating as unset\n",
                   cfg.siteLatDeg, cfg.siteLonDeg);
            cfg.siteLatDeg = 0.0;
            cfg.siteLonDeg = 0.0;
            cfg.siteValid  = false;
        }
        if (cfg.plateScaleArcsecPx < 0.01f || cfg.plateScaleArcsecPx > 20.0f)
            cfg.plateScaleArcsecPx = 0.203f;
        if (cfg.guideRateArcsecPerSec < 0.5f || cfg.guideRateArcsecPerSec > 60.0f)
            cfg.guideRateArcsecPerSec = 7.5f;
        // A nonsense band would feed the Edlen expansion values outside
        // its domain and produce a dispersion figure that looks
        // authoritative and is meaningless. Fall back to the UV/IR cut
        // passband, which is what the model assumed before it was
        // configurable at all.
        if (cfg.filterLowNm  < 300.0f || cfg.filterLowNm  > 1200.0f ||
            cfg.filterHighNm < 300.0f || cfg.filterHighNm > 1200.0f ||
            cfg.filterHighNm <= cfg.filterLowNm + 10.0f) {
            cfg.filterName   = "UV/IR cut";
            cfg.filterLowNm  = 400.0f;
            cfg.filterHighNm = 700.0f;
        }

        // Phase 66: cross-check longitude against the OS timezone. The UTC
        // offset implies a longitude band (offset x 15 deg); real borders
        // are irregular, so the tolerance is deliberately loose and only a
        // gross mismatch trips it. This is the check that would have caught
        // a 0,0 site instantly: UTC-5 implies about -75 deg, so 0.0 sits
        // 75 deg away while a genuine -74.0 is only 1 deg away.
        if (cfg.siteValid) {
            // _get_timezone returns the CRT's default (PST) until the
            // timezone is initialised, so a process that has not yet
            // called a localtime function reads the wrong meridian.
            // Observed: this machine is US Mountain Standard Time
            // (UTC-7) but reported UTC-8 without this call.
            _tzset();
            long tzSec = 0;
            _get_timezone(&tzSec);
            double tzCentreLon = -(double)tzSec / 3600.0 * 15.0;
            double delta = cfg.siteLonDeg - tzCentreLon;
            while (delta >  180.0) delta -= 360.0;
            while (delta < -180.0) delta += 360.0;
            if (delta < 0) delta = -delta;
            if (delta > 20.0) {
                raduk::core::CoreLog("[RigConfig] WARNING: longitude %.2f is %.0f deg from the "
                       "timezone centre %.0f - the site or the clock is wrong\n",
                       cfg.siteLonDeg, delta, tzCentreLon);
            }
        }

        // Report coarsely. Full precision in a startup log ends up in
        // screenshots; one decimal is about 11 km, which names a town
        // rather than a house, and is plenty to confirm the right site.
        if (cfg.siteValid) {
            raduk::core::CoreLog("[RigConfig] site=%.1f%c %.1f%c (%s) elev=%.0fm\n",
                   cfg.siteLatDeg < 0 ? -cfg.siteLatDeg : cfg.siteLatDeg,
                   cfg.siteLatDeg < 0 ? 'S' : 'N',
                   cfg.siteLonDeg < 0 ? -cfg.siteLonDeg : cfg.siteLonDeg,
                   cfg.siteLonDeg < 0 ? 'W' : 'E',
                   cfg.siteSource.empty() ? "manual" : cfg.siteSource.c_str(),
                   cfg.siteElevationM);
        } else {
            raduk::core::CoreLog("[RigConfig] SITE NOT SET - alt/az tracking, the sky map and "
                   "the ADC model all need one. Set SiteLatDeg and SiteLonDeg "
                   "in %s\n", p.c_str());
        }
        raduk::core::CoreLog("[RigConfig] scale=%.3f\"/px guide=%.1f\"/s port=%s (%s)\n",
               cfg.plateScaleArcsecPx, cfg.guideRateArcsecPerSec,
               cfg.mountPort.empty() ? "auto" : cfg.mountPort.c_str(), p.c_str());
        return cfg;
    }
};

} // namespace raduk::core
