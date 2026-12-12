#pragma once
// ============================================================
//  AutofocusController -- Phase 153.1: autofocus's wiring, out of main.cpp
//
//  What main.cpp did round AutofocusRoutine, moved here unchanged in
//  behaviour so it can be tested:
//    - The button (phase 139.3): when the readiness check says NOT NOW,
//      the first press asks for a second within 5 s instead of refusing.
//    - Starting (phase 112): AE to AUTO, the camera section shown, and
//      the sweep held until AE has settled, a recording has started, or
//      AF_AE_SETTLE_LIMIT_S has passed.
//    - The Moon path (phase 145.3): a target that fills the frame gets
//      the edge metric's fine pass alone.
//    - AE between the stages (phase 161): released at the coarse focus,
//      held again for the fine pass.
//    - Aborting, and the quiet cancel the emergency paths use.
//    - The completion messages, the panel's and the session log's,
//      delivered on the frame loop's thread (phase 161.1).
//    - 2026-12-12: a warning with them when AE is still in AUTO after a
//      run that turned it on. Autofocus does not put exposure back (the
//      owner's choice), so AE goes on changing exposure and gain until a
//      recording holds it; on 2026-12-11 a Saturn run after a REFINE was
//      likely recorded at settings AE had moved.
//
//  The panel and the session log are reached through hooks (as
//  ProfileApplyHooks does), the log through IUiSink, and time through
//  IClock. A template over the routine and the AE assistant, so a test
//  drives it with fakes; the app uses AutofocusRoutine and
//  AutoExposureAssistant.
// ============================================================

#include <cstdio>
#include <atomic>
#include <functional>
#include <mutex>
#include <string>

#include "../core/IFocuser.h"
#include "../core/FocusCalibration.h"   // phase 161.3
#include "Clock.h"
#include "UiSink.h"

namespace raduk::app {

// What the controller changes outside itself.
struct AutofocusHooks {
    std::function<void(bool)>               running;          // the AUTO FOCUS button's state
    std::function<void(const std::string&)> status;           // the autofocus status line (UTF-8)
    std::function<void()>                   showAutoExposure; // CAMERA open, AE shown as AUTO
    std::function<void(const std::string&)> session;          // a Focuser line in the session log
    std::function<void()>                   failed;           // a sweep failed (Autorun reads it)
    // Phase 161.3: a calibration run ended (measured or not). The app
    // works out the optics and appends the block to focus_calibration.ini.
    std::function<void(const raduk::core::FocusCalibration&)> calibrated;
    // 2026-11-15: a sweep succeeded and left the focuser at its best fit.
    // The focus readout takes its reference from the next live readings.
    std::function<void()>                   succeeded;
    // 2026-11-24 (RUNS baseline): every sweep's ending with its position,
    // success or not, so a sequence can judge it against its baseline.
    std::function<void(bool ok, int pos)>   outcome;
};

template <class Routine, class Ae>
class AutofocusControllerT {
public:
    static constexpr double kConfirmWindowSec = 5.0;

    AutofocusControllerT(Routine& af, Ae& ae, raduk::core::IFocuser& focuser,
                         const IClock& clock, IUiSink& ui, double aeSettleLimitSec)
        : m_af(af), m_ae(ae), m_focuser(focuser), m_clock(&clock), m_ui(&ui),
          m_settleLimit(aeSettleLimitSec) {}

    void SetHooks(AutofocusHooks h) { m_hooks = std::move(h); }
    const AutofocusHooks& Hooks() const { return m_hooks; }
    void SetClock(const IClock& c)  { m_clock = &c; }
    // 2026-11-24: the next sweep is centred here rather than where the
    // focuser happens to be (RUNS: the owner's baseline). One sweep only.
    void CentreNextSweepAt(int pos) { m_centreNext = pos; }
    void SetUi(IUiSink& u)          { m_ui = &u; }

    // Autofocus is sweeping, or waiting for AE before it does.
    // Phase 161.1: or finished, with the result not yet delivered. Busy
    // must not read false before the hooks (the button, the status line,
    // Autorun's "failed") have run.
    bool Busy() const { return m_af.IsRunning() || m_waitingForAE || m_resultPending.load(); }
    bool WaitingForAE() const { return m_waitingForAE; }

