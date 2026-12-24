#pragma once
// ============================================================
// AutofocusRoutine.h — V-curve autofocus scan for RadukCapture
//
// Algorithm:
//   1. Sweep EAF across SCAN_RANGE steps in N_STEPS positions
//   2. At each position: settle + average FRAMES_PER_STEP sharpness
//   3. Fit a parabola (least-squares) to sharpness vs position
//   4. Drive to the fitted peak (maximum sharpness = minimum HFR)
//   5. Backlash compensation on final approach
//
// Thread model:
//   - Scan runs on a dedicated std::thread (never blocks main/UI)
//   - Sharpness samples are submitted by the render loop via
//     SubmitSharpness() — thread-safe, lock-free atomic
//   - Progress and state are exposed via atomic reads — no locks
//     needed for the main thread to poll status
//   - Cancellable at any point via Abort()
//
// Usage:
//   af.SetFocuser(&focuser);
//   af.SetOnComplete([](bool ok, int pos, float sharpness) { ... });
//   af.Start(currentPosition);   // returns immediately
//   // each render tick:
//   af.SubmitSharpness(lastAnalysis.sharpnessPct);
//   // check af.State() / af.StatusText() for UI display
// ============================================================

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <atomic>
#include <thread>
#include <functional>
#include <vector>
#include <string>
#include <cstdio>
#include <cstdarg>
#include <cmath>
#include <numeric>
#include <algorithm>
#include <chrono>

#include "DeviceFactory.h"
#include "FocusDirection.h"   // phase 139
#include "CoreLog.h"
#include "Timestamp.h"      // phase 161.1
#include "FocusCalibration.h"   // phase 161.3
#include "FocusTrim.h"          // 2026-12-06: RUNS trims, never sweeps
#include "FocusRefine.h"        // phase 198: REFINE, the keeper, the sweep guards
#include "FocusFineFit.h"       // 2026-12-13: batches, the asymmetric fit, the three-part error
#include "FocusApproach.h"       // phase 198.5: focus from far, on HFD, then REFINE

namespace raduk::core {

// ── Scan parameters ───────────────────────────────────────────
// These are tuned for the ZWO EAF + Celestron 8SE at f/10.
// One EAF step is about 4.06 um of focus at the 8SE's focal plane (the
// EAF turns the knob directly; FocusOptics.h derives it), so the critical
// focus zone (4.88 lambda N^2, 268 um at f/10) is about 66 steps. The
// coarse metric (1000/HFD) on Jupiter halves about 1,800 steps from focus,
// so a +/-3000-step sweep with 11 positions (600-step spacing) brackets
// it; the edge metric's curve is only one or two zones wide to half
// height, which is what the fine pass is for. (Until 2026-12-13 this said
// ~2,000 steps a mm and a focus zone of +/-500-1000 steps: wrong by about
// eight times for a direct-drive EAF; wiki/Autofocus.md.)

inline constexpr int MAX_EXTRA_SWEEPS = 2;

// Phase 161 (the owner, 2026-11-14: auto-exposure is part of autofocus,
// not only what runs before it). AE settles before the sweep on whatever
// focus the rig was left at. A defocused disc is spread out and dim, so
// that exposure can clip once the coarse sweep has gathered the light
// back up, and a clipped limb is exactly what the fine pass reads. So
// between the stages the routine goes to the coarse result, lets AE look
// again there, and holds it again for the fine pass. Both scores divide
// exposure out, so a change BETWEEN the stages costs nothing; a change
// inside one would bend its curve, and stays held. This is the longest
// the routine waits for AE to say it is done.
// UNVERIFIED(item 58): AE settles at the coarse focus inside this, on a planet at the gain the night needs
inline constexpr int AF_EXPOSURE_WINDOW_MS = 10000;

struct AutofocusParams {
    int   scanRange     = 6000;  // total steps to sweep (±3000 from start)
    int   nSteps        = 11;    // number of sample positions (odd preferred)
    int   framesPerStep = 8;     // frames to average sharpness at each position
    int   settleMs      = 600;   // ms to wait after EAF stops moving
    int   backlash      = 200;   // the knob's slack as MEASURED, in steps
                                 // (phase 139: from rig.ini or the EAF, see
                                 // ResolveBacklash in FocusDirection.h).
                                 // Since 161.2 used only for the coarse
                                 // result's half-backlash shift and the fine
                                 // span's floor.
    // Phase 161.2: how far a move goes PAST before it comes back the
    // final way. It has only to exceed the slack, whatever that is, and
    // costs only time; the backlash figure has to be right. One number
    // did both jobs, so an under-measured backlash also meant an
    // overshoot too short to take the slack up. 0: use `backlash`, as
    // before (see ResolveOvershoot in FocusDirection.h).
    int   overshoot     = 0;
    float minSharpness  = 2.0f;  // abort if peak never exceeds this (no star/planet)
    int   maxStepBound  = 600000;// clamp to EAF physical range
    int   minStepBound  = 0;

    // Phase 145. The final travel's direction (+1 outward, -1 inward,
    // rig.ini FocuserFinalDirection), and the fine pass: after the coarse
    // HFD sweep, `finePoints` positions across the coarse curve's width,
    // each approached the final way, scored on the edge metric from
    // `fineFrames` frames and kept at their `finePercentile`.
    int   finalDir       = 1;
    bool  fineStage      = true;   // rig.ini AutofocusFineStage
    int   finePoints     = 7;
    int   fineFrames     = 20;
    float finePercentile = 0.75f;
    int   fineOnlySpan   = 2400;   // a frame-filling target: no coarse curve

    // Phase 161: how long AE may take at the coarse result before the
    // fine pass (see AF_EXPOSURE_WINDOW_MS). 0: no window, AE held from
    // the first move to the last, as before. The app sets it; a test
    // that does not answer for AE leaves it 0.
    int   exposureWindowMs = 0;

    // 2026-12-06: RUNS' refocus is a trim (FocusTrim.h): one step each
    // side of where the focuser is, never further than the limit from the
    // RUNS baseline. Not rig.ini settings on purpose: the owner asked for
    // small and fixed.
    int   trimStep             = kTrimStepDefault;
    int   trimMaxFromBaseline  = kTrimMaxFromBaseline;

    // Phase 198.1: REFINE, autofocus for a planet that is already in
    // focus (core/FocusRefine.h). The zone is the critical focus zone in
    // steps (the app resolves it: calibration, rig.ini FocusZoneSteps, or
    // the mechanical estimate) and where that figure came from. One
    // correction moves at most refineCap steps.
    int         refineZoneSteps = 0;     // 0: the mechanical estimate at f/10
    std::string refineZoneSource;
    int         refineCap       = 100;
    int         refineEach      = 2;     // probes each side, one zone apart
    // 2026-12-13 (wiki/Autofocus.md, the Monte Carlo harness): REFINE with
    // three probes each side and the asymmetric Lorentzian (FocusFineFit.h)
    // in place of the weighted parabola through 1/score. Off by default
    // until a clear night compares the two (rig.ini AutofocusRefineFit).
    bool        refineAsymFit   = false;
    // Phase 198.6: when REFINE's probes show a steady slope and no peak,
    // or start far from tonight's baseline, it walks toward focus in
    // growing steps rather than refusing, at most this far from where it
    // began (rig.ini AutofocusWalkSteps; 0: never walk, refuse as before).
    // The focuser's bounds still apply.
    int         refineWalkSteps = 8000;

    // 2026-12-13: the fine pass's frames in batches spread over time
    // (FocusFineFit.h ScoreBatched): `fineBatches` batches of
    // fineFrames/fineBatches frames, `fineBatchGapMs` apart. 1: one burst,
    // as before. The app sets them from rig.ini (AutofocusFineBatches,
    // AutofocusFineBatchGapMs).
    int         fineBatches     = 1;
    int         fineBatchGapMs  = 250;
    // 2026-12-13: the same-sky A/B after every sweep, not only when the
    // result measured a tenth worse than the start (rig.ini
    // AutofocusVerifyAlways, off by default).
    bool        verifyAlways    = false;
    // The three-part error (FocusFineFit.h FocusUncertainty): how well the
    // focuser returns to a step (< 0: not measured), and what a step is
    // (0: the mechanical estimate, FocusOptics.h).
    double      mechRepeatSteps = -1.0;
    double      umPerStep       = 0.0;
    double      umPerStepRel    = 0.0;
    std::string umPerStepSource;

    // Phase 198.2: the in-run keeper (RUNS). The temperature model's slope
    // for the target (FocusTempModel.h), used only when it is confident.
    refine::KeeperConfig keeper;
};

// ── State machine ─────────────────────────────────────────────
enum class AFState {
    Idle,        // not running
    Scanning,    // sweeping through positions, collecting samples
    Moving,      // driving to the computed best position
    Complete,    // finished successfully
    Failed,      // aborted or no solution found
};

inline const char* AFStateName(AFState s) {
    switch (s) {
        case AFState::Idle:     return "IDLE";
        case AFState::Scanning: return "SCANNING";
        case AFState::Moving:   return "MOVING TO BEST";
        case AFState::Complete: return "COMPLETE";
        case AFState::Failed:   return "FAILED";
    }
    return "?";
}

// ── Sample collected at one scan position ─────────────────────
struct AFSample {
    int   position  = 0;
    float sharpness = 0.0f;
};

// ── Result ────────────────────────────────────────────────────
// Phase 155.4b: what one sweep measured, beyond its result, for the
// validation log (core/ValidationLog.h). Filled on the sweep's thread and
// read in the completion callback, which runs on that thread too. -1 or
// empty is "not measured on this sweep".
struct AFDiagnostics {
    int   coarsePeak = -1;          // the coarse (HFD) sweep's position
    int   finePeak = -1;            // the fine pass's fit, when it gave one
    bool  fineUsed = false;         // the final position came from the fine pass
    int   dirOutward = -1, dirInward = -1;   // each direction's peak (139.0)
    int   backlashThisSweep = -1;   // outward minus inward, on THIS sweep
    int   finePasses = 0;
    float fadeRatio = 0.0f;         // the last fine pass's centre-again ratio
    std::string fadeAction;         // "steady" | "corrected" | "gave up"
    std::string sweepVoid;          // 167.5: why the sweep was not trusted, empty if it was
    bool  skyChanged = false;       // 167.5: kept a fit after the sky changed; not a focus reference
    float sweepRatio = 1.0f;        // 167.5: the last coarse sweep's out/back median disagreement
    // Phase 174.0 (focus history): the last coarse sweep as data, each
    // position's score going out and coming back and the planet's peak
    // brightness there (a fade shows in the peak before the score), and
    // the same-sky A/B's readings when it ran.
    std::vector<int>   coarsePos;
    std::vector<float> coarseOut, coarseBack;
    std::vector<int>   coarsePeakOut, coarsePeakBack;
    bool  abRan = false;
    float abStartBefore = 0, abStartNow = 0, abFit = 0, abEdgeStart = 0, abEdgeFit = 0;
    std::string abVerdict;          // "kept fit" | "start stands" | "start stands (fade)"
    int   fadesCorrected = 0;       // fine passes this sweep that corrected for a fade
    // The last fine pass, in the order travelled: position, edge score,
    // and each point's frame-to-frame spread relative to its median.
    std::vector<int>   finePos;
    std::vector<float> fineScore;
    std::vector<float> fineSpread;
    // Phase 174.6: when the run began (wall clock, ms) and what kind it was,
    // for the focus history's run record.
    int64_t startedMs = 0;
    std::string runKind;
};

struct AFResult {
    bool  success      = false;
    int   bestPosition = 0;
    float bestSharpness = 0.0f;
    int   startPosition = 0;
    float improvement  = 0.0f;  // sharpness gain vs start position sharpness
    std::string message;
    // Phase 161.4: the fine pass's error bar in steps. 2026-12-14: a 68%
    // bar (one standard deviation, FocusFineFit.h point 5); errorSteps95
    // the 95% one. Negative: none, the position is a coarse one.
    float errorSteps   = -1.0f;
    float errorSteps95 = -1.0f;
    // 2026-12-13: the error in three parts (FocusFineFit.h): the fit's
    // 68% bar is errorSteps; these are the other two and
    // whether the fit passed its confidence gates.
    bool  fineConfident = false;
    float mechSteps     = -1.0f;   // the focuser's repeatability, < 0: not measured
    float umPerStep     = 0.0f;    // what a step is in the focal plane
    float umPerStepRel  = 0.0f;    // its relative 1 sigma, < 0: not known
    std::string uncertainty;       // the three parts, in words
};

// ─────────────────────────────────────────────────────────────
class AutofocusRoutine {
public:
    // 2026-12-23: probes whose best and worst differ by less than this
    // share of the best are flat, with tonight's baseline far.
    static constexpr double kFlatRelContrast = 0.10;
    AutofocusRoutine() = default;
    // Phase 59 (review G4, scoped): the scan thread was detached, so at
    // shutdown it could outlive RunApp() locals and invoke a destroyed
    // std::function / ControlPanel. The thread is now joinable and the
    // destructor waits for it (Abort makes the wait short).
    ~AutofocusRoutine() {
        Abort();
        if (m_thread.joinable()) m_thread.join();
    }

    AutofocusRoutine(const AutofocusRoutine&) = delete;
    AutofocusRoutine& operator=(const AutofocusRoutine&) = delete;

    // ── Setup ─────────────────────────────────────────────────
    void SetFocuser(EAFFocuser* f)       { m_focuser = f; }
    void SetParams(const AutofocusParams& p) { m_baseParams = p; m_params = p; }
    const AutofocusParams& Params() const { return m_baseParams; }   // phase 198.2: as set

    // Callback fires on completion from the scan thread.
    // Do NOT call Win32 UI functions from this callback —
    // it runs on the scan thread. Use PostMessage or atomics.
    void SetOnComplete(std::function<void(AFResult)> cb) {
        m_onComplete = cb;
    }

    // ── Control ───────────────────────────────────────────────
    // Start a scan from the given position.
    // Returns false if already running or no focuser set.
    // fineOnly (phase 145.3): the target fills the frame (the Moon), so
    // there is no disc for the coarse HFD sweep; the fine pass alone runs,
    // round the current position.
    // Phase 161.3: CALIBRATE FOCUS, from a position already in focus (run
    // autofocus first). Measures what a step does: how well a position
    // repeats, the knob's slack, and the growth of the half-flux diameter
    // with defocus on both sides. The focuser returns to where it began.
    // The result is Calibration(), valid once the completion has fired.
    bool StartCalibration(int currentPosition) {
        m_calibrate = true;
        const bool ok = Start(currentPosition, false);
        if (!ok) m_calibrate = false;
        return ok;
    }
    bool Calibrating() const { return m_runCalibration; }
    FocusCalibration Calibration() const {
        std::lock_guard<std::mutex> lk(m_calMutex);
        return m_cal;
    }

    // 2026-12-06: RUNS' refocus. A trim round the current position, held
    // within trimMaxFromBaseline of `baseline` (the focus the owner set
    // before pressing RUNS). Completes like a sweep: success with the
    // position it ended at (possibly where it began), or failure with the
    // focuser back where it began.
    bool StartTrim(int currentPosition, int baseline) {
        m_trimNext = true;
        m_trimBaseline = baseline;
        const bool ok = Start(currentPosition, false);
        if (!ok) m_trimNext = false;
        return ok;
    }
    bool Trimming() const { return m_runTrim && IsRunning(); }

    // 2026-12-23 (the owner, of the AUTO FOCUS button: "its main purpose
    // should be to fine-tune an already focused image"): REFINE narrowed
    // to a fine-tune. Probes one zone each side, a correction of at most
    // one zone, never a walk or a widened search toward tonight's
    // baseline. Exposure is whatever the camera has (the owner's).
    bool StartFineTune(int currentPosition) {
        m_refineNext = true;
        m_fineTuneNext = true;
        const bool ok = Start(currentPosition, false);
        if (!ok) { m_refineNext = false; m_fineTuneNext = false; }
        return ok;
    }
    bool FineTuning() const { return m_runFineTune && IsRunning(); }

    // Phase 198.1: REFINE from where the focuser is. Exposure was set for
    // the focused planet before this (inside the target's range) and is
    // held while it runs. Completes like a sweep.
    bool StartRefine(int currentPosition) {
        m_refineNext = true;
        const bool ok = Start(currentPosition, false);
        if (!ok) m_refineNext = false;
        return ok;
    }
    bool Refining() const { return m_runRefine && IsRunning(); }

    // Phase 198.6: where tonight's history says focus should be for this
    // target (core/FocusExpect.h), for the next REFINE only. The app sets
    // it just before StartRefine; REFINE reads it once and forgets it.
    struct RefineBaseline {
        bool ok = false; int pos = 0; double sigma = 0.0; std::string source, why;
    };
    void SetRefineBaseline(const RefineBaseline& b) { std::lock_guard<std::mutex> lk(m_baseMx); m_refineBaselineNext = b; }

    // Phase 198.5 (MVP2): focus a planet from far out. Walks on the
    // disc's half-flux diameter until it has the minimum pinned to about
    // a zone (core/FocusApproach.h), reaches it the final way, then runs
    // REFINE from there. Exposure is held, as for REFINE: the caller sets
    // the target's focus exposure first. On a refusal the focuser goes
    // back to where it began. Completes like a sweep; the result's
    // startPosition is where the approach began.
    bool StartApproach(int currentPosition) {
        m_approachNext = true;
        const bool ok = Start(currentPosition, false);
        if (!ok) m_approachNext = false;
        return ok;
    }
    bool Approaching() const { return m_runApproach && IsRunning(); }

    // Phase 198.2: RUNS' in-run focus keeper, between runs. `baseline` is
    // the RUNS baseline's focus position; a new one starts a new sequence
    // (the keeper's first look then records the picture to keep).
    bool StartKeep(int currentPosition, int baseline) {
        m_keepNext = true;
        m_keepBaselinePosNext = baseline;
        const bool ok = Start(currentPosition, false);
        if (!ok) m_keepNext = false;
        return ok;
    }
    // The keeper's last decision, for telemetry (198.3).
    struct KeepRec {
        bool ran = false; double tSec = 0; int pos = 0, baselinePos = 0; double tempC = NAN;
        double predicted = 0, applied = 0, variance = 0;
        double scoreRatio = NAN, peakRatio = NAN, noise = NAN; int zone = 0;
        std::string kind, why;
    };
    const KeepRec& LastKeep() const { return m_keepRec; }
    // The last REFINE's per-point figures, for telemetry (198.3); read in
    // the completion callback, on the routine's thread.
    struct RefinePointRec {
        int pos = 0, dir = 0; double score = 0, spread = 0, snr = 0, weight = 0;
        int frames = 0, dropped = 0; double peak = 0; bool kept = false; std::string why;
    };
    struct RefineRec {
        bool ran = false; int start = 0, end = 0; int zone = 0; std::string zoneSource;
        double baseScore = 0, basePeak = 0; double fitPos = NAN, fitSigma = NAN;
        std::string decision, why; std::vector<RefinePointRec> points;
        // Phase 198.6: the walk toward focus, when it ran, and tonight's baseline.
        bool walked = false; int walkDir = 0; int walkPoints = 0; std::string walkWhy;
        bool baseOk = false; int basePos = 0; double baseSigma = NAN; std::string baseSource;
    };
    const RefineRec& LastRefine() const { return m_refineRec; }
    // The last approach's figures, for telemetry (198.5); read in the
    // completion callback. When it handed over, LastRefine() is the REFINE
    // that followed (its start is the handover).
    struct ApproachPointRec {
        int pos = 0, dir = 0, pass = 0; bool ok = false; double hfd = 0, sigma = 0, peak = -1;
        int frames = 0, asked = 0; std::string why;
    };
    struct ApproachRec {
        bool ran = false; int start = 0, handover = 0, zone = 0; std::string zoneSource;
        double fitPos = NAN, fitSigma = NAN, predictedHfd = NAN, measuredHfd = NAN;
        int passes = 0, finePasses = 0;
        std::string decision, why; std::vector<ApproachPointRec> points;
    };
    const ApproachRec& LastApproach() const { return m_approachRec; }

    bool Start(int currentPosition, bool fineOnly = false) {
        if (m_state.load() == AFState::Scanning ||
            m_state.load() == AFState::Moving)
            return false;
        if (!m_focuser || !m_focuser->IsOpen())
            return false;
        // Phase 157.0e: no sweep from a number in doubt (AutofocusController
        // says why; this is the backstop for any other caller).
        if (!m_focuser->PositionTrusted()) {
            SetStatus(("Autofocus refused: " + m_focuser->TrustProblem()).c_str());
            return false;
        }

        m_abortFlag.store(false);
        m_fineRegionHfd.store(0.0f);
        m_fineError = -1.0f; m_fineError95 = -1.0f;
        m_fineConfident = false;
        m_runCalibration = m_calibrate;   // 161.3: this run's kind
        m_calibrate = false;
        m_runTrim = m_trimNext;            // 2026-12-06
        m_trimNext = false;
        m_runRefine = m_refineNext;        // phase 198.1
        m_refineNext = false;
        m_runFineTune = m_fineTuneNext;    // 2026-12-23
        m_fineTuneNext = false;
        m_runKeep = m_keepNext;            // phase 198.2
        m_keepNext = false;
        m_runApproach = m_approachNext;    // phase 198.5
        m_approachNext = false;
        m_approachFrom = -1;
        m_stopGen = m_focuser->StopGeneration();   // 161.0b: this run's
        m_aeWindow.store(false);
        m_aeSettled.store(false);
        m_moveError.clear();
        // Phase 161.0a: the sweep stays inside the focuser's own range and
        // within the travel guard of where it started, whatever it finds.
        m_params = m_baseParams;
        {
            const int top = m_focuser->GetMaxPosition();
            if (top > 0 && m_params.maxStepBound > top) m_params.maxStepBound = top;
            const int guard = m_focuser->MaxTravel();
            if (guard > 0) {
                m_params.minStepBound = (std::max)(m_params.minStepBound, currentPosition - guard);
                m_params.maxStepBound = (std::min)(m_params.maxStepBound, currentPosition + guard);
            }
        }
        m_fineOnly = fineOnly;
        m_fastNeeded.store(0);
        m_startPosition = currentPosition;
        m_samples.clear();
        m_pendingSharpness.store(-1.0f);
        DisarmSamples();
        ClearSamples();
        m_staleDropped.store(0);
        SetStatus("Autofocus starting...");

        // Reap the previous (finished) scan thread before starting a new one
        if (m_thread.joinable()) m_thread.join();
        m_diag = AFDiagnostics{};   // 155.4b: this sweep's figures only, once the last thread is gone
        m_diag.startedMs = (int64_t)std::chrono::duration_cast<std::chrono::milliseconds>(
                               std::chrono::system_clock::now().time_since_epoch()).count();
        m_diag.runKind = m_runCalibration ? "calibrate" : m_runKeep ? "keep" : m_runApproach ? "approach"
                       : m_runRefine ? "refine"
                       : m_runTrim ? "trim" : fineOnly ? "fine only" : "sweep";
        m_refineRec = RefineRec{};  // 198.3: likewise, so telemetry never repeats an old run's points
        m_keepRec = KeepRec{};
        m_approachRec = ApproachRec{};
        // Phase 161.1: running from this instant, not from whenever the
        // thread gets to say so. In that gap IsRunning() was false with a
        // sweep on its way: a second Start() would have joined a live
        // thread and held the caller for the whole sweep.
        m_state.store(AFState::Scanning);
        m_thread = std::thread(&AutofocusRoutine::ScanThread, this);
        return true;
    }

    // Abort the running scan — returns immediately (does not join).
    // Focuser is stopped; the thread sees the flag and exits, and is
    // reaped by the next Start() or the destructor.
    void Abort() {
        m_abortFlag.store(true);
        if (m_focuser && m_focuser->IsOpen())
            m_focuser->Stop();
    }

    // ── Diagnostic sink ──────────────────────────────────────
    // The per-step V-curve used to go only to printf, which this app sends
    // to an AllocConsole window — so the one piece of data needed to tell a
    // good focus run from a bad one vanished when the console closed, and
    // could not be read back from any log. Point this at main.cpp's Log()
    // and the whole curve lands in raduk_log.txt.
    void SetLogger(std::function<void(const char*)> f) {
        m_logSink = std::move(f);
    }

    // ── Sharpness feed (called from render loop, main thread) ─
    // Submit the latest sharpness score for the current position.
    // The scan thread accumulates these while at each step.
    // centroidValid/centroidPeak are diagnostic only: the sharpness crop
    // follows the centroid, so a step where the centroid kept dropping out
    // measured something other than focus.
    // Phase 161.1, frameTimeUs: when the frame behind this score was
    // taken (0: not known, as in a test). The analyser runs about twice a
    // second, so a result arriving just after a window opens was measured
    // on a frame from up to half a second earlier, while the mirror was
    // still settling. A score from a frame taken before the window opened
    // is left out.
    void SubmitSharpness(float sharpness, bool centroidValid = true,
                         int centroidPeak = -1, uint64_t frameTimeUs = 0) {
        // Gate on m_samplesNeeded, not on state == Scanning. The final
        // verification after the move runs in state Moving (set before it),
        // so a Scanning-only gate collected NOTHING there: finalSharp was
        // always 0.0 and the reported "improvement" was always about -100%.
        // m_samplesNeeded is the real signal — it is non-zero only inside a
        // collection window — so the state test was both redundant during
        // the sweep and wrong afterwards.
        AFState st = m_state.load();
        if (st != AFState::Scanning && st != AFState::Moving) return;
        int needed = m_samplesNeeded.load();
        if (needed <= 0) return;
        if (frameTimeUs != 0 && frameTimeUs < m_notBeforeUs.load()) {
            m_staleDropped.fetch_add(1);
            return;
        }
        // Accumulate in a small local buffer
        m_sharpnessMutex.lock();
        m_sharpnessSamples.push_back(sharpness);
        m_centValidSamples.push_back(centroidValid ? 1 : 0);
        m_centPeakSamples.push_back(centroidPeak);
        m_sharpnessMutex.unlock();
    }

    // ── Phase 145.2: the fine pass's scores ───────────────────
    // The render loop asks WantsFastScores() and, while it is true, scores
    // the newest frame on the edge metric (FocusMetric.h) up to 30 times a
    // second and submits each here. Only inside a collection window.
    bool WantsFastScores() const { return m_fastNeeded.load() > 0; }
    // Phase 198.1: peak, the planet's brightest level (0-255) on the
    // analysis nearest that frame, for REFINE's validity band; -1 unknown.
    void SubmitFastScore(float score, uint64_t frameTimeUs = 0, int peak = -1) {
        if (m_fastNeeded.load() <= 0) return;
        if (frameTimeUs != 0 && frameTimeUs < m_fastNotBeforeUs.load()) {
            m_staleDropped.fetch_add(1);
            return;
        }
        std::lock_guard<std::mutex> lk(m_fastMutex);
        m_fastScores.push_back(score);
        if (peak >= 0) m_fastPeaks.push_back(peak);
    }
    bool FineOnly() const { return m_fineOnly; }
    // Phase 161.5b: the target's half-flux diameter IN FOCUS, from the
    // coarse sweep's best point, for sizing the fine pass's region. 0: not
    // known (the fine pass alone, on a target that fills the frame).
    float FineRegionHfdPx() const { return m_fineRegionHfd.load(); }
    // Phase 161.1: scores left out because their frame predated the window.
    int  StaleDropped() const { return m_staleDropped.load(); }

    // ── Phase 161: AE between the stages ──────────────────────
    // True while the routine is parked at the coarse result waiting for
    // auto-exposure. The loop that ticks AE releases its hold for as long
    // as this is true, and calls ExposureSettled() when AE has looked and
    // has nothing to change (or cannot act at all).
    bool WantsExposure() const { return m_aeWindow.load(); }
    void ExposureSettled() { if (m_aeWindow.load()) m_aeSettled.store(true); }

    // ── State queries (main thread safe — atomics only) ───────
    AFState     State()      const { return m_state.load(); }
    bool        IsRunning()  const {
        auto s = m_state.load();
        return s == AFState::Scanning || s == AFState::Moving;
    }
    int         CurrentStep()  const { return m_currentStep.load(); }
    int         TotalSteps()   const { return 2 * m_params.nSteps; }   // out and back
    int         BestPosition() const { return m_bestPosition.load(); }
    // Phase 139.0: the last sweep's outward minus inward peak, -1 if none.
    int         MeasuredBacklash() const { return m_measuredBacklash.load(); }
    // Phase 155.4: the backlash this sweep used, for the validation log.
    // Read it from the completion callback, which runs on the sweep's thread.
    int         BacklashInUse() const { return m_params.backlash; }
    // Phase 174.6: the settings this run used (after Start's bounds), for its record.
    const AutofocusParams& RunParams() const { return m_params; }
    int         OvershootInUse() const { return Over(); }
    // Phase 155.4b: this sweep's own figures. Read from the completion
    // callback (the sweep's thread); a new Start() clears them.
    const AFDiagnostics& Diagnostics() const { return m_diag; }
    float       BestSharpness()const { return m_bestSharpness.load(); }

    // Status text — safe to read from any thread (atomic string via index trick)
    std::string StatusText() const {
        std::lock_guard<std::mutex> lk(m_statusMutex);
        return m_statusText;
    }