    // The AUTO FOCUS button. `ready`/`why` are the readiness check's.
    void Press(bool start, bool ready, const std::string& why) {
        if (!start) {
            Line("[AF] Abort requested\n");
            Abort();
            return;
        }
        const double now = m_clock->Now();
        if (!ready && m_focuser.IsOpen() && now > m_confirmUntil) {
            m_confirmUntil = now + kConfirmWindowSec;
            Status("Not now: " + why + ". Press again within 5 s to focus anyway");
            Line("[AF] Not ready (" + why + "): asked for a second press\n");
            return;
        }
        if (!ready) Line("[AF] Started although not ready (" + why + "): the owner pressed twice\n");
        m_confirmUntil = now - 1.0;
        Start();
    }

    // Every way of starting autofocus comes here (the button, Autorun,
    // a remote command): AE to AUTO, then the sweep once it has settled.
    void Start() {
        if (!m_focuser.IsOpen()) {
            Status("No focuser connected");
            return;
        }
        // Phase 157.0e: a sweep is a run of absolute positions, and the
        // focuser's number is in doubt. Refused here, with both numbers,
        // rather than one refused move at a time.
        if (!m_focuser.PositionTrusted()) {
            const std::string why = m_focuser.TrustProblem();
            m_calibrate = false;
            Status("Autofocus not started: " + why);
            Session("AutoFocus not started: " + why);
            Line("[AF] Not started: " + why + "\n");
            if (m_hooks.failed) m_hooks.failed();
            NotStarted();
            return;
        }
        if (m_hooks.showAutoExposure) m_hooks.showAutoExposure();
        m_ae.SetEnabled(true);
        m_ae.SetAuto(true);
        m_aeTurnedOn = true;   // 2026-12-12: the completion warns if it is still on
        if (m_hooks.running) m_hooks.running(true);
        Status("AE AUTO on: settling exposure before focus");
        Line("[AF] AE AUTO on; waiting for it to settle before the sweep\n");
        m_waitingForAE = true;
        m_waitStart = m_clock->Now();
    }

    // 2026-12-06: RUNS' refocus, a trim (core/FocusTrim.h). Not Start():
    // no AE change and no wait for it. Exposure is what the owner set for
    // the run, and AE is held while the trim runs (ExposureHold), so the
    // points are compared under one exposure. Never moves further than the
    // routine's trimMaxFromBaseline from `baseline`.
    void StartTrim(int baseline) {
        if (!m_focuser.IsOpen()) { Status("No focuser connected"); NotStarted(); return; }
        if (!m_focuser.PositionTrusted()) {
            const std::string why = m_focuser.TrustProblem();
            Status("Focus trim not started: " + why);
            Line("[AF] Trim not started: " + why + "\n");
            if (m_hooks.failed) m_hooks.failed();
            NotStarted();
            return;
        }
        int pos = 0;
        if (!m_focuser.TryGetPosition(pos)) {
            Status("The focuser's position could not be read: trim not started");
            Line("[AF] Trim not started: the focuser's position could not be read\n");
            if (m_hooks.failed) m_hooks.failed();
            NotStarted();
            return;
        }
        m_centreNext = -1;
        if (m_hooks.running) m_hooks.running(true);
        char b[160];
        std::snprintf(b, sizeof(b), "[AF] RUNS trim from pos=%d, baseline %d: small steps only, exposure held\n",
                      pos, baseline);
        Line(b);
        Status("Trimming focus (small steps), exposure held");
        if (!m_af.StartTrim(pos, baseline)) {
            if (m_hooks.running) m_hooks.running(false);
            Status("Focus trim could not start");
            Line("[AF] Trim not started: the routine refused (already running, or no focuser)\n");
            if (m_hooks.failed) m_hooks.failed();
            NotStarted();
        }
    }