    // Collected samples — valid after Complete/Failed
    const std::vector<AFSample>& Samples() const { return m_samples; }

private:
    // ── Scan thread ───────────────────────────────────────────
    void ScanThread() {
        m_state.store(AFState::Scanning);
        m_notBracketed = false;
        if (m_runCalibration) { RunCalibration(); return; }
        if (m_runTrim) { RunTrim(); return; }
        if (m_runApproach) { RunApproach(); return; }
        if (m_runRefine) { if (m_runFineTune) RunFineTune(); else RunRefine(); return; }
        if (m_runKeep) { RunKeep(); return; }
        if (m_fineOnly) { RunFineOnly(); return; }

        // Build list of positions to sample
        int half = m_params.scanRange / 2;
        int startPos = m_startPosition - half;
        int endPos   = m_startPosition + half;

        // Clamp to EAF bounds
        if (startPos < m_params.minStepBound) startPos = m_params.minStepBound;
        if (endPos   > m_params.maxStepBound) endPos   = m_params.maxStepBound;

        int range = endPos - startPos;
        int n     = m_params.nSteps;

        Emit("[AF] Scan: %d → %d  (%d steps, %d positions)\n",
               startPos, endPos, range, n);
        SetStatus("Scanning...");

        // Record sharpness at start position for improvement calculation
        float startSharpness = 0.0f;
        {
            // Take a quick 3-frame sample at current position before moving.
            //
            // Clear BEFORE arming m_samplesNeeded, never after. That
            // counter is the gate SubmitSharpness checks before taking
            // the mutex and pushing, and SubmitSharpness runs on the
            // render thread. Arming first opened the gate while these
            // three clears were still running unlocked, so a push_back
            // could reallocate underneath a clear() - a data race on
            // the vector's internal pointers. The two other collection
            // points below already order it this way.
            ArmSamples(3);
            WaitForSamples(3, 6000);   // 3 fresh analyses at ~2Hz = ~1.5s
            m_sharpnessMutex.lock();
            if (!m_sharpnessSamples.empty()) {
                float sum = 0;
                for (float s : m_sharpnessSamples) sum += s;
                startSharpness = sum / m_sharpnessSamples.size();
            }
            m_sharpnessMutex.unlock();
            DisarmSamples();
        }

        // ── Sweep ─────────────────────────────────────────────
        // 2026-11-07, Saturn: five of eight runs ended "not bracketed"
        // and then drove the focuser to the END of the sweep anyway,
        // away from focus. When the best point is at an end, focus lies
        // beyond it, so the sweep is run again centred there, up to
        // MAX_EXTRA_SWEEPS times, before a position is chosen.
        int bestPos = -1;
        double crossV = NAN;      // 198.4: the HFD^2 cross-check's focus, NaN if none
        int    spacing = 0;       // 198.4: the last pass's sample spacing
        for (int pass = 0; ; ++pass) {
        m_samples.clear();
        if (pass > 0) {
            Emit("[AF] Sweep %d: %d -> %d\n", pass + 1, startPos, endPos);
        }
        // Each position is visited twice, out (rising numbers) and back,
        // and the two are averaged (2026-11-08, F9): a target fading
        // through the sweep lowers the early-out and late-back visits
        // alike and cancels. The knob's slack puts the two visits to one
        // step number a backlash apart in focus, so the average peaks at
        // the MIRROR's focus, half a backlash below the step an outward
        // final approach must land on (tests/af_direction_fit.cpp). So
        // the fitted position is shifted up by half the backlash in use
        // (phase 139.1). 139.1 first fitted the outward curve alone; that
        // gave up F9's cancellation, and on CI's slower runner a fading
        // target took it 563 steps off focus (autofocus_saturn case 3).
        // The outward and inward fits are still logged, and their
        // difference is the backlash measured on the sky.
        std::vector<float> outScore((size_t)n, 0.0f), backScore((size_t)n, 0.0f);
        std::vector<int>   posAt((size_t)n, 0);
        std::vector<int>   peakOut((size_t)n, -1), peakBack((size_t)n, -1);   // 174.0
        for (int v = 0; v < 2 * n; v++) {
            const int i = (v < n) ? v : (2 * n - 1 - v);
            if (m_abortFlag.load()) {
                Finish(false, m_startPosition, 0.0f, startSharpness,
                       "Aborted by user");
                return;
            }

            int pos = startPos + (int)((float)i / (n - 1) * range);
            m_currentStep.store(v + 1);

            char buf[64];
            sprintf_s(buf, "Scanning %d/%d  pos=%d", v + 1, 2 * n, pos);
            SetStatus(buf);

            // One leg: the sweep measures both directions on purpose. But
            // the outward pass's first point is approached from below, so
            // the slack is already taken up outward when the pass starts:
            // reached moving inward (from a start above the sweep), it sat
            // half a backlash high, the first two points were that much
            // closer at the mirror than in steps, and seeing noise made a
            // false peak between them (tests/autofocus_saturn.cpp, case 4).
            if (v == 0 && Over() > 0) {
                const int below = (std::max)(m_params.minStepBound, pos - Over());
                if (!GoDirect(below)) {
                    Finish(false, m_startPosition, 0.0f, startSharpness, MoveFailure());
                    return;
                }
            }
            // Phase 161.0a: accepted, finished, and where it was sent, or
            // the sweep ends here with the motor stopped.
            if (!GoDirect(pos)) {
                Finish(false, m_startPosition, 0.0f, startSharpness, MoveFailure());
                return;
            }

            if (m_abortFlag.load()) {
                Finish(false, m_startPosition, 0.0f, startSharpness,
                       "Aborted by user");
                return;
            }

            // Settle
            Sleep(m_params.settleMs);

            // Collect sharpness samples
            int fp = (std::max)(2, (m_params.framesPerStep + 1) / 2);   // per visit
            ArmSamples(fp);

            // Timeout budget: samples now arrive only on a FRESH analyzer
            // result (~2Hz), not on every render tick, so framesPerStep=8
            // needs ~4s here rather than ~130ms. 5000ms left no headroom and
            // would quietly truncate the average back to a couple of frames —
            // the very thing the freshness gate exists to prevent.
            if (!WaitForSamples(fp, 12000)) {
                Emit("[AF] Sample timeout at pos %d — averaging fewer than "
                       "%d frames, V-curve point is noisier than intended\n",
                       pos, fp);
            }
            DisarmSamples();

            // Compute mean sharpness at this position
            float meanSharp = 0.0f;
            int   nSamples = 0, nDistinct = 0;
            int   nCentOk = 0, peakMin = 999, peakMax = -1;
            {
                m_sharpnessMutex.lock();
                if (!m_sharpnessSamples.empty()) {
                    float sum = 0;
                    for (float s : m_sharpnessSamples) sum += s;
                    meanSharp = sum / m_sharpnessSamples.size();
                    // DIAGNOSTIC: framesPerStep promises an average over N
                    // INDEPENDENT frames. It used to be fed on every render
                    // tick (~60Hz) with whatever lastAnalysis held, while the
                    // analyzer produces results far slower, so 8 "samples"
                    // were 8 copies of one measurement and every V-curve
                    // point carried full single-frame seeing noise. The feed
                    // in main.cpp is now gated on freshAnalysis, so distinct
                    // should equal samples; if distinct << samples that
                    // regression is back, and this line is how you see it.
                    std::vector<float> uniq = m_sharpnessSamples;
                    std::sort(uniq.begin(), uniq.end());
                    uniq.erase(std::unique(uniq.begin(), uniq.end()),
                               uniq.end());
                    nSamples  = (int)m_sharpnessSamples.size();
                    nDistinct = (int)uniq.size();
                    // The sharpness crop FOLLOWS the centroid, so a step
                    // where the centroid kept dropping out did not measure
                    // focus at all - it measured whether the crop happened
                    // to be on the planet. Defocus lowers the frame peak,
                    // which is exactly what makes the centroid fail, so
                    // the ends of a sweep are the least trustworthy points.
                    for (char c : m_centValidSamples) if (c) nCentOk++;
                    for (int pk : m_centPeakSamples) {
                        if (pk < 0) continue;
                        if (pk < peakMin) peakMin = pk;
                        if (pk > peakMax) peakMax = pk;
                    }
                }
                m_sharpnessMutex.unlock();
            }

            posAt[(size_t)i] = pos;
            if (nSamples > 0) (v < n ? outScore : backScore)[(size_t)i] = meanSharp;
            (v < n ? peakOut : peakBack)[(size_t)i] = peakMax;   // 174.0
            Emit("[AF] Step %d/%d (%s)  pos=%d  sharp=%.1f%%  (%d samples, "
                 "%d distinct, centroid %d/%d ok, peak %d-%d)\n",
                 v + 1, 2 * n, v < n ? "out" : "back", pos, meanSharp, nSamples, nDistinct,
                 nCentOk, nSamples, peakMax < 0 ? -1 : peakMin, peakMax);
        }
        for (int i = 0; i < n; i++) {
            const float a = outScore[(size_t)i], b = backScore[(size_t)i];
            const int k = (a > 0.0f) + (b > 0.0f);
            // Phase 161.4: a position where nothing was measured is left
            // out, not scored as 0. A zero beside the peak made a steep
            // false shoulder that the three-point fit took for curvature.
            if (k == 0) {
                Emit("[AF] pos=%d: nothing measured on either visit, left out of the fit\n", posAt[(size_t)i]);
                continue;
            }
            m_samples.push_back({posAt[(size_t)i], ((a > 0 ? a : 0) + (b > 0 ? b : 0)) / k});
        }
        // Phase 198.4: a point over three times both neighbours and the
        // sweep's median is a spike, not focus (2026-12-05 23:36: 98%
        // among 3.5-7% won the fit and moved Saturn 1,299 steps out).
        if (m_samples.size() >= 3) {
            std::vector<double> sv;
            for (const auto& smp : m_samples) sv.push_back(smp.sharpness);
            const std::vector<bool> keep = refine::DropSpikePoints(sv);
            std::vector<AFSample> kept;
            for (size_t k = 0; k < m_samples.size(); ++k) {
                if (keep[k]) { kept.push_back(m_samples[k]); continue; }
                Emit("[AF] pos=%d scored %.2f, over 3x both neighbours and the sweep's median: "
                     "a spike, left out of the fit\n", m_samples[k].position, m_samples[k].sharpness);
            }
            m_samples.swap(kept);
        }
        if (n > 1) spacing = range / (n - 1);
        if (m_samples.size() < 3) {
            if (!GoOneSided(m_startPosition)) {
                Finish(false, m_startPosition, 0.0f, startSharpness, MoveFailure());
                return;
            }
            Finish(false, m_startPosition, 0.0f, startSharpness,
                   "the target could not be measured at enough positions - left at the start; "
                   "check it is in the frame");
            return;
        }
        {
            std::string line = "[AF] Out-and-back means:";
            char b[48];
            for (const auto& smp : m_samples) {
                sprintf_s(b, " %d=%.2f", smp.position, smp.sharpness);
                line += b;
            }
            line += "\n";
            Emit("%s", line.c_str());
        }
        // Phase 139.0: each direction alone, and the average F9 used.
        {
            const DirectionFit df = FitDirections(posAt, outScore, backScore);
            auto P = [](const CurvePeak& c) { return c.ok ? (int)std::lround(c.pos) : -1; };
            Emit("[AF] Direction fits: outward=%d inward=%d averaged=%d (-1: no peak)\n",
                 P(df.out), P(df.back), P(df.mean));
            m_diag.dirOutward = P(df.out);
            m_diag.dirInward = P(df.back);
            if (df.haveBacklash) {
                m_measuredBacklash.store((int)std::lround(df.backlash));
                m_diag.backlashThisSweep = (int)std::lround(df.backlash);
                Emit("[AF] Backlash measured on this sweep: %d steps (outward peak minus "
                     "inward); in use: %d. Set FocuserBacklashSteps in rig.ini once "
                     "several sweeps agree.\n", (int)std::lround(df.backlash), m_params.backlash);
            }
        }

        // Phase 167.5 (2026-11-22, 23:10): the sweep's own figures. Alone
        // they decide nothing: as rules they failed good sweeps in CI (a
        // planet's coarse score is flat near focus, app_headless 3%; a large
        // backlash makes the passes differ 2x, af_overshoot). The A/B below
        // uses the disagreement only when the start has also faded under half
        // (SweepSpoiledByFade).
        {
            const SweepJudgement sj = JudgeSweep(outScore, backScore);
            m_diag.sweepRatio = sj.medianRatio;
            m_diag.coarsePos = posAt;            // 174.0: the last coarse pass, as data
            m_diag.coarseOut = outScore;
            m_diag.coarseBack = backScore;
            m_diag.coarsePeakOut = peakOut;
            m_diag.coarsePeakBack = peakBack;
            Emit("[AF] Sweep check (used only with a faded start): out/back median ratio %.2f, spread %.0f%%%s%s\n",
                 sj.medianRatio, 100.0f * sj.spread, sj.usable ? "" : " - would flag: ",
                 sj.usable ? "" : sj.why.c_str());
        }

        // ── Fit parabola to find best position ────────────────
        // Local fit around the peak first; the global least-squares fit is
        // the fallback, since the tails of a defocus curve bias it.
        bestPos = FitPeakWindow();
        // Phase 161.4, a second opinion, logged and not yet acted on: the
        // vertex of a parabola through HFD SQUARED over every point. The
        // score is 1000/HFD, whose peak three points fit with a bias of
        // up to about a fifth of the spacing when focus lies between two
        // of them; HFD squared is close to a true parabola in defocus.
        {
            std::vector<double> qx, qy;
            const double x0 = m_samples[m_samples.size() / 2].position;
            for (const auto& smp : m_samples)
                if (smp.sharpness > 0.0f) {
                    const double h = 1000.0 / smp.sharpness;
                    qx.push_back(smp.position - x0); qy.push_back(h * h);
                }
            double A = 0, B = 0, C = 0;
            if (qx.size() >= 4 && FitParabola(qx, qy, A, B, C) && A > 0.0) {
                const double v = x0 - B / (2.0 * A);
                crossV = v;
                Emit("[AF] Coarse cross-check: HFD^2 over all %d points puts focus at %.0f; the "
                     "peak-window fit says %d (%+.0f)\n", (int)qx.size(), v, bestPos,
                     bestPos >= 0 ? bestPos - v : 0.0);
            }
        }
        if (m_notBracketed && pass < MAX_EXTRA_SWEEPS) {
            int pk = 0;
            for (int k = 1; k < (int)m_samples.size(); k++)
                if (m_samples[k].sharpness > m_samples[pk].sharpness) pk = k;
            const int center = m_samples[pk].position;
            startPos = center - half;
            endPos   = center + half;
            if (startPos < m_params.minStepBound) startPos = m_params.minStepBound;
            if (endPos   > m_params.maxStepBound) endPos   = m_params.maxStepBound;
            range = endPos - startPos;
            Emit("[AF] Best point at the end of the sweep (pos=%d): sweeping again "
                 "centred there\n", center);
            m_notBracketed = false;
            continue;
        }
        if (bestPos < 0 && m_notBracketed) {
            // Still at an end after the extra sweeps: do not drive to the
            // edge of a range that never contained focus.
            if (!GoOneSided(m_startPosition)) {
                Finish(false, m_startPosition, 0.0f, startSharpness, MoveFailure());
                return;
            }
            Finish(false, m_startPosition, 0.0f, startSharpness,
                   "focus never bracketed after extra sweeps - left at the start; "
                   "check the target is in the frame");
            return;
        }
        break;
        }
        if (bestPos < 0) bestPos = FindBestPosition();
        if (bestPos < 0) {
            // Fallback: use the position with maximum raw sharpness
            bestPos = m_samples[0].position;
            float bestS = m_samples[0].sharpness;
            for (auto& s : m_samples) {
                if (s.sharpness > bestS) { bestS = s.sharpness; bestPos = s.position; }
            }
        }
        // Phase 198.4: two opinions that disagree are no result. Before,
        // the disagreement was logged and the fit moved focus anyway.
        {
            std::string why;
            if (!refine::CoarseAgree(bestPos, crossV, spacing, &why)) {
                Emit("[AF] Not moving: %s\n", why.c_str());
                if (!GoOneSided(m_startPosition)) {
                    Finish(false, m_startPosition, 0.0f, startSharpness, MoveFailure());
                    return;
                }
                Finish(false, m_startPosition, 0.0f, startSharpness,
                       ("not moving: " + why + " - left at the start").c_str());
                return;
            }
        }
        // Phase 139.1: from the mirror's focus to the step a final-way
        // approach lands it there (see the sweep above). Phase 145.4: the
        // final way is outward (+) or inward (-), so the shift follows it.
        const int dir = m_params.finalDir < 0 ? -1 : 1;
        if (m_params.backlash > 0) {
            int shifted = bestPos + dir * m_params.backlash / 2;
            shifted = (std::max)(m_params.minStepBound, (std::min)(m_params.maxStepBound, shifted));
            Emit("[AF] Averaged peak %d is the mirror's focus; %+d (half the backlash in use) "
                 "for the %s approach -> %d\n", bestPos, shifted - bestPos,
                 dir > 0 ? "outward" : "inward", shifted);
            bestPos = shifted;
        }

        // Validate — best must exceed minimum sharpness threshold
        float peakSharp = 0.0f;
        for (auto& s : m_samples) peakSharp = (s.sharpness > peakSharp) ? s.sharpness : peakSharp;

        if (peakSharp < m_params.minSharpness) {
            Finish(false, m_startPosition, peakSharp, startSharpness,
                   "No usable star/planet — sharpness too low");
            return;
        }

        // ── Phase 145.3: the fine pass ─────────────────────────
        // The coarse sweep's HFD finds focus to within its flat bottom; the
        // edge metric, many frames a point, every point approached the
        // final way, narrows it. Any failure keeps the coarse result.
        bool fineUsed = false;   // the final position came from the fine pass
        if (m_params.fineStage) {
            m_fineRegionHfd.store(peakSharp > 0.0f ? 1000.0f / peakSharp : 0.0f);   // 161.5b
            std::vector<int> cp;
            std::vector<float> cs;
            for (const auto& smp : m_samples) { cp.push_back(smp.position); cs.push_back(smp.sharpness); }
            // 2026-12-13: and no wider than 8 focus zones (FocusFineFit.h):
            // the edge metric's curve is one to two zones wide to half height.
            const int span0 = FineSpanFrom(cp, cs, m_params.backlash);
            const int span = CapFineSpanToZone(span0, m_params.refineZoneSteps);
            if (span != span0)
                Emit("[AF] Fine span %d steps from the coarse curve, held to %d (%d to %d focus zones of %d)\n",
                     span0, span, (int)kFineMinZones, (int)kFineMaxZones, m_params.refineZoneSteps);
            // A flat-topped coarse curve (a big disc) can put its peak a
            // coarse step from focus, at the fine span's edge: one more
            // fine pass, centred on that end, as the coarse sweep does.
            // Phase 161: AE looks again at the coarse focus, where the
            // light is gathered up, before the fine pass reads the edges.
            if (!SettleExposure(bestPos)) {
                Finish(false, m_startPosition, 0.0f, startSharpness, MoveFailure());
                return;
            }
            m_diag.coarsePeak = bestPos;   // 155.4b
            int endBest = -1;
            int fine = FineSweep(bestPos, span, nullptr, &endBest);
            if (fine < 0 && endBest >= 0 && !m_abortFlag.load()) {
                Emit("[AF] Fine pass again, centred on %d\n", endBest);
                fine = FineSweep(endBest, span, nullptr, nullptr);
            }
            if (m_abortFlag.load() || MoveFailed()) {
                Finish(false, m_startPosition, 0.0f, startSharpness, MoveFailure());
                return;
            }
            if (fine >= 0) {
                m_diag.finePeak = fine;
                m_diag.fineUsed = true;
                Emit("[AF] Fine pass: %d (coarse %d, %+d)\n", fine, bestPos, fine - bestPos);
                bestPos = fine;
                fineUsed = true;
            } else if (!KeepCoarseWithoutFine(m_diag.dirOutward, m_diag.dirInward)) {
                // 2026-11-28: no fine result, and only one pass of the coarse
                // sweep saw a peak. Nothing has confirmed focus: fail and go
                // back, rather than keep a one-sided peak and call it SUCCESS.
                Emit("[AF] Fine pass gave no result and the coarse peak was seen on one pass only "
                     "(outward %d, inward %d): focus not found, returning to start\n",
                     m_diag.dirOutward, m_diag.dirInward);
                SetStatus("Focus not found - returning to start");
                if (!GoOneSided(m_startPosition)) {
                    Finish(false, m_startPosition, 0.0f, startSharpness, MoveFailure());
                    return;
                }
                m_bestPosition.store(m_startPosition);
                m_bestSharpness.store(startSharpness);
                Finish(false, m_startPosition, startSharpness, startSharpness,
                       "Focus not found: only one pass of the sweep saw a peak and the fine pass "
                       "could not confirm it. Back at the start; focus by hand, or sweep from closer to focus");
                return;
            } else {
                Emit("[AF] Fine pass gave no result; keeping the coarse %d (both passes saw it)\n", bestPos);
                m_fineError = -1.0f; m_fineError95 = -1.0f;
                m_fineConfident = false;
            }
        }

        // ── Drive to best position ────────────────────────────
        m_state.store(AFState::Moving);
        SetStatus("Moving to best focus...");

        // Overshoot by backlash, then approach the final way
        // (always approach in the same direction for repeatability)
        int finalPos = bestPos;
        if (Over() > 0) {
            // Go past by the backlash on the far side, come back
            int approachFrom = finalPos - dir * Over();
            approachFrom = (std::max)(m_params.minStepBound,
                                      (std::min)(m_params.maxStepBound, approachFrom));
            if (!GoDirect(approachFrom)) {
                Finish(false, m_startPosition, 0.0f, startSharpness, MoveFailure());
                return;
            }
            Sleep(300);
        }

        if (!GoDirect(finalPos)) {
            Finish(false, m_startPosition, 0.0f, startSharpness, MoveFailure());
            return;
        }
        Sleep(m_params.settleMs);

        // Verify final sharpness. 8000ms, not 4000: samples now arrive only
        // on a fresh analyzer result (~2Hz), so 5 of them take ~2.5s.
        ArmSamples(5);
        WaitForSamples(5, 8000);
        DisarmSamples();

        float finalSharp = 0.0f;
        {
            m_sharpnessMutex.lock();
            if (!m_sharpnessSamples.empty()) {
                float sum = 0;
                for (float s : m_sharpnessSamples) sum += s;
                finalSharp = sum / m_sharpnessSamples.size();
            }
            m_sharpnessMutex.unlock();
        }

        // ── Did the sweep actually help? ──────────────────────
        // Finish(true, ...) used to be unconditional: improvement was
        // computed, logged and then ignored, so a parabola fitted to noise
        // could drive the focuser somewhere visibly worse and still report
        // "AF done". Observed on the bench: start 11.3%, final 0.0%,
        // reported as success. minSharpness does not catch this because it
        // tests the sweep's PEAK, not the outcome.
        //
        // The 0.50 margin is deliberately loose. startSharpness and
        // finalSharp are measured ~45-60s apart (the whole sweep sits
        // between them), and seeing varies on exactly that timescale — so a
        // tight threshold would revert a genuinely better focus just because
        // the sky got worse meanwhile. Requiring the sharpness to HALVE
        // catches a fit that landed somewhere bad while leaving ordinary
        // seeing variation alone. A fair same-moment A/B would need a
        // re-measure back at the start position; that is a larger change.
        // Phase 167 (the owner at the scope, 2026-11-21: autofocus took a
        // nearly focused Saturn "entirely out of focus", to a donut): 0.50
        // was far too loose for a planet. Its half-flux diameter grows
        // slowly with defocus, and a synthetic Saturn defocused until its
        // middle was already dark scored 54% of focus
        // (tests/focus_donut.cpp), so the check never ran. Any drop of a
        // tenth or more now takes the same-sky A/B below, which costs a
        // move back and a few seconds and is the only fair judge anyway.
        // 2026-12-13: AutofocusVerifyAlways runs the same A/B after every
        // sweep, not only after a drop (an outside review asked for it; it
        // costs a move back and two readings, so it is off by default).
        const float REGRESSION_FRAC = 0.90f;
        const bool regressed = startSharpness > 0.0f && finalSharp < startSharpness * REGRESSION_FRAC;
        if (regressed || (m_params.verifyAlways && startSharpness > 0.0f)) {
            if (!regressed)
                Emit("[AF] Verifying the result against the start under the same sky (AutofocusVerifyAlways)\n");
            // 2026-11-08: that A/B, done now. Saturn faded steadily through
            // the run (dew or haze), so the start's reading from a minute
            // ago was no fair comparison. Measure the start position again
            // under the same sky; only if it is really better is the fit
            // wrong. Otherwise the sky changed, and the fit stands.
            if (!GoOneSided(m_startPosition)) {
                Finish(false, m_startPosition, 0.0f, startSharpness, MoveFailure());
                return;
            }
            Sleep(m_params.settleMs);
            ArmSamples(5);
            WaitForSamples(5, 8000);
            DisarmSamples();
            float startNow = 0.0f;
            {
                m_sharpnessMutex.lock();
                if (!m_sharpnessSamples.empty()) {
                    float sum = 0;
                    for (float sv : m_sharpnessSamples) sum += sv;
                    startNow = sum / m_sharpnessSamples.size();
                }
                m_sharpnessMutex.unlock();
            }
            Emit("[AF] Re-measured start pos=%d now: %.1f (was %.1f); fit pos=%d: %.1f\n",
                 m_startPosition, startNow, startSharpness, finalPos, finalSharp);
            // Phase 167: the verdict is FocusDirection.h's KeepAfterAB (HFD a
            // tenth better at the start wins outright; near focus the edge
            // metric judges), tested on its own in tests/af_keep.cpp.
            // Phase 155: after a fine pass the coarse score is the wrong
            // judge near focus (a big disc: 900 steps off scored within 3%
            // of focus), so the same-sky A/B scores start and fit back to
            // back on the edge metric, as the Moon path does.
            // Phase 167.5: a target that faded to under half (tonight 4.6
            // against 14.6) during a sweep in which neither pass found a
            // peak: the fit came from the fade. Back to the start. A fade
            // through a sweep that still peaked keeps its fit (2026-11-08,
            // autofocus_saturn case 3).
            const bool faded = SweepSpoiledByFade(startNow, startSharpness,
                                                  m_diag.coarseOut, m_diag.coarseBack);
            if (faded) {
                Emit("[AF] The target faded to %.0f%% of its score at the start, and neither pass "
                     "of the sweep found a peak: the curve was the fade, so the start stands\n",
                     100.0f * startNow / startSharpness);
                m_diag.sweepVoid = "the target faded during the sweep";
            }
            int nS = 0, nF = 0;
            float eStart = 0.0f, eFit = 0.0f;
            if (fineUsed && !faded) {
                eStart = ScoreHere(&nS);   // the focuser is at the start
                if (!DriveFinal(finalPos)) {
                    Finish(false, m_startPosition, 0.0f, startSharpness, MoveFailure());
                    return;
                }
                eFit = ScoreHere(&nF);
                Emit("[AF] Same sky, edge metric: start pos=%d %.4f, fit pos=%d %.4f\n",
                     m_startPosition, eStart, finalPos, eFit);
            }
            const bool keep = !faded &&
                              KeepAfterAB(startNow, finalSharp, fineUsed && nS > 0 && nF > 0, eStart, eFit);
            m_diag.abRan = true;                 // 174.0
            m_diag.abStartBefore = startSharpness; m_diag.abStartNow = startNow; m_diag.abFit = finalSharp;
            m_diag.abEdgeStart = eStart; m_diag.abEdgeFit = eFit;
            m_diag.abVerdict = keep ? "kept fit" : (faded ? "start stands (fade)" : "start stands");
            if (!keep && startNow > finalSharp * 1.10f)
                Emit("[AF] HFD says the start is sharper (%.1f against %.1f at the fit): "
                     "the start wins over the edge metric\n", startNow, finalSharp);
            if (keep) {
                Emit("[AF] The sky changed, not the focus: keeping pos=%d\n", finalPos);
                if (Over() > 0) {
                    int approachFrom = finalPos - dir * Over();
                    approachFrom = (std::max)(m_params.minStepBound,
                                              (std::min)(m_params.maxStepBound, approachFrom));
                    if (!GoDirect(approachFrom)) {
                        Finish(false, m_startPosition, 0.0f, startSharpness, MoveFailure());
                        return;
                    }
                }
                if (!GoDirect(finalPos)) {
                    Finish(false, m_startPosition, 0.0f, startSharpness, MoveFailure());
                    return;
                }
                m_bestPosition.store(finalPos);
                m_bestSharpness.store(finalSharp);
                m_diag.skyChanged = regressed;
                Finish(true, finalPos, finalSharp, startNow,
                       regressed ? "conditions changed during the sweep (target faded) - "
                                   "focus kept from the out-and-back fit"
                                 : "verified against the start under the same sky - focus kept");
                return;
            }
            Emit("[AF] Fit chose pos=%d; measured %.1f%% there vs %.1f%% at "
                 "start pos=%d - WORSE, returning to start\n",
                 finalPos, finalSharp, startSharpness, m_startPosition);
            SetStatus("Focus got worse — returning to start");
            if (!GoOneSided(m_startPosition)) {
                Finish(false, m_startPosition, 0.0f, startSharpness, MoveFailure());
                return;
            }
            m_bestPosition.store(m_startPosition);
            m_bestSharpness.store(startSharpness);
            char msg[128];
            sprintf_s(msg, "Focus got worse (%.1f%% -> %.1f%%) — reverted to "
                           "start; try a wider sweep or check the target",
                      startSharpness, finalSharp);
            Finish(false, m_startPosition, startSharpness, startSharpness, msg);
            return;
        }

        m_bestPosition.store(finalPos);
        m_bestSharpness.store(finalSharp);

        Finish(true, finalPos, finalSharp, startSharpness,
               m_notBracketed
                 ? "focus not bracketed - sweep ended at the peak; "
                   "scan wider or recentre"
                 : "");
    }

    // ── Parabola fit (least-squares) ──────────────────────────
    // Fits y = a*x^2 + b*x + c to the sample data.
    // Returns the x (position) at the vertex (maximum y = best focus).
    // Returns -1 if the fit fails or the vertex is outside the scan range.
    // Parabola through the peak sample and its two immediate neighbours.
    //
    // Preferred over the least-squares fit across all 11 samples, because a
    // defocus curve is NOT a parabola: it has a sharp peak and long shallow
    // tails, and a global least-squares fit is dragged by the tails. Measured
    // against a known true focus of 51500, the global fit returned 52224 —
    // 724 steps out, against a sample spacing of 600. Three points around
    // the peak use only the region where a parabola is actually a good local
    // model.
    //
    // Returns -1 when the data does not support it, and the caller falls
    // back to the global fit:
    //  - peak at either end of the sweep, so focus is not bracketed at all
    //  - curve not concave at the peak (a >= 0), i.e. noise, not a peak
    //  - vertex outside the bracketing interval, i.e. inconsistent samples
    int FitPeakWindow() {
        const int n = (int)m_samples.size();
        if (n < 3) return -1;

        int pk = 0;
        for (int i = 1; i < n; i++)
            if (m_samples[i].sharpness > m_samples[pk].sharpness) pk = i;

        if (pk == 0 || pk == n - 1) {
            m_notBracketed = true;
            Emit("[AF] Peak is at the end of the sweep (pos=%d) - focus is "
                 "not bracketed; scan wider or recentre\n",
                 m_samples[pk].position);
            return -1;
        }

        // Three-point parabola via divided differences; tolerates the
        // slightly uneven spacing that integer position rounding leaves.
        const double x1 = m_samples[pk-1].position, y1 = m_samples[pk-1].sharpness;
        const double x2 = m_samples[pk  ].position, y2 = m_samples[pk  ].sharpness;
        const double x3 = m_samples[pk+1].position, y3 = m_samples[pk+1].sharpness;
        if (x2 - x1 < 1.0 || x3 - x2 < 1.0) return -1;

        const double d1 = (y2 - y1) / (x2 - x1);
        const double d2 = (y3 - y2) / (x3 - x2);
        const double a  = (d2 - d1) / (x3 - x1);
        if (a >= -1e-12) {
            Emit("[AF] Peak window is not concave (a=%.4g) - treating as "
                 "noise, falling back to the global fit\n", a);
            return -1;
        }
        const double b      = d1 - a * (x1 + x2);
        const double vertex = -b / (2.0 * a);

        if (vertex < x1 || vertex > x3) {
            Emit("[AF] Peak-window vertex %.0f outside bracket [%.0f, %.0f] - "
                 "falling back to the global fit\n", vertex, x1, x3);
            return -1;
        }

        int bestPos = (int)llround(vertex);
        bestPos = (bestPos < m_params.minStepBound) ? m_params.minStepBound : bestPos;
        bestPos = (bestPos > m_params.maxStepBound) ? m_params.maxStepBound : bestPos;
        Emit("[AF] Peak-window fit: pos=%d from samples %d/%d/%d "
             "(%.1f%%, %.1f%%, %.1f%%)\n",
             bestPos, (int)x1, (int)x2, (int)x3, y1, y2, y3);
        return bestPos;
    }

    int FindBestPosition() {
        int n = (int)m_samples.size();
        if (n < 3) return -1;

        // Normalise positions to [-1, 1] for numerical stability
        float xMin = (float)m_samples.front().position;
        float xMax = (float)m_samples.back().position;
        float xRange = xMax - xMin;
        if (xRange < 1.0f) return -1;

        // Build normal equations for y = a*x^2 + b*x + c
        double s0=0, s1=0, s2=0, s3=0, s4=0;
        double t0=0, t1=0, t2=0;
        for (auto& smp : m_samples) {
            double x = 2.0 * (smp.position - xMin) / xRange - 1.0;  // [-1,1]
            double y = smp.sharpness;
            s0 += 1;   s1 += x;   s2 += x*x;
            s3 += x*x*x; s4 += x*x*x*x;
            t0 += y;   t1 += x*y; t2 += x*x*y;
        }

        // 3×3 linear system [s4 s3 s2; s3 s2 s1; s2 s1 s0] * [a;b;c] = [t2;t1;t0]
        // Use Cramer's rule (3×3 — manageable)
        double M[3][3] = {{s4,s3,s2},{s3,s2,s1},{s2,s1,s0}};
        double R[3]    = {t2, t1, t0};

        auto det3 = [](double m[3][3]) {
            return m[0][0]*(m[1][1]*m[2][2]-m[1][2]*m[2][1])
                  -m[0][1]*(m[1][0]*m[2][2]-m[1][2]*m[2][0])
                  +m[0][2]*(m[1][0]*m[2][1]-m[1][1]*m[2][0]);
        };

        double D = det3(M);
        if (fabs(D) < 1e-12) return -1;  // singular — no unique solution

        // Solve for a (coefficient of x^2)
        double Ma[3][3] = {{R[0],M[0][1],M[0][2]},
                           {R[1],M[1][1],M[1][2]},
                           {R[2],M[2][1],M[2][2]}};
        double a = det3(Ma) / D;

        // Solve for b (coefficient of x)
        double Mb[3][3] = {{M[0][0],R[0],M[0][2]},
                           {M[1][0],R[1],M[1][2]},
                           {M[2][0],R[2],M[2][2]}};
        double b = det3(Mb) / D;

        if (fabs(a) < 1e-10) return -1;  // degenerate parabola
        // Phase 59 (review S3): sharpness peaks at focus, so a valid fit
        // opens DOWNWARD (a < 0). With noisy data a > 0 makes the vertex
        // the sharpness MINIMUM — the routine then slews to maximum
        // defocus and reports success.
        if (a > 0) {
            raduk::core::CoreLog("[AF] Parabola opens upward (a=%.4g) — data too noisy, "
                   "no focus minimum found\n", a);
            return -1;
        }

        // Vertex at x_norm = -b / (2a)
        double xNorm = -b / (2.0 * a);

        // Check vertex is within scan range (with 10% margin)
        if (xNorm < -1.1 || xNorm > 1.1) {
            raduk::core::CoreLog("[AF] Parabola vertex outside scan range (x_norm=%.3f)\n", xNorm);
            return -1;
        }

        // Convert back to focuser position
        double xReal = (xNorm + 1.0) / 2.0 * xRange + xMin;
        int bestPos = (int)round(xReal);
        bestPos = (bestPos < m_params.minStepBound) ? m_params.minStepBound : bestPos;
        bestPos = (bestPos > m_params.maxStepBound) ? m_params.maxStepBound : bestPos;

        raduk::core::CoreLog("[AF] Parabola fit: vertex at pos=%d (x_norm=%.3f, a=%.4f)\n",
               bestPos, xNorm, a);
        return bestPos;
    }

    // ── Helpers ───────────────────────────────────────────────
    // No-progress budget: a moving EAF reports a changing position every
    // poll, so this long without change means genuinely stuck, not slow.
    static constexpr int MOVE_STALL_MS = 5000;
    // Backstop against a focuser that crawls forever. A full scanRange
    // hop at a pessimistic 50 steps/s is ~2 min, so 3 min is clear.
    static constexpr int MOVE_CAP_MS   = 180000;

    // Waits for an EAF move to finish.
    //
    // Phase 61: this used a flat 10 s budget for ANY move. The scan's
    // first hop is scanRange/2 -- 3000 steps on the default params --
    // which a real EAF cannot cover in 10 s, so autofocus aborted at the
    // start of every sweep with "EAF move timed out" and left the
    // focuser 3000 steps below a known-good position. Observed twice on
    // 2026-10-08: good focus 168187, abort position 165187.
    //
    // Elapsed time is the wrong test, because a legitimate move is slow
    // in proportion to its distance while a stuck one stops reporting
    // progress immediately. Wait on PROGRESS instead: the clock resets
    // whenever the position changes, with an absolute cap as a backstop.
    bool WaitForMove(int stallMs = MOVE_STALL_MS, int capMs = MOVE_CAP_MS) {
        auto now = [] { return std::chrono::steady_clock::now(); };
        auto msSince = [&](std::chrono::steady_clock::time_point t) {
            return (long long)std::chrono::duration_cast<
                std::chrono::milliseconds>(now() - t).count();
        };

        auto start        = now();
        auto lastProgress = start;
        auto lastPosPoll  = start;
        int  lastPos      = m_focuser->GetPosition();

        while (m_focuser->IsMoving()) {
            if (m_abortFlag.load()) return false;

            // Poll position less often than IsMoving(). Each call is a USB
            // round-trip to the EAF competing with the camera stream -- the
            // USB traffic manager throttles routine EAF polling to 10 s
            // during capture for exactly that reason, and progress only
            // needs checking often enough to beat the stall timeout.
            if (msSince(lastPosPoll) >= 250) {
                lastPosPoll = now();
                int pos = m_focuser->GetPosition();
                if (pos != lastPos) { lastPos = pos; lastProgress = now(); }
            }

            if (msSince(lastProgress) > stallMs) {
                raduk::core::CoreLog("[AF] EAF stalled at %d (%d ms without progress)\n",
                       lastPos, stallMs);
                char b[96];
                sprintf_s(b, "the focuser stalled at %d - stopped", lastPos);
                m_moveError = b;
                return false;
            }
            if (msSince(start) > capMs) {
                raduk::core::CoreLog("[AF] EAF move exceeded %d ms cap at %d\n", capMs, lastPos);
                char b[96];
                sprintf_s(b, "the focuser was still moving after %d s - stopped", capMs / 1000);
                m_moveError = b;
                return false;
            }
            Sleep(50);
        }
        return true;
    }

    // ── Phase 145.3: the fine pass ────────────────────────────
    // Returns the fitted step, or -1 to keep what the caller has. Every
    // point is approached the final way with the slack already taken up,
    // so no half-backlash correction applies to its result.
    // endBest: when the best point is at an end of the span (focus lies
    // beyond it), that point, so the caller can sweep once more there.
    int FineSweep(int center, int span, float* bestScore, int* endBest = nullptr) {
        m_fineError = -1.0f; m_fineError95 = -1.0f;
        m_fineConfident = false;
        const int dir = m_params.finalDir < 0 ? -1 : 1;
        std::vector<int> pos = FineSweepPositions(center, span, m_params.finePoints, 1,
                                                  m_params.minStepBound, m_params.maxStepBound);   // ascending
        const int n = (int)pos.size();
        if (n < 3) return -1;
        Emit("[AF] Fine pass: %d points across %d steps round %d, visited centre-out, each approached "
             "%s, %d frames a point, edge metric at the %.0fth percentile\n", n, span, center,
             dir > 0 ? "outward" : "inward", m_params.fineFrames, m_params.finePercentile * 100.0f);

        // Phase 161.4: centre-out and alternating, every point approached
        // the final way past the overshoot (see FineVisitOrder).
        std::vector<float> sc((size_t)n, 0.0f);
        std::vector<std::vector<float>> frames((size_t)n);
        std::vector<std::vector<int>> batchOf((size_t)n);   // 2026-12-13
        const int batches = (std::max)(1, m_params.fineBatches);
        const std::vector<int> order = FineVisitOrder(n);
        const int need = (std::max)(3, m_params.fineFrames / 2);
        std::vector<double> tAt((size_t)n, 0.0);   // seconds into the pass
        // 155.4b: this pass's points replace the last pass's.
        m_diag.finePasses++;
        m_diag.finePos.clear();
        m_diag.fineScore.clear();
        m_diag.fineSpread.clear();
        m_diag.fadeRatio = 0.0f;
        m_diag.fadeAction.clear();
        const auto t0 = std::chrono::steady_clock::now();
        auto since = [&] {
            return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        };
        for (size_t k = 0; k < order.size(); ++k) {
            const int i = order[k];
            if (m_abortFlag.load()) return -1;
            char st[64];
            sprintf_s(st, "Fine pass %d/%d  pos=%d", (int)k + 1, n, pos[(size_t)i]);
            SetStatus(st);
            if (!DriveFinal(pos[(size_t)i])) return -1;
            int got = 0;
            const float p = ScoreHere(&got, &frames[(size_t)i], &batchOf[(size_t)i], batches);
            Emit("[AF] Fine %d/%d  pos=%d  edge=%.4f  median=%.4f  (%d frames%s)\n", (int)k + 1, n,
                 pos[(size_t)i], p, ScorePercentile(frames[(size_t)i], 0.5f), got,
                 batches > 1 ? (", " + std::to_string(batches) + " batches").c_str() : "");
            if (got < need) {
                Emit("[AF] Fine pass: too few frames scored at pos=%d (is the target in the frame?)\n",
                     pos[(size_t)i]);
                return -1;
            }
            sc[(size_t)i] = p;
            tAt[(size_t)i] = since();
            m_diag.finePos.push_back(pos[(size_t)i]);   // 155.4b, in visiting order
            m_diag.fineScore.push_back(p);
            m_diag.fineSpread.push_back(m_lastSpread);
        }

        // The centre again, last: how much the picture changed while the
        // pass ran (see RepeatVerdict in FocusDirection.h).
        {
            const size_t c = (size_t)(n / 2);
            if (!DriveFinal(pos[c]) || m_abortFlag.load()) return -1;
            int got = 0;
            const float again = ScoreHere(&got, nullptr, nullptr, batches);
            const double tEnd = since();
            const float ratio = (got >= need) ? FadeRatio(sc[c], again) : 1.0f;
            m_diag.fadeRatio = ratio;   // 155.4b
            m_diag.fadeAction = RepeatVerdict(ratio) == RepeatAction::None ? "steady"
                              : RepeatVerdict(ratio) == RepeatAction::Detrend ? "corrected" : "gave up";
            switch (RepeatVerdict(ratio)) {
            case RepeatAction::None:
                Emit("[AF] Fine pass repeat check: centre %.4f first, %.4f last (x%.2f), steady\n",
                     sc[c], again, ratio);
                break;
            case RepeatAction::Detrend:
                m_diag.fadesCorrected++;   // 155.4b
                Emit("[AF] Fine pass repeat check: centre %.4f first, %.4f last (x%.2f) over %.0f s; "
                     "scores detrended for a steady change\n", sc[c], again, ratio, tEnd - tAt[c]);
                for (size_t i = 0; i < (size_t)n; ++i) {
                    const float f = (float)DetrendFactor(ratio, tAt[i], tAt[c], tEnd);
                    sc[i] *= f;
                    for (float& v : frames[i]) v *= f;
                }
                break;
            case RepeatAction::GiveUp:
                Emit("[AF] Fine pass: the centre read %.4f first and %.4f last (x%.2f); that is a "
                     "different picture, giving the fine pass up\n", sc[c], again, ratio);
                return -1;
            }
        }

        // 2026-12-13: each point's score and its standard error from the
        // batches (FocusFineFit.h), then the asymmetric Lorentzian with its
        // profile error bar; the 161.4 fit when that is not confident.
        std::vector<BatchedPoint> pts((size_t)n);
        for (int i = 0; i < n; ++i) {
            pts[(size_t)i] = ScoreBatched(frames[(size_t)i], batches > 1 ? batchOf[(size_t)i] : std::vector<int>{},
                                          m_params.finePercentile);
            Emit("[AF] Fine point pos=%d  score=%.4f +/- %.4f (%s)  median=%.4f  %d frames\n",
                 pos[(size_t)i], pts[(size_t)i].score, pts[(size_t)i].se,
                 pts[(size_t)i].batches >= 2 && batches > 1 ? "from the batches" : "from blocks of one burst",
                 pts[(size_t)i].median, pts[(size_t)i].frames);
        }
        const FineFit ff = FitFineConfident(pos, pts);
        if (!ff.bracketed) {
            Emit("[AF] Fine pass: best point at an end of its span (pos=%d), not bracketed\n",
                 pos[(size_t)ff.bestIndex]);
            if (endBest) *endBest = pos[(size_t)ff.bestIndex];
            return -1;
        }
        if (bestScore) *bestScore = sc[(size_t)ff.bestIndex];
        const int result = (int)std::lround(ff.pos);
        m_fineConfident = ff.confident;
        if (ff.confident) {
            m_fineError = (float)ff.sigma;
            m_fineError95 = (float)ff.sigma95;
            // 2026-12-14: the bar's coverage, named (FocusFineFit.h, point 5).
            Emit("[AF] Fine fit: %d +/- %.0f steps (68%%; +/- %.0f at 95%%), %s (%d points; widths %.0f below, "
                 "%.0f above, shape exponent %.1f, floor %.3f; profile half-width %.0f, reduced chi-square %.1f)\n",
                 result, ff.sigma, ff.sigma95, ff.method, ff.used, ff.wL, ff.wR, ff.power, ff.floor,
                 ff.profileSigma, ff.scale2);
            return result;
        }
        const FineError fe = BootstrapFinePeak(pos, frames, m_params.finePercentile);
        const double bar = (std::max)(fe.ok ? fe.sigma : 0.0, ff.sigma);
        m_fineError = bar > 0.0 ? (float)bar : -1.0f;
        m_fineError95 = bar > 0.0 ? (float)(kFineBar95 * bar) : -1.0f;
        if (m_fineError >= 0.0f)
            Emit("[AF] Fine fit: %d +/- %.0f steps (68%%; +/- %.0f at 95%%), %s, LOWER CONFIDENCE: %s\n",
                 result, bar, kFineBar95 * bar, ff.method, ff.why.c_str());
        else
            Emit("[AF] Fine fit: %d, %s, LOWER CONFIDENCE and no error bar: %s\n",
                 result, ff.method, ff.why.c_str());
        return result;
    }