    // Phase 198.2: RUNS' in-run focus keeper, in place of the trim when
    // AUTO FOCUS is in REFINE mode. Exposure is the run's and is held.
    // One look (and at most one micro move or micro-REFINE) between runs.
    void StartKeep(int baseline) {
        if (!m_focuser.IsOpen()) { Status("No focuser connected"); NotStarted(); return; }
        if (!m_focuser.PositionTrusted()) {
            const std::string why = m_focuser.TrustProblem();
            Status("Focus keeper not started: " + why);
            Line("[KEEP] Not started: " + why + "\n");
            if (m_hooks.failed) m_hooks.failed();
            NotStarted();
            return;
        }
        int pos = 0;
        if (!m_focuser.TryGetPosition(pos)) {
            Status("The focuser's position could not be read: keeper not started");
            Line("[KEEP] Not started: the focuser's position could not be read\n");
            if (m_hooks.failed) m_hooks.failed();
            NotStarted();
            return;
        }
        m_centreNext = -1;
        if (m_hooks.running) m_hooks.running(true);
        Status("Keeping focus between runs, exposure held");
        if (!m_af.StartKeep(pos, baseline)) {
            if (m_hooks.running) m_hooks.running(false);
            Status("Focus keeper could not start");
            Line("[KEEP] Not started: the routine refused (already running, or no focuser)\n");
            if (m_hooks.failed) m_hooks.failed();
            NotStarted();
        }
    }

    // Phase 161.3: CALIBRATE FOCUS. The same way in as autofocus (AE on,
    // settled, then held), because auto-exposure is part of anything
    // that sweeps the focuser; what starts when AE is done is the
    // calibration run, not a sweep. From a position already in focus.
    void StartCalibration() {
        m_calibrate = true;
        Start();
        if (!m_waitingForAE) m_calibrate = false;   // no focuser: nothing started
        else Status("AE AUTO on: settling exposure before calibrating the focuser");
    }
    bool Calibrating() const { return m_calibrate; }

    // Phase 198.1: what the AUTO FOCUS button (and Autorun, and a remote
    // command) runs once AE has settled: REFINE, autofocus for a planet
    // that is already in focus (the owner's MVP1, 2026-12-06), or the old
    // wide sweep. rig.ini AutofocusMode=refine|sweep; the app sets it.
    void SetRefineMode(bool on) { m_refine = on; }
    bool RefineMode() const { return m_refine; }

    // The user's abort: the panel says so.
    void Abort() {
        m_waitingForAE = false;
        m_aeTurnedOn = false;
        if (!m_af.IsRunning()) m_calibrate = false;   // aborted while still waiting for AE
        m_af.Abort();
        if (m_hooks.running) m_hooks.running(false);
        Status("Aborted");
    }

    // The emergency paths' stop: no message of its own.
    void Cancel() {
        m_waitingForAE = false;
        m_aeTurnedOn = false;
        m_af.Abort();
    }

    // From the 500 ms readout, after AE's tick. Starts the sweep once AE
    // is done or plainly will not be. Returns whether it started one.
    bool Tick(bool recording, bool targetFillsFrame, bool fineStageEnabled) {
        if (!m_waitingForAE) return false;
        const double waited = m_clock->Now() - m_waitStart;
        const bool settled = m_ae.Settled();
        if (!(settled || recording || waited >= m_settleLimit)) return false;
        m_waitingForAE = false;
        // Phase 161.0a: the sweep is centred on this, so it must be a
        // position that was read, not the last one remembered or 0.
        int pos = 0;
        if (!m_focuser.TryGetPosition(pos)) {
            if (m_hooks.running) m_hooks.running(false);
            m_calibrate = false;
            Status("The focuser's position could not be read: autofocus not started");
            Session("AutoFocus not started: the focuser's position could not be read");
            Line("[AF] Not started: the focuser's position could not be read\n");
            if (m_hooks.failed) m_hooks.failed();
            NotStarted();
            return false;
        }
        char b[160];
        if (m_centreNext >= 0 && !m_calibrate) {
            std::snprintf(b, sizeof(b), "[AF] centred on the RUNS baseline %d (the focuser is at %d)\n",
                          m_centreNext, pos);
            Line(b);
            pos = m_centreNext;
        }
        m_centreNext = -1;
        std::snprintf(b, sizeof(b), "[AF] AE %s after %.1fs; V-curve scan from pos=%d\n",
                      settled ? "settled" : "not settled, going anyway", waited, pos);
        Line(b);
        if (m_calibrate) {
            // Phase 161.3: the calibration run, from here.
            std::snprintf(b, sizeof(b), "Focuser calibration: starting at pos=%d", pos);
            Session(b);
            Status("Calibrating the focuser (a few minutes), AE held between its measurements");
            Line("[CAL] calibration run started through the autofocus controller\n");
            if (!m_af.StartCalibration(pos)) {
                m_calibrate = false;
                if (m_hooks.running) m_hooks.running(false);
                Status("The focuser calibration could not start");
                if (m_hooks.failed) m_hooks.failed();
                return false;
            }
            return true;
        }
        if (m_refine) {
            // Phase 198.1: REFINE from where the focuser is. Exposure was
            // just settled for the focused planet, inside its target range.
            std::snprintf(b, sizeof(b), "AutoFocus REFINE: from pos=%d", pos);
            Session(b);
            Status("Refining focus (probes one focus zone apart), exposure held");
            if (!m_af.StartRefine(pos)) {
                if (m_hooks.running) m_hooks.running(false);
                Status("Autofocus could not start");
                Line("[AF] Not started: the routine refused (already running, or no focuser)\n");
                if (m_hooks.failed) m_hooks.failed();
                NotStarted();
                return false;
            }
            return true;
        }
        std::snprintf(b, sizeof(b), "AutoFocus: starting from pos=%d", pos);
        Session(b);
        Status("Sweeping, AE held until it ends");
        // A frame-filling target (the Moon) has no disc for the coarse
        // HFD sweep: the edge metric's fine pass runs alone.
        const bool fineOnly = targetFillsFrame && fineStageEnabled;
        if (fineOnly) Line("[AF] the target fills the frame: fine pass on the edge metric only\n");
        if (!m_af.Start(pos, fineOnly)) {
            if (m_hooks.running) m_hooks.running(false);
            Status("Autofocus could not start");
            Line("[AF] Not started: the routine refused (already running, or no focuser)\n");
            if (m_hooks.failed) m_hooks.failed();
            NotStarted();
            return false;
        }
        return true;
    }

    // ── Phase 161: AE is part of autofocus, start to finish ────
    // Before the sweep it settles (Start and Tick above). During a stage
    // it is held, because a change inside a stage bends that stage's
    // curve. Between the coarse sweep and the fine pass the routine
    // parks at the coarse focus and asks for AE again, since exposure
    // settled on a defocused disc can clip a focused one.
    //
    // What AE is held for right now, or nullptr when it may act.
    const char* ExposureHold() const {
        return (m_af.IsRunning() && !m_af.WantsExposure()) ? "autofocus" : nullptr;
    }
    // After AE's tick, each time round. Tells the routine AE is done when
    // it has looked and has nothing to change, or cannot act at all (not
    // in AUTO, or a recording holds it), so the routine never waits on an
    // answer that is not coming.
    void ExposureTicked(bool recording) {
        if (!m_af.WantsExposure()) return;
        if (recording || !m_ae.IsAuto() || m_ae.Settled()) m_af.ExposureSettled();
    }

    // The routine's completion. Called on the routine's own thread.
    //
    // Phase 161.1: it only leaves the result here. The hooks set window
    // text and write strings the window's thread also writes, and they
    // used to run on the scan thread: a data race, and a deadlock if the
    // window's thread was waiting in join() when SetWindowText tried to
    // reach it. Deliver(), called from the frame loop, runs them on the
    // thread the window belongs to.
    template <class Result>
    void OnComplete(const Result& r) {
        std::lock_guard<std::mutex> lk(m_resultMx);
        m_result = [this, r] { Complete(r); };
        m_resultPending.store(true);
    }

    // From the frame loop, every pass. Returns whether a result was
    // delivered.
    bool Deliver() {
        std::function<void()> f;
        {
            std::lock_guard<std::mutex> lk(m_resultMx);
            if (!m_result) return false;
            f = std::move(m_result);
            m_result = nullptr;
        }
        f();
        m_resultPending.store(false);   // after the hooks: Busy() until they have run
        return true;
    }

private:
    // 2026-12-12: what is said with the result when this run turned AE on
    // and it is still in AUTO. Empty otherwise. Asked once per run.
    std::string AeStillAuto() {
        const bool warn = m_aeTurnedOn && m_ae.IsAuto();
        m_aeTurnedOn = false;
        return warn ? kAeStillAuto : std::string();
    }