    // ── 2026-12-06: RUNS' trim (FocusTrim.h) ──────────────────
    // Scores where the focuser is first, without moving; then the low side
    // and the high side, each reached the final way after a short take-up
    // of the slack; then ends on the winner, or back where it began. The
    // furthest it ever goes from the start is the take-up plus one step.
    void RunTrim() {
        const int dir  = m_params.finalDir < 0 ? -1 : 1;
        const int step = (std::max)(1, m_params.trimStep);
        const TrimPlan plan = PlanTrim(m_startPosition, m_trimBaseline, step, m_params.trimMaxFromBaseline,
                                       m_params.minStepBound, m_params.maxStepBound);
        if (!plan.ok) {
            char b[200];
            sprintf_s(b, "trim not run: %s (baseline %d, focuser at %d)", plan.why.c_str(),
                      m_trimBaseline, m_startPosition);
            Finish(false, m_startPosition, 0.0f, 0.0f, b);
            return;
        }
        const int takeup = TrimTakeup(m_params.backlash, step, Over());
        const int n = (int)plan.pos.size();
        const int c = plan.pos[(size_t)plan.centre];
        Emit("[AF] Trim round %d (RUNS baseline %d, allowed %d to %d): %d point(s) %d steps apart, "
             "each reached %s after %d steps of take-up, %d frames a point\n",
             c, m_trimBaseline, plan.low, plan.high, n, step, dir > 0 ? "outward" : "inward",
             takeup, m_params.fineFrames);

        int at = m_startPosition;
        bool loaded = false;   // the slack taken up in the final direction
        // To `to`, the last travel the final way: straight on when already
        // travelling that way, else the take-up first.
        auto reach = [&](int to) -> bool {
            if (to == at && loaded) return true;
            if (!(loaded && dir * (to - at) > 0)) {
                const int via = (std::max)(m_params.minStepBound,
                                           (std::min)(m_params.maxStepBound, to - dir * takeup));
                if (!GoDirect(via)) return false;
            }
            if (!GoDirect(to)) return false;
            at = to; loaded = true;
            return true;
        };
        // On any failure: back where it began, the final way, and say why.
        auto giveUp = [&](const char* why) {
            char b[240];
            if (m_abortFlag.load() || MoveFailed()) {
                Finish(false, at, 0.0f, 0.0f, MoveFailure());
                return;
            }
            const bool back = reach(m_startPosition);
            sprintf_s(b, "trim: %s; %s", why, back ? "back where it began" : MoveFailure());
            Finish(false, back ? m_startPosition : at, 0.0f, 0.0f, b);
        };

        std::vector<float> sc((size_t)n, 0.0f);
        std::vector<std::vector<float>> frames((size_t)n);
        const int need = (std::max)(3, m_params.fineFrames / 2);
        // The centre first, where the focuser already is when it is inside
        // the band: no move at all.
        std::vector<int> order;
        order.push_back(plan.centre);
        for (int i = 0; i < n; ++i) if (i != plan.centre) order.push_back(i);   // low, then high
        if (c != m_startPosition && !reach(c)) { giveUp("could not reach the band round the baseline"); return; }
        for (size_t k = 0; k < order.size(); ++k) {
            const int i = order[k];
            if (m_abortFlag.load()) { giveUp("aborted"); return; }
            char st[64];
            sprintf_s(st, "Trim %d/%d  pos=%d", (int)k + 1, n, plan.pos[(size_t)i]);
            SetStatus(st);
            if (k > 0 && !reach(plan.pos[(size_t)i])) { giveUp("a move did not complete"); return; }
            int got = 0;
            sc[(size_t)i] = ScoreHere(&got, &frames[(size_t)i]);
            Emit("[AF] Trim %d/%d  pos=%d  edge=%.4f  (%d frames)\n", (int)k + 1, n,
                 plan.pos[(size_t)i], sc[(size_t)i], got);
            if (got < need) { giveUp("too few frames scored (is the target in the frame?)"); return; }
        }
        const TrimDecision d = DecideTrim(plan.pos, sc, frames, plan.centre);
        Emit("[AF] Trim: %s\n", d.why.c_str());
        m_state.store(AFState::Moving);
        if (!reach(d.to)) { giveUp("the final move did not complete"); return; }
        size_t ti = (size_t)plan.centre;
        for (size_t i = 0; i < plan.pos.size(); ++i) if (plan.pos[i] == d.to) ti = i;
        char msg[260];
        sprintf_s(msg, "trim: %s", d.why.c_str());
        Finish(true, d.to, sc[ti], sc[(size_t)plan.centre], msg);
    }

    // ── Phase 198.1: REFINE ───────────────────────────────────
    // Autofocus for a planet that is already in focus (MVP1). Exposure was
    // set for the focused planet before this, inside the target's range,
    // and is held while it runs. Steps:
    //   1. the baseline: score where the focuser is, and the planet's peak;
    //   2. probes -2z..+2z (z = the critical zone in steps), every one
    //      reached the final way after a take-up;
    //   3. the 0 probe must show the picture as found; if it does not, the
    //      owner's last move came from the other side (the knob's slack
    //      shifts the mirror), so the probes run again the other way;
    //   4. a probe whose light left the band does not count;
    //   5. a weighted Huber fit of 1/score; no move inside half a zone,
    //      one correction (at most refineCap) outside it;
    //   6. the new position must score at least the 0 probe, or REFINE
    //      goes back. A take-up shorter than the slack leaves the low
    //      probes on one mirror position: the curve is not a peak and the
    //      fit refuses.
    // Every step says what it found in [REFINE] lines (the telemetry
    // importer reads them).
    double MedianPeak() {
        std::vector<int> pk;
        { std::lock_guard<std::mutex> lk(m_fastMutex); pk = m_fastPeaks; }
        if (pk.empty()) return 0.0;
        std::vector<double> d(pk.begin(), pk.end());
        return refine::Median(d);
    }
    refine::PointScore ScorePointHere(double* peak, std::vector<float>* raw = nullptr) {
        int got = 0;
        std::vector<float> fr;
        ScoreHere(&got, &fr);
        if (raw) *raw = fr;
        if (peak) *peak = MedianPeak();
        std::vector<double> d(fr.begin(), fr.end());
        return refine::ScorePoint(d);
    }

    // 2026-12-13: AutofocusRefineFit=asymmetric: three probes each side and
    // the asymmetric Lorentzian (FocusFineFit.h); else the 198 parabola.
    // The keeper's narrow micro-REFINE (one probe each side) keeps its
    // three probes and the parabola: five unknowns need more points.
    int RefineEach() const { return m_params.refineAsymFit && m_params.refineEach >= 2 ? (std::max)(3, m_params.refineEach) : m_params.refineEach; }
    refine::PeakFit RefineFit(const std::vector<double>& xs, const std::vector<double>& ys,
                              const std::vector<double>& ws, int zoneSteps) {
        if (!m_params.refineAsymFit) return refine::FitPeakRobust(xs, ys, ws);
        std::vector<double> x, y, w;
        for (size_t i = 0; i < xs.size() && i < ys.size() && i < ws.size(); ++i)
            if (ws[i] > 0 && ys[i] > 0) { x.push_back(xs[i]); y.push_back(ys[i]); w.push_back(ws[i]); }
        if (x.size() < 5) return refine::FitPeakRobust(xs, ys, ws);
        const double zs = (std::max)(1, zoneSteps);
        const AsymFit a = FitAsymLorentz(x, y, w, kFineMinWidthSpacings * zs, kFineMaxWidthSpacings * zs, FinePowers());
        refine::PeakFit f;
        f.n = (int)x.size();
        f.ok = a.ok;
        f.vertex = a.vertex;
        f.sigma = a.sigma;
        f.why = a.ok ? "" : a.why;
        Emit("[REFINE] asymmetric fit: %s (widths %.0f below, %.0f above, shape exponent %.1f, floor %.4f)\n",
             a.ok ? "ok" : a.why.c_str(), a.wL, a.wR, a.power, a.floor);
        return f;
    }

    // ── Phase 198.6: the walk toward focus ─────────────────────
    // REFINE's probes found no peak but say which way focus is (a steady
    // slope, or tonight's baseline far from the start). From the best end,
    // step `dir` by `step`, doubling while the score keeps rising
    // (refine::ChaseNextStep), until a point scores no better than the
    // best: the peak is then between the point before the best and that
    // one. Fine passes of five probes narrow it (the weighted fit through
    // 1/score, exact for this curve at any spacing), halving the spacing to
    // a zone. The result is checked against the start's score and undone
    // if worse, exactly as REFINE's own correction. Every point is reached
    // the way the probes were. Stops at refineWalkSteps from the start (or
    // the gap to a far baseline plus three of its sigmas, if that is more),
    // at the focuser's bounds, after kChaseMaxPoints, or where the light
    // fell away (cloud, or the disc lost).
    template <class Reach, class Restore, class Finish, class GiveUp>
    void RunWalk(RefineRec& rec, const refine::Zone& z, int dir, int from, double fromScore, int step, int stepAfterFirst,
                 const RefineBaseline& base, bool baseFar, bool slopeLed, const std::string& how,
                 std::vector<double>& xs, std::vector<double>& ys, std::vector<double>& ws,
                 const refine::PointScore& ref, double basePeak, int rdir,
                 Reach& reach, Restore& restore, Finish& finish, GiveUp& giveUp) {
        rec.walked = true;
        rec.walkDir = dir;
        int limit = m_params.refineWalkSteps;
        if (baseFar) limit = (std::max)(limit, std::abs(base.pos - m_startPosition) + (int)std::lround(3.0 * base.sigma));
        Emit("[REFINE] walking %s from %d (score %.5f), first step %d, %s; at most %d steps from the start\n",
             dir > 0 ? "outward" : "inward", from, fromScore, step, how.c_str(), limit);
        auto seOf = [](const refine::PointScore& p) { return p.weight > 0 ? 1.0 / std::sqrt(p.weight) : 0.0; };
        auto measure = [&](int pos, const char* what, double lightRef, double& score, double& se, double& pk, bool& use) -> bool {
            if (m_abortFlag.load()) { giveUp("aborted"); return false; }
            char st[80];
            std::snprintf(st, sizeof st, "REFINE %s  pos=%d", what, pos);
            SetStatus(st);
            if (!reach(pos)) { giveUp("a move did not complete"); return false; }
            pk = 0.0;
            const refine::PointScore p = ScorePointHere(&pk);
            const bool dim = lightRef > 0 && pk > 0 && pk < refine::kChaseLightDrop * lightRef;
            use = p.ok && !dim;
            std::string why = !p.ok ? "too few frames" : dim ? "the light fell away (cloud, or the disc lost)" : "";
            RefinePointRec pr;
            pr.pos = pos; pr.dir = rdir; pr.score = p.score; pr.spread = p.spread; pr.snr = p.snr; pr.weight = p.weight;
            pr.frames = p.used; pr.dropped = p.dropped; pr.peak = pk; pr.kept = use; pr.why = use ? what : why;
            rec.points.push_back(pr);
            ++rec.walkPoints;
            Emit("[REFINE] %s pos=%d offset=%+d score=%.5f spread=%.5f snr=%.1f weight=%.3g peak=%.0f frames=%d spikes=%d %s%s\n",
                 what, pos, pos - m_startPosition, p.score, p.spread, p.snr, p.weight, pk, p.used, p.dropped,
                 use ? "kept" : "left out: ", use ? "" : why.c_str());
            xs.push_back(pos); ys.push_back(p.score); ws.push_back(use ? p.weight : 0.0);
            score = p.score; se = seOf(p); 
            return true;
        };

        // The best end's error, from its probe.
        double bestSe = 0.0, bestPk = basePeak;
        for (const auto& pr : rec.points)
            if (pr.pos == from && pr.kept && pr.weight > 0) { bestSe = 1.0 / std::sqrt(pr.weight); if (pr.peak > 0) bestPk = pr.peak; }
        int bestPos = from;
        double bestScore = fromScore;
        const double fromSe0 = bestSe;
        // Beating where the walk began counts only past three combined errors:
        // a walk measures many points, and one of them beats any fixed bar by
        // the seeing alone more often than a single comparison would.
        auto beatsFrom = [&](double sc, double se) { return sc > fromScore + 3.0 * std::sqrt(se * se + fromSe0 * fromSe0); };
        int before = from - dir * z.steps;   // the side the walk came from
        int beyond = 0;
        bool bracketed = false;
        bool improved = false;   // a walk or fine point beat where the walk began
        std::string stopWhy;
        double lastPk = bestPk;
        for (int n = 0; n < refine::kChaseMaxPoints; ++n) {
            int next = bestPos + dir * step;
            if (std::abs(next - m_startPosition) > limit) next = m_startPosition + dir * limit;
            next = (std::max)(m_params.minStepBound, (std::min)(m_params.maxStepBound, next));
            if (dir * (next - bestPos) <= 0) { stopWhy = "it reached its limit"; break; }
            double sc = 0, se = 0, pk = 0; bool use = false;
            if (!measure(next, "walk", lastPk, sc, se, pk, use)) return;
            if (!use) {
                stopWhy = "the light fell away there";
                if (sc > 0 && sc < bestScore) { bracketed = true; beyond = next; }
                break;
            }
            lastPk = pk;
            if (sc > bestScore) {
                if (beatsFrom(sc, se)) improved = true;
                before = bestPos; bestPos = next; bestScore = sc; bestSe = se; bestPk = pk;
                // After a jump to tonight's baseline the next steps are sized
                // by how sure the baseline is; otherwise they double.
                if (n == 0 && stepAfterFirst > 0) step = stepAfterFirst;
                else step = refine::ChaseNextStep(step, z.steps);
                continue;
            }
            bracketed = true; beyond = next;
            break;
        }
        if (!bracketed && stopWhy.empty()) stopWhy = "it took its most measurements";

        // A target, and the fit that found it.
        int target = bestPos;
        refine::PeakFit fit;
        if (bracketed) {
            int lo = (std::min)(before, beyond), hi = (std::max)(before, beyond);
            // Centred on the best point, spaced so the nearer neighbour is
            // two probes away: the far side of a long jump is not probed
            // blind, and the fit still sees every measured point in reach.
            int c = bestPos;
            int spacing = (std::max)(z.steps, (std::min)(bestPos - lo, hi - bestPos) / 2);
            Emit("[REFINE] the peak lies between %d and %d: fine passes from a spacing of %d\n", lo, hi, spacing);
            for (int pass = 0; pass < refine::kChaseFinePasses; ++pass) {
                for (int pos : refine::FinePassProbes(c, spacing, rdir, m_params.minStepBound, m_params.maxStepBound)) {
                    bool have = false;
                    for (double x : xs) if (std::fabs(x - pos) < 1.0) { have = true; break; }
                    if (have) continue;
                    double sc = 0, se = 0, pk = 0; bool use = false;
                    if (!measure(pos, "fine", bestPk, sc, se, pk, use)) return;
                    if (use && sc > bestScore) { if (beatsFrom(sc, se)) improved = true; bestPos = pos; bestScore = sc; bestSe = se; bestPk = pk; }
                }
                std::vector<double> fx, fy, fw;
                const double half = 2.5 * spacing;
                for (size_t i = 0; i < xs.size(); ++i)
                    if (std::fabs(xs[i] - c) <= half) { fx.push_back(xs[i]); fy.push_back(ys[i]); fw.push_back(ws[i]); }
                fit = RefineFit(fx, fy, fw, z.steps);
                Emit("[REFINE] fine pass %d round %d at a spacing of %d: %s\n", pass + 1, c, spacing,
                     fit.ok ? ("focus at " + std::to_string((int)std::lround(fit.vertex)) + " +/- " +
                               std::to_string((int)std::lround(fit.sigma)) + " steps").c_str()
                            : fit.why.c_str());
                if (!fit.ok) break;
                c = (int)std::lround(fit.vertex);
                if (spacing <= z.steps || fit.sigma <= z.steps) break;
                spacing = (std::max)(z.steps, spacing / 2);
            }
            // A fit is believed only when it is pinned to a zone and, toward a
            // baseline with no slope, the walk itself found something better
            // than where it began: in a flat stretch a fit can find a "peak"
            // in the seeing alone.
            if (fit.ok && (fit.sigma > z.steps || (!slopeLed && !improved))) {
                Emit("[REFINE] the fine passes' fit (%.0f +/- %.0f) is not believed: %s\n", fit.vertex, fit.sigma,
                     fit.sigma > z.steps ? "too uncertain" : "nothing the walk measured beat where it began");
                fit.ok = false;
                fit.why = "the fine passes' fit was not believed";
            }
            if (fit.ok) {
                target = (std::max)(m_params.minStepBound, (std::min)(m_params.maxStepBound, (int)std::lround(fit.vertex)));
                rec.fitPos = fit.vertex; rec.fitSigma = fit.sigma;
            }
        }
        char w[360];
        if (fit.ok)
            std::snprintf(w, sizeof w, "walked %s (%s) and found focus at %d +/- %.0f steps, %+d from the start",
                          dir > 0 ? "outward" : "inward", how.c_str(), target, fit.sigma, target - m_startPosition);
        else if (bracketed)
            std::snprintf(w, sizeof w, "walked %s (%s); the peak lies near %d but the fine passes did not pin it, so the best "
                          "measured position, %+d from the start", dir > 0 ? "outward" : "inward", how.c_str(), bestPos,
                          bestPos - m_startPosition);
        else
            std::snprintf(w, sizeof w, "walked %s (%s) to %d, %+d from the start, still rising when %s: focus lies further; "
                          "the wide sweep (AutofocusMode=sweep) or focus from far can finish it",
                          dir > 0 ? "outward" : "inward", how.c_str(), bestPos, bestPos - m_startPosition, stopWhy.c_str());
        rec.walkWhy = w;
        Emit("[REFINE] %s\n", w);

        m_state.store(AFState::Moving);
        // Better than where it began, beyond the noise, or it goes back.
        const double refSe = ref.weight > 0 ? 1.0 / std::sqrt(ref.weight) : 0.0;
        if (!fit.ok && (!(bestScore > ref.score + 2.0 * std::sqrt(refSe * refSe + bestSe * bestSe)) ||
                        (!slopeLed && !improved))) {
            // Toward a baseline with no slope, only a point the walk itself
            // measured may earn a move: one of the first probes beating the
            // start there is the seeing, not focus.
            giveUp(std::string(w) + "; no measured position beat the start");
            return;
        }
        if (!reach(target)) { giveUp("the move to focus did not complete"); return; }
        double pkNow = 0.0;
        const refine::PointScore now = ScorePointHere(&pkNow);
        const double tol = 2.0 * std::sqrt(refSe * refSe + seOf(now) * seOf(now));
        Emit("[REFINE] after the walk pos=%d score=%.5f against the start's %.5f (noise %.5f) peak=%.0f\n",
             target, now.score, ref.score, tol, pkNow);
        if (!now.ok || now.score < ref.score - tol) {
            const bool back = restore();
            finish(false, back ? m_startPosition : target, "undone",
                   std::string(w) + "; but there it scored worse than the start, so it went back", 0.0f, (float)ref.score);
            return;
        }
        finish(true, target, "walked", w, (float)now.score, (float)ref.score);
    }

    void RunRefine(bool mayWalk = true) {
        RefineRec rec;
        rec.ran = true;
        rec.start = m_startPosition;
        RefineBaseline tb;   // 198.6: tonight's baseline
        { std::lock_guard<std::mutex> lk(m_baseMx); tb = m_refineBaselineNext; m_refineBaselineNext = RefineBaseline{}; }
        if (!mayWalk) tb = RefineBaseline{};
        rec.baseOk = tb.ok; rec.basePos = tb.pos; rec.baseSigma = tb.ok ? tb.sigma : NAN; rec.baseSource = tb.source;
        const int finalDir = m_params.finalDir < 0 ? -1 : 1;
        refine::Zone z = refine::ResolveZone(10.0, 0, m_params.refineZoneSteps);
        if (m_params.refineZoneSteps > 0 && !m_params.refineZoneSource.empty()) z.source = m_params.refineZoneSource;
        rec.zone = z.steps;
        rec.zoneSource = z.source;
        const int takeup = (std::max)(Over(), 2 * z.steps);
        const int cap = (std::max)(z.Half(), m_params.refineCap);
        Emit("[REFINE] start pos=%d, zone %d steps (%s), probes %d each side one zone apart, reached %s "
             "after %d steps of take-up, correction capped at %d, %d frames a point, exposure held\n",
             m_startPosition, z.steps, z.source.c_str(), RefineEach(),
             finalDir > 0 ? "outward" : "inward", takeup, cap, m_params.fineFrames);
        // Phase 198.6: tonight's baseline, and whether the start is far from it.
        const bool baseFar = tb.ok && refine::FarFromBaseline(m_startPosition, tb.pos, tb.sigma, z.steps);
        if (tb.ok)
            Emit("[REFINE] tonight's baseline: %s; the start is %+d steps from it%s\n", tb.why.c_str(),
                 m_startPosition - tb.pos, baseFar ? ": far, so the search will widen to cover the gap if the probes find no peak" : "");
        else if (mayWalk && !tb.why.empty())
            Emit("[REFINE] tonight's baseline: none (%s)\n", tb.why.c_str());

        int at = m_startPosition;
        int rdir = finalDir;      // the way every point is reached in this pass
        bool loaded = false;      // the slack taken up in rdir
        auto reach = [&](int to) -> bool {
            if (to == at && loaded) return true;
            if (!(loaded && rdir * (to - at) > 0)) {
                const int via = (std::max)(m_params.minStepBound,
                                           (std::min)(m_params.maxStepBound, to - rdir * takeup));
                if (!GoDirect(via)) return false;
            }
            if (!GoDirect(to)) return false;
            at = to; loaded = true;
            return true;
        };
        int foundDir = 0;   // the way that reproduces the start as found (0: not known)
        // Back to the start the way it was found, so a refusal leaves the
        // mirror where the owner left it.
        auto restore = [&]() -> bool {
            const int want = foundDir != 0 ? foundDir : finalDir;
            if (want != rdir) { rdir = want; loaded = false; }
            return reach(m_startPosition);
        };
        auto finish = [&](bool ok, int pos, const std::string& decision, const std::string& why,
                          float finalScore, float startScore) {
            rec.end = pos;
            rec.decision = decision;
            rec.why = why;
            m_refineRec = rec;
            Emit("[REFINE] %s: %s\n", decision.c_str(), why.c_str());
            Finish(ok, pos, finalScore, startScore, ("refine: " + why).c_str());
        };
        auto giveUp = [&](const std::string& why) {
            if (m_abortFlag.load() || MoveFailed()) { finish(false, at, "failed", MoveFailure(), 0.0f, 0.0f); return; }
            const bool back = restore();
            finish(false, back ? m_startPosition : at, "refused",
                   why + (back ? "; back where it began" : std::string("; ") + MoveFailure()), 0.0f, 0.0f);
        };

        // 1. The baseline, with no move.
        SetStatus("REFINE: measuring where focus is now");
        double basePeak = 0.0;
        const refine::PointScore base = ScorePointHere(&basePeak);
        rec.baseScore = base.score;
        rec.basePeak = basePeak;
        Emit("[REFINE] baseline pos=%d score=%.5f spread=%.5f snr=%.1f peak=%.0f (%d frames used, %d spikes)\n",
             m_startPosition, base.score, base.spread, base.snr, basePeak, base.used, base.dropped);
        if (!base.ok) { giveUp("too few frames scored at the start (is the planet in the frame?)"); return; }

        // 2-4. The probes, in one direction; once more the other way when
        // the start reached this way is not the picture as found (the
        // owner's last move came from the other side, and the knob's slack
        // shifts the mirror between the two).
        std::vector<double> xs, ys, ws;
        refine::PointScore zero;
        for (int pass = 0; pass < 2; ++pass) {
            xs.clear(); ys.clear(); ws.clear(); zero = refine::PointScore{};
            rec.points.clear();
            const std::vector<int> probes = refine::RefineProbes(m_startPosition, z.steps, rdir, RefineEach(),
                                                                 m_params.minStepBound, m_params.maxStepBound);
            for (size_t k = 0; k < probes.size(); ++k) {
                if (m_abortFlag.load()) { giveUp("aborted"); return; }
                const int pos = probes[k];
                char st[64];
                std::snprintf(st, sizeof st, "REFINE %d/%d  pos=%d", (int)k + 1, (int)probes.size(), pos);
                SetStatus(st);
                if (!reach(pos)) { giveUp("a move did not complete"); return; }
                double pk = 0.0;
                const refine::PointScore p = ScorePointHere(&pk);
                RefinePointRec pr;
                pr.pos = pos; pr.dir = rdir; pr.score = p.score; pr.spread = p.spread; pr.snr = p.snr; pr.weight = p.weight;
                pr.frames = p.used; pr.dropped = p.dropped; pr.peak = pk;
                std::string why;
                bool use = p.ok;
                if (!p.ok) why = "too few frames";
                else if (basePeak > 0 && pk > 0 && !refine::PeakInBand(pk, basePeak, &why)) use = false;
                pr.kept = use;
                pr.why = use ? "" : why;
                rec.points.push_back(pr);
                Emit("[REFINE] probe pos=%d offset=%+d %s score=%.5f spread=%.5f snr=%.1f weight=%.3g peak=%.0f "
                     "frames=%d spikes=%d %s%s\n", pos, pos - m_startPosition, rdir > 0 ? "outward" : "inward",
                     p.score, p.spread, p.snr, p.weight, pk, p.used, p.dropped,
                     use ? "kept" : "left out: ", use ? "" : why.c_str());
                if (pos == m_startPosition) zero = p;
                xs.push_back(pos); ys.push_back(p.score); ws.push_back(use ? p.weight : 0.0);
            }
            if (!zero.ok) break;
            std::string why;
            const bool same = refine::ReproducesBaseline(base, zero, &why);
            Emit("[REFINE] the start reached %s scores %.5f against %.5f as found: %s\n",
                 rdir > 0 ? "outward" : "inward", zero.score, base.score,
                 same ? "the same picture" : "different: the knob's slack moved the mirror between them");
            if (same) { foundDir = rdir; break; }
            if (pass == 0) {
                Emit("[REFINE] probing again from the other side, the way the start was found\n");
                rdir = -rdir; loaded = false;
            } else {
                rdir = -rdir; loaded = false;   // neither way reproduced it: back to the final way's pass
                Emit("[REFINE] neither direction reproduced the start (the sky may have changed): judging the %s pass\n",
                     rdir > 0 ? "outward" : "inward");
                giveUp("neither direction reproduced the picture at the start; the seeing or the light changed while it ran");
                return;
            }
        }
        const refine::PointScore& ref = zero.ok ? zero : base;   // the reference in the probes' frame

        // 4b. Widen only while it keeps improving: when the best kept probe
        // is at an end, one more probe a zone beyond it, at most twice, and
        // never past the correction cap (plus a zone) from the start.
        for (int ext = 0; ext < 2; ++ext) {
            int best = -1;
            for (size_t i = 0; i < xs.size(); ++i)
                if (ws[i] > 0 && (best < 0 || ys[i] > ys[(size_t)best])) best = (int)i;
            if (best < 0) break;
            double lo = xs[0], hi = xs[0];
            for (double x : xs) { lo = (std::min)(lo, x); hi = (std::max)(hi, x); }
            int next = 0;
            if (xs[(size_t)best] == hi) next = (int)hi + z.steps;
            else if (xs[(size_t)best] == lo) next = (int)lo - z.steps;
            else break;
            if (std::abs(next - m_startPosition) > cap + z.steps ||
                next < m_params.minStepBound || next > m_params.maxStepBound) break;
            if (m_abortFlag.load()) { giveUp("aborted"); return; }
            Emit("[REFINE] the best probe is at the end (%.0f): one more at %d\n", xs[(size_t)best], next);
            if (!reach(next)) { giveUp("a move did not complete"); return; }
            double pk = 0.0;
            const refine::PointScore p = ScorePointHere(&pk);
            std::string why;
            bool use = p.ok;
            if (!p.ok) why = "too few frames";
            else if (basePeak > 0 && pk > 0 && !refine::PeakInBand(pk, basePeak, &why)) use = false;
            RefinePointRec pr;
            pr.pos = next; pr.dir = rdir; pr.score = p.score; pr.spread = p.spread; pr.snr = p.snr; pr.weight = p.weight;
            pr.frames = p.used; pr.dropped = p.dropped; pr.peak = pk; pr.kept = use; pr.why = use ? "" : why;
            rec.points.push_back(pr);
            Emit("[REFINE] probe pos=%d offset=%+d %s score=%.5f spread=%.5f snr=%.1f weight=%.3g peak=%.0f "
                 "frames=%d spikes=%d %s%s\n", next, next - m_startPosition, rdir > 0 ? "outward" : "inward",
                 p.score, p.spread, p.snr, p.weight, pk, p.used, p.dropped,
                 use ? "kept" : "left out: ", use ? "" : why.c_str());
            xs.push_back(next); ys.push_back(p.score); ws.push_back(use ? p.weight : 0.0);
            if (!use) break;
        }

        // 5. Fit and decide.
        const refine::PeakFit fit = RefineFit(xs, ys, ws, z.steps);
        if (fit.ok) { rec.fitPos = fit.vertex; rec.fitSigma = fit.sigma; }
        Emit("[REFINE] fit: %s\n", fit.ok
             ? (std::string("focus at ") + std::to_string((int)std::lround(fit.vertex)) + " +/- " +
                std::to_string((int)std::lround(fit.sigma)) + " steps").c_str()
             : fit.why.c_str());
        // And with tonight's baseline far away, a fit through probes that
        // barely differ (best and worst within three of their combined
        // errors) is the seeing, not a peak: the probes are on a flat wing.
        // 2026-12-23: and within 10% of each other, whatever their errors
        // say: on the noise floor five frames a probe give errors so small
        // that a 4% wobble read as 3.3 of them (0.00414 to 0.00430, CI on
        // PR 448), and a fit of +41 +/- 26 won over a baseline 5,110 away.
        double contrast = 0.0, relContrast = 1.0;
        {
            int hi = -1, lo = -1;
            for (size_t i = 0; i < xs.size(); ++i) {
                if (!(ws[i] > 0)) continue;
                if (hi < 0 || ys[i] > ys[(size_t)hi]) hi = (int)i;
                if (lo < 0 || ys[i] < ys[(size_t)lo]) lo = (int)i;
            }
            if (hi >= 0 && lo >= 0 && hi != lo) {
                contrast = (ys[(size_t)hi] - ys[(size_t)lo]) / std::sqrt(1.0 / ws[(size_t)hi] + 1.0 / ws[(size_t)lo]);
                if (ys[(size_t)hi] > 0) relContrast = (ys[(size_t)hi] - ys[(size_t)lo]) / ys[(size_t)hi];
            }
        }
        const bool flatProbes = baseFar && (contrast < 3.0 || relContrast < kFlatRelContrast);
        if (fit.ok && flatProbes)
            Emit("[REFINE] the probes barely differ (best over worst %.1f combined errors, %.0f%% of the best) and "
                 "tonight's baseline is far: the fit is the seeing, not a peak\n", contrast, relContrast * 100.0);
        if (fit.ok && baseFar && !flatProbes && fit.sigma <= z.steps)
            Emit("[REFINE] the probes found focus near the start although tonight's baseline is %+d steps away: "
                 "the picture wins\n", tb.pos - m_startPosition);

        // 5b. Phase 198.6: no peak. When the probes slope steadily toward
        // one side, or tonight's baseline is far from the start, walk that
        // way in growing steps until the score stops rising, then find the
        // peak inside that bracket, instead of refusing.
        // A fit too uncertain to move on (its error past a zone) found no
        // peak either: the probes may be far out on a flat wing.
        const bool noPeak = !fit.ok || fit.sigma > z.steps || flatProbes;
        if (noPeak && mayWalk && m_params.refineWalkSteps > 0) {
            const refine::SlopeRead sl = refine::ReadSlope(xs, ys, ws);
            Emit("[REFINE] slope: %s\n", sl.why.c_str());
            int dir = 0, from = m_startPosition, step = z.steps, after = 0;
            double fromScore = ref.score;
            std::string how;
            const int gap = tb.ok ? tb.pos - m_startPosition : 0;
            const int gapDir = gap > 0 ? 1 : (gap < 0 ? -1 : 0);
            if (sl.dir != 0) {
                dir = sl.dir; from = (int)std::lround(sl.from); fromScore = sl.fromScore;
                how = "following the slope";
                if (baseFar && gapDir == dir && dir * (tb.pos - from) > step) {
                    step = std::abs(tb.pos - from);
                    after = (std::max)(z.steps, (int)std::lround(tb.sigma));
                    how += ", first to tonight's baseline";
                } else if (baseFar && gapDir != dir) {
                    how += " (tonight's baseline lies the other way: the picture wins)";
                }
            } else if (baseFar) {
                dir = gapDir;
                // From the probe nearest the baseline.
                int bi = -1;
                for (size_t i = 0; i < xs.size(); ++i)
                    if (ws[i] > 0 && (bi < 0 || dir * (xs[i] - xs[(size_t)bi]) > 0)) bi = (int)i;
                if (bi >= 0) { from = (int)xs[(size_t)bi]; fromScore = ys[(size_t)bi]; }
                step = (std::max)(z.steps, std::abs(tb.pos - from));
                after = (std::max)(z.steps, (int)std::lround(tb.sigma));
                how = "no clear slope, so toward tonight's baseline";
            }
            if (dir != 0) {
                RunWalk(rec, z, dir, from, fromScore, step, after, tb, baseFar, sl.dir != 0, how, xs, ys, ws, ref, basePeak, rdir, reach, restore,
                        finish, giveUp);
                return;
            }
        }

        const refine::MoveDecision d = refine::DecideMove(m_startPosition, fit, z, cap,
                                                          m_params.minStepBound, m_params.maxStepBound);
        m_state.store(AFState::Moving);
        if (!d.move) {
            if (!restore()) { giveUp("the move back did not complete"); return; }
            finish(fit.ok, m_startPosition, fit.ok ? "kept" : "refused", d.why, (float)ref.score, (float)ref.score);
            return;
        }

        // 6. One correction, reached the way the probes were, then check it.
        if (!reach(d.target)) { giveUp("the correction did not complete"); return; }
        double pkNow = 0.0;
        const refine::PointScore now = ScorePointHere(&pkNow);
        const double tol = 2.0 * std::sqrt(std::pow(ref.spread / std::sqrt((double)(std::max)(1, ref.used)), 2) +
                                           std::pow(now.spread / std::sqrt((double)(std::max)(1, now.used)), 2));
        Emit("[REFINE] after the move pos=%d score=%.5f against the start's %.5f (noise %.5f) peak=%.0f\n",
             d.target, now.score, ref.score, tol, pkNow);
        if (!now.ok || now.score < ref.score - tol) {
            const bool back = restore();
            finish(false, back ? m_startPosition : at, "undone",
                   d.why + "; but the new position scored worse than the start, so it went back", 0.0f, (float)ref.score);
            return;
        }
        finish(true, d.target, "moved", d.why, (float)now.score, (float)ref.score);
    }

    // ── Phase 198.5: focus from far (MVP2) ────────────────────
    // core/FocusApproach.h plans; this moves the focuser and measures.
    // Every point is reached travelling the plan's way; a new pass takes
    // the slack up first (past by `takeup`, then back). A point's frames
    // are the analyser's (1000/HFD and the frame's peak, as the coarse
    // sweep's), framesPerStep of them. Exposure is held.
    void RunApproach() {
        namespace ap = approach;
        ApproachRec rec;
        rec.ran = true;
        rec.start = m_startPosition;
        const int finalDir = m_params.finalDir < 0 ? -1 : 1;
        refine::Zone z = refine::ResolveZone(10.0, 0, m_params.refineZoneSteps);
        if (m_params.refineZoneSteps > 0 && !m_params.refineZoneSource.empty()) z.source = m_params.refineZoneSource;
        rec.zone = z.steps;
        rec.zoneSource = z.source;
        const int takeup = (std::max)(Over(), 2 * z.steps);
        ap::Config c;
        c.zone = z.steps;
        c.finalDir = finalDir;
        c.minBound = m_params.minStepBound;
        c.maxBound = m_params.maxStepBound;
        const int frames = (std::max)(ap::kMinFramesPerPoint, m_params.framesPerStep);
        Emit("[APPROACH] start pos=%d, zone %d steps (%s), first step %d, widest %d, %d frames a point, "
             "%d steps of take-up on each new pass, final way %s, exposure held, bounds %d to %d\n",
             m_startPosition, z.steps, z.source.c_str(), c.firstStepZones * z.steps, c.maxStepZones * z.steps,
             frames, takeup, finalDir > 0 ? "outward" : "inward", c.minBound, c.maxBound);

        int at = m_startPosition;
        int mdir = 0;   // the way the last move travelled with the slack taken up (0: not known)
        auto reach = [&](int to, int dir) -> bool {
            if (!(mdir == dir && (to - at) * dir >= 0)) {
                const int via = (std::max)(m_params.minStepBound, (std::min)(m_params.maxStepBound, to - dir * takeup));
                if (via != to && !GoDirect(via)) return false;
            }
            if (!GoDirect(to)) return false;
            at = to; mdir = dir;
            return true;
        };
        auto keepPoints = [&](const ap::Planner& pl) {
            rec.points.clear();
            for (const ap::Point& q : pl.Points()) {
                ApproachPointRec r;
                r.pos = q.pos; r.dir = q.dir; r.pass = q.pass; r.ok = q.ok; r.hfd = q.hfd; r.sigma = q.sigma;
                r.peak = q.peak; r.frames = q.frames; r.asked = q.asked; r.why = q.why;
                rec.points.push_back(r);
            }
            rec.finePasses = pl.FinePasses();
            rec.passes = pl.Passes();
        };
        auto finishHere = [&](bool ok, int pos, const std::string& decision, const std::string& why) {
            rec.handover = pos;
            rec.decision = decision;
            rec.why = why;
            m_approachRec = rec;
            Emit("[APPROACH] %s: %s\n", decision.c_str(), why.c_str());
            Finish(ok, pos, 0.0f, 0.0f, ("focus from far: " + why).c_str());
        };
        auto giveUp = [&](const std::string& why) {
            if (m_abortFlag.load() || MoveFailed()) { finishHere(false, at, "failed", MoveFailure()); return; }
            const bool back = reach(m_startPosition, finalDir);
            finishHere(false, back ? m_startPosition : at, "refused",
                       why + (back ? "; back where it began" : std::string("; ") + MoveFailure()));
        };

        ap::Planner plan(c, m_startPosition);
        std::string lastTurn;
        while (!plan.Finished()) {
            if (m_abortFlag.load()) { keepPoints(plan); giveUp("aborted"); return; }
            const ap::Action a = plan.Next();
            if (a.newPass && plan.LastTurn() != lastTurn) {
                lastTurn = plan.LastTurn();
                if (!lastTurn.empty()) Emit("[APPROACH] %s\n", lastTurn.c_str());
            }
            char st[80];
            std::snprintf(st, sizeof st, "FOCUS FROM FAR %d  pos=%d", (int)plan.Points().size() + 1, a.pos);
            SetStatus(st);
            if (!reach(a.pos, a.dir)) { keepPoints(plan); giveUp("a move did not complete"); return; }
            m_currentStep.store((int)plan.Points().size() + 1);
            Sleep(m_params.settleMs);
            ArmSamples(frames);
            WaitForSamples(frames, 12000);
            DisarmSamples();
            std::vector<double> hfds;
            std::vector<int> peaks;
            {
                std::lock_guard<std::mutex> lk(m_sharpnessMutex);
                for (float sc : m_sharpnessSamples) hfds.push_back(sc > 0.0f ? 1000.0 / (double)sc : 0.0);
                peaks = m_centPeakSamples;
            }
            const ap::Point p = ap::MeasurePoint(a.pos, a.dir, hfds, peaks, c.fadeFloor);
            Emit("[APPROACH] point pos=%d offset=%+d %s hfd=%.1f px +/- %.2f peak=%.0f frames=%d/%d %s%s\n",
                 a.pos, a.pos - m_startPosition, a.dir > 0 ? "outward" : "inward", p.hfd, p.sigma, p.peak,
                 p.frames, p.asked, p.ok ? "measured" : "not measured: ", p.ok ? "" : p.why.c_str());
            plan.Report(p);
        }
        keepPoints(plan);
        if (plan.HaveFit() && plan.Fit().ok) { rec.fitPos = plan.Fit().vertex; rec.fitSigma = plan.Fit().sigma; }
        const ap::Action done = plan.Next();
        if (done.kind != ap::Kind::Done) { giveUp(done.why); return; }

        // Hand over: the minimum reached the final way, the HFD there as a
        // check on the fit, then REFINE from it.
        rec.fitPos = done.pos;
        rec.fitSigma = plan.HandoverSigma();
        rec.predictedHfd = plan.PredictedHfd();
        Emit("[APPROACH] handing over: %s\n", done.why.c_str());
        SetStatus("FOCUS FROM FAR: handing over to REFINE");
        if (!reach(done.pos, finalDir)) { giveUp("the move to the handover did not complete"); return; }
        Sleep(m_params.settleMs);
        ArmSamples(frames);
        WaitForSamples(frames, 12000);
        DisarmSamples();
        {
            std::vector<double> hfds;
            std::vector<int> peaks;
            {
                std::lock_guard<std::mutex> lk(m_sharpnessMutex);
                for (float sc : m_sharpnessSamples) hfds.push_back(sc > 0.0f ? 1000.0 / (double)sc : 0.0);
                peaks = m_centPeakSamples;
            }
            const ap::Point p = ap::MeasurePoint(done.pos, finalDir, hfds, peaks, c.fadeFloor);
            if (p.ok) rec.measuredHfd = p.hfd;
            Emit("[APPROACH] at the handover pos=%d hfd=%.1f px (the fit said %.1f) peak=%.0f frames=%d/%d%s%s\n",
                 done.pos, p.hfd, rec.predictedHfd, p.peak, p.frames, p.asked,
                 p.ok ? "" : ": ", p.ok ? "" : p.why.c_str());
        }
        rec.handover = done.pos;
        rec.decision = "handed over";
        rec.why = done.why;
        m_approachRec = rec;
        m_approachFrom = rec.start;
        m_startPosition = done.pos;
        RunRefine();
    }