    template <class Result>
    void Complete(const Result& r) {
        if (m_hooks.running) m_hooks.running(false);
        const std::string ae = AeStillAuto();
        if (!ae.empty()) {
            Line("[AF] " + ae + "\n");
            Session("AutoFocus: " + ae);
        }
        if (m_calibrate) {
            // Phase 161.3: a calibration's own ending. The hook writes the
            // figures and the status line; a run that measured nothing is
            // a failure like any other.
            m_calibrate = false;
            const raduk::core::FocusCalibration cal = m_af.Calibration();
            Line(std::string("[CAL] ") + (cal.ok ? "finished" : "ended without a figure") +
                 (r.message.empty() ? "" : ": " + r.message) + "\n");
            if (m_hooks.calibrated) m_hooks.calibrated(cal);
            else Status(cal.ok ? "Focuser calibrated" : "Focuser calibration: " + r.message);
            if (!cal.ok) {
                Session("Focuser calibration failed: " + r.message);
                if (m_hooks.failed) m_hooks.failed();
            }
            return;
        }
        char b[320];
        if (r.success) {
            const char* sep = r.message.empty() ? "" : " \xE2\x80\x94 ";   // " — "
            // Phase 161.4: with the fine pass's error bar when it has one.
            char pm[40] = "";
            if (r.errorSteps >= 0.0f) std::snprintf(pm, sizeof(pm), " \xC2\xB1%.0f", (double)r.errorSteps);   // " ±N"
            std::snprintf(b, sizeof(b), "AF done: pos=%d%s  sharp=%.1f%%  +%.1f%%%s%s",
                          r.bestPosition, pm, r.bestSharpness, r.improvement, sep, r.message.c_str());
            Status(ae.empty() ? std::string(b) : std::string(b) + kAeStillAutoShort);
            std::snprintf(b, sizeof(b), "AutoFocus: pos=%d%s  sharp=%.1f%%  +%.1f%%%s%s",
                          r.bestPosition, pm, r.bestSharpness, r.improvement, sep, r.message.c_str());
            Session(b);
            std::snprintf(b, sizeof(b), "[AF] Complete: pos=%d  sharp=%.1f%%  improvement=+%.1f%%%s%s\n",
                          r.bestPosition, r.bestSharpness, r.improvement, sep, r.message.c_str());
            Line(b);
            if (m_hooks.succeeded) m_hooks.succeeded();
            if (m_hooks.outcome) m_hooks.outcome(true, r.bestPosition);
        } else {
            Status(ae.empty() ? r.message : r.message + kAeStillAutoShort);
            Session("AutoFocus failed: " + r.message);
            Line("[AF] Failed: " + r.message + "\n");
            if (m_hooks.failed) m_hooks.failed();
            if (m_hooks.outcome) m_hooks.outcome(false, -1);
        }
    }


    // A sweep that never started still ends, for whoever waits on it.
    void NotStarted() {
        m_centreNext = -1;
        m_aeTurnedOn = false;
        if (m_hooks.outcome) m_hooks.outcome(false, -1);
    }

    static constexpr const char* kAeStillAuto =
        "AE is still in AUTO, so exposure and gain may still change: check them, or turn AE off, before recording";
    static constexpr const char* kAeStillAutoShort =
        "  |  AE still AUTO: check exposure and gain before recording";

    void Status(const std::string& s)  { if (m_hooks.status) m_hooks.status(s); }
    void Session(const std::string& s) { if (m_hooks.session) m_hooks.session(s); }
    void Line(const std::string& s)    { m_ui->Line(s); }

    Routine&               m_af;
    Ae&                    m_ae;
    raduk::core::IFocuser& m_focuser;
    const IClock*          m_clock;
    IUiSink*               m_ui;
    double                 m_settleLimit;
    AutofocusHooks         m_hooks;
    bool                   m_waitingForAE = false;
    double                 m_waitStart = 0.0;
    double                 m_confirmUntil = -1e18;
    int                    m_centreNext = -1;     // 2026-11-24: RUNS baseline centre, one sweep
    bool                   m_calibrate = false;
    bool                   m_aeTurnedOn = false;  // 2026-12-12: Start() set AE to AUTO for this run
    bool                   m_refine = false;      // phase 198.1: Tick starts a REFINE   // phase 161.3: what Tick starts is a calibration
    std::mutex             m_resultMx;            // phase 161.1
    std::function<void()>  m_result;
    std::atomic<bool>      m_resultPending{false};
};

} // namespace raduk::app