    // ── Phase 198.2: the in-run keeper ────────────────────────
    // Between RUNS' runs: look at the picture where the focuser is (no
    // move), predict the drift from the focuser's temperature, decide with
    // refine::KeeperDecide, and make at most one micro move or one
    // micro-REFINE. The first look of a sequence records the picture to
    // keep. Exposure is held (it is the run's).
    void RunKeep() {
        namespace rf = refine;
        KeepRec rec;
        rec.ran = true;
        rec.pos = m_startPosition;
        rec.baselinePos = m_keepBaselinePosNext;
        const double tNow = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
        rec.tSec = tNow;
        const float tc = m_focuser->GetTemperature();
        const double tempC = (std::isfinite(tc) && tc > -100.0f && tc < 100.0f) ? (double)tc : NAN;
        rec.tempC = tempC;
        rf::Zone z = rf::ResolveZone(10.0, 0, m_params.refineZoneSteps);
        if (m_params.refineZoneSteps > 0 && !m_params.refineZoneSource.empty()) z.source = m_params.refineZoneSource;
        rec.zone = z.steps;
        auto done = [&](bool ok, int pos, const std::string& kind, const std::string& why) {
            rec.kind = kind; rec.why = why;
            rec.predicted = m_keep.x; rec.applied = m_keep.applied; rec.variance = m_keep.P;
            m_keepRec = rec;
            Emit("[KEEP] %s: %s\n", kind.c_str(), why.c_str());
            Finish(ok, pos, 0.0f, 0.0f, ("keeper: " + why).c_str());
        };
        SetStatus("Keeping focus: looking");
        double pk = 0.0;
        const rf::PointScore here = ScorePointHere(&pk);
        if (!here.ok) { done(false, m_startPosition, "none", "too few frames scored (is the planet in the frame?): not moving"); return; }

        if (m_keepBaselinePosNext != m_keepBaselinePos || !(m_keepBaseScore > 0)) {
            m_keepBaselinePos = m_keepBaselinePosNext;
            m_keepBaseScore = here.score;
            m_keepBasePeak = pk;
            rf::KeeperStart(m_keep, tempC, tNow);
            char b[220];
            std::snprintf(b, sizeof b, "a new sequence: the picture to keep is score %.5f, peak %.0f at %d%s",
                          here.score, pk, m_startPosition,
                          std::isfinite(tempC) ? (", focuser " + std::to_string((int)std::lround(tempC)) + " C").c_str() : "");
            done(true, m_startPosition, "baseline", b);
            return;
        }
        rf::KeeperPredict(m_keep, m_params.keeper, tempC, tNow);
        rf::KeeperObs o;
        o.valid = true;
        o.scoreRatio = here.score / m_keepBaseScore;
        o.scoreNoise = here.spread / (std::max)(1e-12, here.score) / std::sqrt((double)(std::max)(1, here.used));
        o.peakRatio = (m_keepBasePeak > 0 && pk > 0) ? pk / m_keepBasePeak : 1.0;
        rec.scoreRatio = o.scoreRatio; rec.peakRatio = o.peakRatio; rec.noise = o.scoreNoise;
        Emit("[KEEP] look pos=%d score=%.5f (%.0f%% of the baseline, noise %.0f%%) peak=%.0f (%.2fx) focuser %s; "
             "temperature predicts %+.0f steps, %+d applied\n", m_startPosition, here.score, 100.0 * o.scoreRatio,
             100.0 * o.scoreNoise, pk, o.peakRatio,
             std::isfinite(tempC) ? (std::to_string((int)std::lround(tempC)) + " C").c_str() : "temperature unknown",
             m_keep.x, m_keep.applied);
        const rf::KeeperAction a = rf::KeeperDecide(m_keep, o, z, m_params.keeper);
        if (a.kind == rf::KeeperKind::None) { done(true, m_startPosition, "none", a.why); return; }
        if (a.kind == rf::KeeperKind::Stop) { m_keep.stopped = true; m_keep.stopWhy = a.why; done(true, m_startPosition, "stop", a.why); return; }
        m_state.store(AFState::Moving);
        if (a.kind == rf::KeeperKind::Micro) {
            const int to = (std::max)(m_params.minStepBound, (std::min)(m_params.maxStepBound, m_startPosition + a.steps));
            if (!GoDirect(to)) { done(false, m_startPosition, "failed", MoveFailure()); return; }
            double pk2 = 0.0;
            const rf::PointScore after = ScorePointHere(&pk2);
            const double ratioAfter = after.ok ? after.score / m_keepBaseScore : 0.0;
            rf::KeeperAfterMove(m_keep, to - m_startPosition, o.scoreRatio, ratioAfter, o.scoreNoise);
            char b[300];
            std::snprintf(b, sizeof b, "%s; after it %.0f%% of the baseline%s", a.why.c_str(), 100.0 * ratioAfter,
                          m_keep.stopped ? (": " + m_keep.stopWhy).c_str() : "");
            done(true, to, "micro", b);
            return;
        }
        // A micro-REFINE: REFINE's probes, its correction capped by the
        // keeper's remaining room from the baseline.
        const int room = (std::max)(0, m_params.keeper.maxFromBaseline - std::abs(m_keep.applied));
        if (room < z.Half()) {
            m_keep.stopped = true;
            m_keep.stopWhy = "no room left inside the keeper's limit for a correction";
            done(true, m_startPosition, "stop", a.why + "; but " + m_keep.stopWhy);
            return;
        }
        Emit("[KEEP] %s\n", a.why.c_str());
        // Narrower than the button's REFINE: one zone each side, so between
        // runs the probes stay within a zone of the run's focus (the
        // take-up before them is the only larger travel, and it returns).
        const int savedCap = m_params.refineCap, savedEach = m_params.refineEach;
        m_params.refineCap = (std::min)(savedCap, room);
        m_params.refineEach = 1;
        m_runKeep = false;
        RunRefine(false);   // finishes the run itself; 198.6: the keeper never walks
        m_params.refineCap = savedCap;
        m_params.refineEach = savedEach;
        const RefineRec& rr = m_refineRec;
        const int moved = rr.end - rr.start;
        // REFINE itself undoes a correction that scores worse, so a move it
        // kept is booked as no worse.
        rf::KeeperAfterMove(m_keep, moved, o.scoreRatio, o.scoreRatio, o.scoreNoise);
        if (std::isfinite(rr.fitPos)) {
            // The refine's fit is a measurement of where best focus is now.
            const double sig = std::isfinite(rr.fitSigma) ? (std::max)(1.0, rr.fitSigma) : (double)z.steps;
            rf::KeeperObserve(m_keep, rr.fitPos - m_keepBaselinePos, sig * sig);
        }
        rec.kind = "refine"; rec.why = a.why + "; REFINE " + rr.decision + ": " + rr.why;
        rec.predicted = m_keep.x; rec.applied = m_keep.applied; rec.variance = m_keep.P;
        m_keepRec = rec;
    }

    // 2026-12-23: the button's fine-tune. The keeper's micro-REFINE
    // without the keeper: one zone each side, the correction capped at a
    // zone, no walk (RunRefine(false) also drops tonight's baseline, so
    // nothing widens the search). Focus that is already good stays put:
    // a fit inside half a zone moves nothing, and a correction that
    // scores worse is undone by REFINE itself.
    static int FineTuneCap(int refineCap, int zoneSteps) { return (std::max)(1, (std::min)(refineCap, zoneSteps)); }
    void RunFineTune() {
        refine::Zone z = refine::ResolveZone(10.0, 0, m_params.refineZoneSteps);
        const int savedCap = m_params.refineCap, savedEach = m_params.refineEach;
        const bool savedAsym = m_params.refineAsymFit;
        m_params.refineCap = FineTuneCap(savedCap, z.steps);
        m_params.refineEach = 1;
        m_params.refineAsymFit = false;   // its three-each-side probes are not a fine-tune
        Emit("[AF] fine-tune from pos=%d: probes one zone (%d steps) each side, a correction of at most %d steps, "
             "no walk; exposure and gain as the camera has them\n", m_startPosition, z.steps, m_params.refineCap);
        RunRefine(false);
        m_params.refineCap = savedCap;
        m_params.refineEach = savedEach;
        m_params.refineAsymFit = savedAsym;
    }

    // The Moon, or anything else that fills the frame: no disc, so no
    // coarse HFD sweep. The fine pass alone, round the start, wider.
    void RunFineOnly() {
        Emit("[AF] The target fills the frame: edge metric only, %d steps round %d\n",
             m_params.fineOnlySpan, m_startPosition);
        // Phase 145.5: the start's score, for the check at the end.
        int nStart = 0;
        const float startScore = ScoreHere(&nStart);
        Emit("[AF] Start pos=%d  edge=%.4f  (%d frames)\n", m_startPosition, startScore, nStart);
        float best = 0.0f;
        int endBest = -1;
        int fine = FineSweep(m_startPosition, m_params.fineOnlySpan, &best, &endBest);
        if (fine < 0 && endBest >= 0 && !m_abortFlag.load()) {
            Emit("[AF] Fine pass again, centred on %d\n", endBest);
            fine = FineSweep(endBest, m_params.fineOnlySpan, &best, nullptr);
        }
        if (fine < 0) {
            if (m_abortFlag.load() || MoveFailed() || !GoOneSided(m_startPosition)) {
                Finish(false, m_startPosition, 0.0f, 0.0f, MoveFailure());
                return;
            }
            Finish(false, m_startPosition, 0.0f, 0.0f,
                   "no bracketed peak on the edge metric - left at the start; "
                   "start nearer focus or on a sharper part of the surface");
            return;
        }
        m_diag.finePeak = fine;   // 155.4b
        m_diag.fineUsed = true;
        m_state.store(AFState::Moving);
        SetStatus("Moving to best focus...");
        if (!DriveFinal(fine)) {
            Finish(false, m_startPosition, 0.0f, 0.0f, MoveFailure());
            return;
        }
        int nFinal = 0;
        const float finalScore = ScoreHere(&nFinal);
        Emit("[AF] Fit pos=%d  edge=%.4f  (start %.4f)\n", fine, finalScore, startScore);

        // Phase 145.5: the planet path's rule. Worse than 0.8x the start:
        // measure the start again under the same sky; only if it is really
        // better is the fit wrong, otherwise the sky changed.
        if (startScore > 0.0f && nFinal > 0 && finalScore < 0.8f * startScore) {
            if (!DriveFinal(m_startPosition)) {
                Finish(false, m_startPosition, 0.0f, 0.0f, MoveFailure());
                return;
            }
            int nNow = 0;
            const float startNow = ScoreHere(&nNow);
            Emit("[AF] Re-measured start pos=%d now: %.4f (was %.4f); fit pos=%d: %.4f\n",
                 m_startPosition, startNow, startScore, fine, finalScore);
            if (nNow > 0 && finalScore < startNow * 0.95f) {
                char msg[160];
                sprintf_s(msg, "focus got worse on the surface (%.3f -> %.3f) - returned to the start",
                          startNow, finalScore);
                m_bestPosition.store(m_startPosition);
                m_bestSharpness.store(startNow);
                Finish(false, m_startPosition, startNow, startNow, msg);
                return;
            }
            Emit("[AF] The sky changed, not the focus: keeping pos=%d\n", fine);
            if (!DriveFinal(fine)) {
                Finish(false, m_startPosition, 0.0f, 0.0f, MoveFailure());
                return;
            }
            m_bestPosition.store(fine);
            m_bestSharpness.store(finalScore);
            Finish(true, fine, finalScore, startNow,
                   "edge metric only (the target fills the frame); the sky changed during it");
            return;
        }
        m_bestPosition.store(fine);
        m_bestSharpness.store(finalScore > 0.0f ? finalScore : best);
        Finish(true, fine, finalScore > 0.0f ? finalScore : best, startScore,
               "edge metric only (the target fills the frame)");
    }

    // ── Phase 161.3: CALIBRATE FOCUS ──────────────────────────
    //
    // Three measurements, each of which stands or falls alone, so a
    // night that allows only one still leaves a figure:
    //   1. Repeatability: the same step, approached the final way five
    //      times, scored on the edge metric each time.
    //   2. Slack: out the final way to a step on the SLOPE of the edge
    //      score, then back in small moves until the score answers.
    //   3. Scale: the half-flux diameter on both wings, far enough out
    //      that the blur has outgrown the target (FocusCalibration.h).
    // Every position is approached the final way, so the step numbers
    // mean one mirror position each. The focuser ends where it began.
    void RunCalibration() {
        const int dir = m_params.finalDir < 0 ? -1 : 1;
        const int S = m_startPosition;
        FocusCalibration cal;
        cal.position = S;
        std::string notes;
        auto note = [&](const std::string& n) { if (!notes.empty()) notes += "; "; notes += n; };
        auto fail = [&](const char* why) {
            cal.ok = false;
            cal.message = why;
            { std::lock_guard<std::mutex> lk(m_calMutex); m_cal = cal; }
            Finish(false, S, 0.0f, 0.0f, why);
        };
        auto inBounds = [&](int p) { return p >= m_params.minStepBound && p <= m_params.maxStepBound; };
        Emit("[CAL] Calibrating the focuser at pos=%d, finishing %s, overshoot %d\n", S,
             dir > 0 ? "outward" : "inward", Over());

        // ── 1. Repeatability ──────────────────────────────────
        SetStatus("Calibrating: repeatability...");
        std::vector<float> rep;
        for (int k = 0; k < 5; ++k) {
            if (!DriveFinal(S)) { fail(MoveFailure()); return; }
            int got = 0;
            const float e = ScoreHere(&got);
            if (got >= (std::max)(3, m_params.fineFrames / 2) && e > 0.0f) rep.push_back(e);
            Emit("[CAL] Repeat %d/5  pos=%d  edge=%.4f  (%d frames)\n", k + 1, S, e, got);
            if (m_abortFlag.load()) { fail("Aborted by user"); return; }
        }
        if (rep.size() < 3) { fail("the edge score could not be read at the start: is the target in the frame?"); return; }
        const float base0 = ScorePercentile(rep, 0.5f);
        float lo = rep[0], hi = rep[0];
        for (float v : rep) { lo = (std::min)(lo, v); hi = (std::max)(hi, v); }
        cal.haveRepeat = true;
        cal.repeats = (int)rep.size();
        cal.repeatScatterPct = base0 > 0 ? 100.0 * (hi - lo) / base0 : 0.0;
        const float sigmaRel = base0 > 0 ? (hi - lo) / (2.0f * base0) : 0.1f;   // half the spread
        Emit("[CAL] Repeatability: edge %.4f, spread %.1f%% over %d approaches\n", base0,
             cal.repeatScatterPct, cal.repeats);

        // The half-flux diameter at focus, for the wings to grow from.
        const float h0 = HfdHere(3);
        cal.hfdAtFocusPx = h0;

        // ── 2. Slack ──────────────────────────────────────────
        // Outward (the final way) in growing steps to where the edge
        // score has fallen to about 0.6 of its top: on the slope, where a
        // small move of the mirror shows.
        SetStatus("Calibrating: the knob's slack...");
        int P = S;
        float eP = base0, ePrev = base0;
        int   pPrev = S;
        bool onSlope = false;
        for (int d = 25; d <= 6400; d *= 2) {
            const int p = S + dir * d;
            if (!inBounds(p)) break;
            if (!GoDirect(p)) { fail(MoveFailure()); return; }
            int got = 0;
            const float e = ScoreHere(&got);
            Emit("[CAL] Out %d  pos=%d  edge=%.4f\n", d, p, e);
            if (got < 3) break;
            pPrev = P; ePrev = eP;
            P = p; eP = e;
            if (e < 0.7f * base0) { onSlope = (e > 0.1f * base0); break; }
        }
        if (onSlope) {
            const double slope = std::fabs((double)(ePrev - eP)) / (std::max)(1, std::abs(P - pPrev));
            const float  thr = (std::max)(3.0f * sigmaRel * eP, 0.08f * eP);
            std::vector<int> travel;
            std::vector<float> score;
            const int limit = (std::min)(4000, (std::max)(600, 3 * Over()));
            int t = 0;
            while (t < limit && !m_abortFlag.load()) {
                t += (t < 300) ? 10 : (t < 1000 ? 25 : 50);
                const int p = P - dir * t;
                if (!inBounds(p)) break;
                if (!GoDirect(p)) { fail(MoveFailure()); return; }
                int got = 0;
                const float e = ScoreHere(&got);
                if (got < 3) break;
                travel.push_back(t);
                score.push_back(e);
                // Two readings out of the band: it has answered.
                const size_t n = score.size();
                if (n >= 2 && std::fabs(score[n - 1] - eP) > thr && std::fabs(score[n - 2] - eP) > thr) break;
            }
            if (m_abortFlag.load()) { fail("Aborted by user"); return; }
            const SlackFit sf = SlackFromProbes(travel, score, eP, thr, slope);
            if (sf.found) {
                cal.haveSlack = true;
                cal.slackSteps = sf.steps;
                Emit("[CAL] Slack: %.0f steps (the score answered after %d of reversal; threshold %.4f)\n",
                     sf.steps, travel.empty() ? 0 : travel.back(), thr);
            } else {
                cal.slackAtLeast = sf.probedTo;
                note("the slack is more than the reversal probed");
                Emit("[CAL] Slack: no answer within %.0f steps of reversal\n", sf.probedTo);
            }
        } else {
            note("the edge score did not fall enough on the way out to measure the slack");
            Emit("[CAL] Slack not measured: no slope found within reach\n");
        }

        // ── 3. Scale, from the wings ──────────────────────────
        SetStatus("Calibrating: steps to defocus...");
        if (h0 > 0.0f) {
            // How far out before the blur has outgrown the target.
            if (!DriveFinal(S)) { fail(MoveFailure()); return; }
            int R = 0;
            for (int d = 100; d <= 12800; d *= 2) {
                const int p = S + dir * d;
                if (!inBounds(p) || !inBounds(S - dir * 2 * d)) break;
                if (!GoDirect(p)) { fail(MoveFailure()); return; }
                const float h = HfdHere(3);
                Emit("[CAL] Reach %d  pos=%d  hfd=%.1f px (focus %.1f)\n", d, p, h, h0);
                if (h <= 0.0f) break;                 // the target left the measure
                if (h >= (float)kWingMinGrowth * h0) { R = d; break; }
            }
            if (R > 0) {
                std::vector<int> wp;
                std::vector<float> wh;
                const double f[4] = {1.0, 4.0 / 3.0, 5.0 / 3.0, 2.0};
                wp.push_back(S); wh.push_back(h0);
                // Both wings travelling the final way: the far wing from
                // its far end inward-to-focus, the near wing outward.
                std::vector<int> order;
                for (int k = 3; k >= 0; --k) order.push_back(S - dir * (int)std::lround(R * f[k]));
                for (int k = 0; k < 4; ++k)  order.push_back(S + dir * (int)std::lround(R * f[k]));
                bool first = true;
                for (int p : order) {
                    if (!inBounds(p)) continue;
                    if (first || p == S + dir * R) {
                        // Slack taken up the final way before each wing,
                        // and AE's turn: each wing is a different light.
                        if (!DriveFinal(p)) { fail(MoveFailure()); return; }
                        if (!ExposureTurn()) { fail("Aborted by user"); return; }
                        first = false;
                    } else if (!GoDirect(p)) { fail(MoveFailure()); return; }
                    const float h = HfdHere(3);
                    Emit("[CAL] Wing  pos=%d  hfd=%.1f px\n", p, h);
                    if (h > 0.0f) { wp.push_back(p); wh.push_back(h); }
                    if (m_abortFlag.load()) { fail("Aborted by user"); return; }
                }
                const WingFit wf = FitWings(wp, wh);
                if (wf.ok) {
                    cal.haveScale = true;
                    cal.hfdPxPerStep = wf.hfdPxPerStep;
                    cal.leftSlope = wf.leftSlope;
                    cal.rightSlope = wf.rightSlope;
                    cal.wingPoints = wf.nLeft + wf.nRight;
                    cal.wingReach = 2 * R;
                    Emit("[CAL] Scale: HFD grows %.5f px a step (wings %.5f and %.5f, %d points, "
                         "lines cross at %.0f, start %d)\n", wf.hfdPxPerStep, wf.leftSlope, wf.rightSlope,
                         cal.wingPoints, wf.crossing, S);
                } else {
                    note(std::string("steps to defocus not measured: ") + wf.why);
                    Emit("[CAL] Scale not measured: %s\n", wf.why);
                }
            } else {
                note("steps to defocus not measured: the half-flux diameter did not grow by half within reach");
            }
        } else {
            note("steps to defocus not measured: no half-flux diameter at the start (a target that fills the frame has none)");
        }

        // ── Back to where it began ────────────────────────────
        SetStatus("Calibrating: returning to focus...");
        if (!DriveFinal(S)) { fail(MoveFailure()); return; }
        {
            int got = 0;
            const float e = ScoreHere(&got);
            if (got >= 3 && base0 > 0) cal.returnRatio = e / base0;
            Emit("[CAL] Back at pos=%d  edge=%.4f (was %.4f)\n", S, e, base0);
            if (cal.returnRatio > 0 && cal.returnRatio < 0.8)
                note("the image was softer on return than at the start: the sky changed, or the focuser does not repeat");
        }
        cal.ok = cal.haveScale || cal.haveSlack;
        cal.message = notes;
        { std::lock_guard<std::mutex> lk(m_calMutex); m_cal = cal; }
        m_bestPosition.store(S);
        if (cal.ok) Finish(true, S, cal.returnRatio > 0 ? base0 * (float)cal.returnRatio : base0, base0, notes.c_str());
        else        Finish(false, S, 0.0f, 0.0f, notes.empty() ? "nothing could be measured" : notes.c_str());
    }

    // The half-flux diameter here, in pixels, from n fresh analyses (the
    // coarse score is 1000/HFD). 0 when none arrived.
    float HfdHere(int n) {
        Sleep(m_params.settleMs);
        ArmSamples(n);
        WaitForSamples(n, 4000 + 2000 * n);
        DisarmSamples();
        std::vector<float> got;
        { std::lock_guard<std::mutex> lk(m_sharpnessMutex); got = m_sharpnessSamples; }
        const float sc = ScorePercentile(got, 0.5f);
        return sc > 0.0f ? 1000.0f / sc : 0.0f;
    }

    // AE's turn where the focuser already is (see SettleExposure). False
    // only on an abort.
    bool ExposureTurn() {
        if (m_params.exposureWindowMs <= 0) return true;
        Sleep(m_params.settleMs);
        m_aeSettled.store(false);
        m_aeWindow.store(true);
        const auto start = std::chrono::steady_clock::now();
        while (!m_aeSettled.load() && !m_abortFlag.load()) {
            const auto waited = std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - start).count();
            if (waited > m_params.exposureWindowMs) break;
            Sleep(16);
        }
        m_aeWindow.store(false);
        return !m_abortFlag.load();
    }

    // Phase 145.5: settle, then the edge metric's percentile here.
    // 2026-12-13: the error in three parts, from the last fine fit and
    // what the app knows of the focuser and the optics.
    FocusUncertainty Uncertainty() const {
        FocusUncertainty u;
        u.statSteps = m_fineError;
        u.stat95Steps = m_fineError95;
        if (m_params.mechRepeatSteps >= 0.0) {
            u.mechSteps = m_params.mechRepeatSteps;
            u.mechSource = "rig.ini FocuserRepeatSteps";
        }
        if (m_params.umPerStep > 0.0) {
            u.umPerStep = m_params.umPerStep;
            u.umRel = m_params.umPerStepRel;
            u.umSource = m_params.umPerStepSource.empty() ? "set by the app" : m_params.umPerStepSource;
        }
        return u;
    }

    // 2026-12-13: batchOf, when given, gets each frame's batch, and the
    // frames come in `batches` batches fineBatchGapMs apart (1: one burst).
    float ScoreHere(int* n, std::vector<float>* all = nullptr, std::vector<int>* batchOf = nullptr,
                    int batches = 1) {
        Sleep(m_params.settleMs);
        std::vector<float> got;
        std::vector<int> bof;
        batches = (std::max)(1, (std::min)(batches, m_params.fineFrames / 3));
        const int per = (m_params.fineFrames + batches - 1) / batches;
        for (int b = 0; b < batches; ++b) {
            if (b > 0) {
                if (m_abortFlag.load()) break;
                Sleep((DWORD)(std::max)(0, m_params.fineBatchGapMs));
            }
            { std::lock_guard<std::mutex> lk(m_fastMutex); m_fastScores.clear(); m_fastPeaks.clear(); }
            m_fastNotBeforeUs.store(Timestamp::Now());   // 161.1: frames from now on
            const int want = batches == 1 ? m_params.fineFrames : per;
            m_fastNeeded.store(want);
            WaitForFast(want, (std::max)(6000, want * 250));
            m_fastNeeded.store(0);
            std::vector<float> part;
            { std::lock_guard<std::mutex> lk(m_fastMutex); part = m_fastScores; }
            for (float v : part) { got.push_back(v); bof.push_back(b); }
        }
        if (n) *n = (int)got.size();
        if (all) *all = got;
        if (batchOf) *batchOf = bof;
        // 155.4b: the frames' spread at this point, relative to their
        // median: half the 16th-84th percentile range (a robust sigma).
        // It is the edge metric's noise floor, measured where it is used.
        {
            const float med = ScorePercentile(got, 0.5f);
            m_lastSpread = (got.size() >= 3 && med > 0.0f)
                ? 0.5f * (ScorePercentile(got, 0.84f) - ScorePercentile(got, 0.16f)) / med : 0.0f;
        }
        return ScorePercentile(got, m_params.finePercentile);
    }

    // To `to`, the last travel the final way with the slack taken up.
    bool DriveFinal(int to) {
        const int dir = m_params.finalDir < 0 ? -1 : 1;
        if (Over() > 0) {
            int from = to - dir * Over();
            from = (std::max)(m_params.minStepBound, (std::min)(m_params.maxStepBound, from));
            if (!GoDirect(from)) return false;
        }
        return GoDirect(to);
    }

    // ── Phase 161.0a: a move that is checked ──────────────────
    // Accepted by the focuser, finished, and stopped where it was sent.
    // Anything else stops the motor and leaves the reason in
    // MoveFailure(). Before this, a refused move went unnoticed (its
    // sample was credited to a step the focuser never reached) and a
    // timed-out one was left running.
    bool GoDirect(int pos)   { return Go(pos, false); }
    bool GoOneSided(int pos) { return Go(pos, true); }
    bool Go(int pos, bool oneSided) {
        if (m_abortFlag.load()) return false;
        // The sweep's own bound: the focuser's range, and the travel guard
        // measured from where the sweep started (set in Start). Inside
        // it, a hop is not held to the guard a second time, so a move
        // from one side of the span to the other is not refused half way.
        if (pos < m_params.minStepBound || pos > m_params.maxStepBound) {
            char b[160];
            sprintf_s(b, "autofocus would not move to %d: outside %d to %d, the span allowed "
                         "round its start", pos, m_params.minStepBound, m_params.maxStepBound);
            m_moveError = b;
            Emit("[AF] %s\n", b);
            return false;
        }
        // Phase 161.0b: with this run's stop generation, so a move sent
        // after any Stop() (an abort, the panel's STOP, the emergency
        // stop) is refused by the focuser itself and the motor stays put.
        const bool sent = m_focuser->MoveInSequence(m_stopGen, pos, oneSided);
        if (!sent) {
            m_moveError = "the focuser refused a move: " + m_focuser->LastRefusal();
            Emit("[AF] move to %d refused: %s\n", pos, m_focuser->LastRefusal().c_str());
            return false;
        }
        if (!WaitForMove()) {
            // Stalled, over the cap, or aborted: the motor may still be
            // turning (an abort can land just before this move is sent).
            m_focuser->Stop();
            return false;
        }
        int at = 0;
        if (!m_focuser->TryGetPosition(at)) {
            m_focuser->Stop();
            m_moveError = "the focuser's position could not be read after a move";
            return false;
        }
        if (std::abs(at - pos) > kArrivalToleranceSteps) {
            m_focuser->Stop();
            char b[120];
            sprintf_s(b, "the focuser stopped at %d, not %d", at, pos);
            m_moveError = b;
            Emit("[AF] %s\n", b);
            return false;
        }
        return true;
    }
    // Phase 161.2: how far past, before coming back the final way.
    int  Over() const { return m_params.overshoot > 0 ? m_params.overshoot : m_params.backlash; }
    bool MoveFailed() const { return !m_moveError.empty(); }
    // Why the sweep is ending: the operator's abort, or the move.
    const char* MoveFailure() const {
        if (m_abortFlag.load()) return "Aborted by user";
        return m_moveError.empty() ? "the focuser did not complete a move" : m_moveError.c_str();
    }

    // Phase 161: to `at` the final way, then AE's turn. False only when
    // the move failed or the operator aborted; AE not settling in time is
    // said and the fine pass goes on with the exposure it has.
    bool SettleExposure(int at) {
        if (m_params.exposureWindowMs <= 0) return true;
        if (!DriveFinal(at)) return false;
        Sleep(m_params.settleMs);
        SetStatus("Auto-exposure at the coarse focus...");
        m_aeSettled.store(false);
        m_aeWindow.store(true);
        const auto start = std::chrono::steady_clock::now();
        long long waited = 0;
        while (!m_aeSettled.load() && !m_abortFlag.load()) {
            waited = std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - start).count();
            if (waited > m_params.exposureWindowMs) break;
            Sleep(16);
        }
        const bool settled = m_aeSettled.load();
        m_aeWindow.store(false);
        if (m_abortFlag.load()) return false;
        Emit("[AF] AE at the coarse focus pos=%d: %s after %.1f s; held again for the fine pass\n",
             at, settled ? "settled" : "not settled, going on", waited / 1000.0);
        return true;
    }

    bool WaitForFast(int count, int timeoutMs) {
        const auto start = std::chrono::steady_clock::now();
        while (true) {
            if (m_abortFlag.load()) return false;
            {
                std::lock_guard<std::mutex> lk(m_fastMutex);
                if ((int)m_fastScores.size() >= count) return true;
            }
            const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - start).count();
            if (elapsed > timeoutMs) return false;
            Sleep(16);
        }
    }

    // ── Phase 161.1: a collection window ──────────────────────
    // The three vectors are shared with the thread that submits, so they
    // are cleared under their mutex (they were cleared bare, on the
    // strength of the gate being shut). A window takes scores only from
    // frames taken after it opened.
    void ClearSamples() {
        std::lock_guard<std::mutex> lk(m_sharpnessMutex);
        m_sharpnessSamples.clear();
        m_centValidSamples.clear();
        m_centPeakSamples.clear();
    }
    void ArmSamples(int n) {
        ClearSamples();
        m_notBeforeUs.store(Timestamp::Now());
        m_samplesNeeded.store(n);
    }
    void DisarmSamples() { m_samplesNeeded.store(0); }

    bool WaitForSamples(int count, int timeoutMs) {
        auto start = std::chrono::steady_clock::now();
        while (true) {
            if (m_abortFlag.load()) return false;
            {
                m_sharpnessMutex.lock();
                int have = (int)m_sharpnessSamples.size();
                m_sharpnessMutex.unlock();
                if (have >= count) return true;
            }
            auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - start).count();
            if (elapsed > timeoutMs) return false;
            Sleep(16);  // ~1 frame at 60fps
        }
    }

    // The sink when main.cpp installs one, which reaches the log file;
    // otherwise CoreLog (Phase 155), so a line is never written twice.
    void Emit(const char* fmt, ...) {
        char buf[320];
        va_list a; va_start(a, fmt);
        vsnprintf(buf, sizeof(buf), fmt, a);
        va_end(a);
        if (m_logSink) m_logSink(buf);
        else raduk::core::CoreLog("%s", buf);
    }

    void SetStatus(const char* msg) {
        std::lock_guard<std::mutex> lk(m_statusMutex);
        m_statusText = msg;
        raduk::core::CoreLog("[AF] %s\n", msg);
    }

    void Finish(bool success, int finalPos, float finalSharp,
                float startSharp, const char* msg) {
        AFResult result;
        result.success       = success;
        result.bestPosition  = finalPos;
        result.bestSharpness = finalSharp;
        result.startPosition = m_approachFrom >= 0 ? m_approachFrom : m_startPosition;   // 198.5
        result.improvement   = finalSharp - startSharp;
        result.errorSteps    = success ? m_fineError : -1.0f;
        result.errorSteps95  = success ? m_fineError95 : -1.0f;
        result.message       = msg ? msg : "";
        if (m_approachFrom >= 0) {   // 198.5: REFINE after the approach
            char b[96];
            sprintf_s(b, "focus from far (from %d, handed over at %d), then ", m_approachFrom, m_startPosition);
            result.message = b + result.message;
        }
        if (success && m_fineError >= 0.0f) {
            const FocusUncertainty u = Uncertainty();
            result.fineConfident = m_fineConfident;
            result.mechSteps     = (float)u.mechSteps;
            result.umPerStep     = (float)u.umPerStep;
            result.umPerStepRel  = (float)u.umRel;
            result.uncertainty   = u.Text();
            Emit("[AF] Error, in three parts: %s\n", result.uncertainty.c_str());
        }

        if (success) {
            char buf[128];
            sprintf_s(buf, "Focus: pos=%d  sharp=%.1f%%  +%.1f%%",
                      finalPos, finalSharp, result.improvement);
            SetStatus(buf);
            raduk::core::CoreLog("[AF] SUCCESS: pos=%d  sharp=%.1f%%  improvement=+%.1f%%\n",
                   finalPos, finalSharp, result.improvement);
        } else {
            SetStatus(msg ? msg : "Failed");
            raduk::core::CoreLog("[AF] FAILED: %s\n", msg ? msg : "unknown");
        }

        m_aeWindow.store(false);
        // Phase 161.1: the result is handed over BEFORE the state says the
        // routine is done. The other way round left a moment when it was
        // neither running nor reported, in which a caller polling for the
        // end (Autorun) could read a failed sweep as a finished one.
        if (m_onComplete) m_onComplete(result);
        m_state.store(success ? AFState::Complete : AFState::Failed);
    }

    // ── Members ───────────────────────────────────────────────
    EAFFocuser*      m_focuser   = nullptr;
    AutofocusParams  m_params;       // this run's, bounds narrowed in Start
    AutofocusParams  m_baseParams;   // as set
    std::string      m_moveError;    // scan thread only (and Start, before it)
    unsigned         m_stopGen = 0;  // the focuser's stop generation when this run began
    float            m_fineError = -1.0f;   // 161.4: the last fine fit's error bar, steps, 68% (scan thread)
    float            m_fineError95 = -1.0f; // 2026-12-14: and its 95% bar
    bool             m_fineConfident = false;   // 2026-12-13: that fit passed its gates
    // Phase 161.3.
    bool             m_calibrate = false;       // the next Start() is a calibration
    bool             m_runCalibration = false;  // this run is one
    // 2026-12-06: RUNS' trim.
    bool             m_trimNext = false;        // the next Start() is a trim
    bool             m_runTrim = false;         // this run is one
    bool             m_refineNext = false;      // 198.1: the next Start() is a REFINE
    bool             m_fineTuneNext = false;    // 2026-12-23: and a fine-tune (the button)
    bool             m_runFineTune = false;
    std::mutex       m_baseMx;
    RefineBaseline   m_refineBaselineNext;      // 198.6: read once by the next REFINE
    bool             m_runRefine = false;       // this run is one
    RefineRec        m_refineRec;
    // Phase 198.5: focus from far.
    bool             m_approachNext = false;
    bool             m_runApproach = false;
    int              m_approachFrom = -1;        // where the approach began, once it hands over
    ApproachRec      m_approachRec;
    // Phase 198.2: the keeper. Its state lives across the runs of one
    // sequence (the scan thread is the only writer; a new Start joins the
    // previous thread first).
    bool             m_keepNext = false;
    bool             m_runKeep = false;
    int              m_keepBaselinePosNext = -1;
    int              m_keepBaselinePos = -1;     // the sequence the state belongs to
    double           m_keepBaseScore = 0.0, m_keepBasePeak = 0.0;
    refine::KeeperState m_keep;
    KeepRec          m_keepRec;
    int              m_trimBaseline = -1;
    mutable std::mutex m_calMutex;
    FocusCalibration m_cal;

    std::function<void(const char*)> m_logSink;
    std::thread      m_thread;
    std::atomic<bool>      m_abortFlag{false};
    std::atomic<AFState>   m_state{AFState::Idle};
    std::atomic<int>       m_currentStep{0};
    std::atomic<int>       m_bestPosition{0};
    std::atomic<int>       m_measuredBacklash{-1};
    std::atomic<float>     m_bestSharpness{0.0f};
    std::atomic<float>     m_pendingSharpness{-1.0f};
    std::atomic<int>       m_samplesNeeded{0};
    // Phase 161.1: a window takes frames from this time on (Timestamp::Now).
    std::atomic<uint64_t>  m_notBeforeUs{0};
    std::atomic<uint64_t>  m_fastNotBeforeUs{0};
    std::atomic<int>       m_staleDropped{0};
    std::atomic<float>     m_fineRegionHfd{0.0f};   // phase 161.5b

    int              m_startPosition = 0;
    std::vector<AFSample>  m_samples;
    AFDiagnostics          m_diag;          // 155.4b: the sweep's thread only
    float                  m_lastSpread = 0.0f;

    // Sharpness sample accumulator — written by main thread, read by scan thread
    mutable std::mutex     m_sharpnessMutex;
    std::vector<float>     m_sharpnessSamples;
    // Set when the sweep did not bracket focus, so the caller can say so
    // instead of reporting a bare success at whatever end it stopped on.
    bool                   m_notBracketed = false;
    std::vector<char>      m_centValidSamples;   // diagnostic
    std::vector<int>       m_centPeakSamples;    // diagnostic

    // Phase 145.
    bool                   m_fineOnly = false;
    std::atomic<int>       m_fastNeeded{0};
    std::atomic<bool>      m_aeWindow{false};    // phase 161: AE's turn
    std::atomic<bool>      m_aeSettled{false};
    mutable std::mutex     m_fastMutex;
    std::vector<float>     m_fastScores;
    std::vector<int>       m_fastPeaks;     // 198.1, under m_fastMutex

    mutable std::mutex     m_statusMutex;
    std::string            m_statusText;

    std::function<void(AFResult)> m_onComplete;
};

} // namespace raduk::core
