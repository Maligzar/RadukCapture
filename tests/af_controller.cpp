// ============================================================
//  Phase 153.1: autofocus's wiring, out of main.cpp
//  (src/app/AutofocusController.h)
//
//    1. The button: NOT NOW asks for a second press within 5 s; a second
//       press inside it starts, one after it asks again; abort aborts.
//    2. Starting: no focuser says so; otherwise AE to AUTO, the panel
//       told, and the sweep held for AE.
//    3. The wait: the sweep starts when AE settles, when a recording
//       starts, or at the settle limit -- not before.
//    4. The Moon path: a frame-filling target gets the fine pass alone,
//       only when the fine stage is enabled.
//    5. Cancel is quiet; Abort tells the panel.
//    6. Completion: success and failure messages, and Autorun told.
// ============================================================

#include "app/AutofocusController.h"

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

using namespace raduk::app;

static int g_fail = 0;
static void Check(bool ok, const std::string& what, const std::string& detail = "") {
    printf("  [%s] %-62s %s\n", ok ? "PASS" : "FAIL", what.c_str(), detail.c_str());
    if (!ok) g_fail++;
}

struct FakeRoutine {
    bool running = false; int starts = 0, aborts = 0, lastPos = -1; bool lastFine = false;
    bool IsRunning() const { return running; }
    void Abort() { ++aborts; running = false; }
    bool Start(int pos, bool fine) { ++starts; lastPos = pos; lastFine = fine; running = true; return true; }
    // Phase 161.3.
    int calStarts = 0; raduk::core::FocusCalibration cal;
    bool StartCalibration(int pos) { ++calStarts; lastPos = pos; running = true; return true; }
    // Phase 198.1.
    int refineStarts = 0;
    bool StartRefine(int pos) { ++refineStarts; lastPos = pos; running = true; return true; }
    // 2026-12-23: the button's fine-tune.
    int fineTuneStarts = 0;
    bool StartFineTune(int pos) { ++fineTuneStarts; lastPos = pos; running = true; return true; }
    // Phase 198.5: focus from far.
    int approachStarts = 0;
    bool StartApproach(int pos) { ++approachStarts; lastPos = pos; running = true; return true; }
    // 2026-12-12: RUNS' trim, for the AE warning cases.
    bool StartTrim(int pos, int) { lastPos = pos; running = true; return true; }
    bool StartKeep(int pos, int) { lastPos = pos; running = true; return true; }   // 2026-12-19
    raduk::core::FocusCalibration Calibration() const { return cal; }
    // Phase 161: AE between the stages.
    bool wants = false; int settledCalls = 0;
    bool WantsExposure() const { return wants; }
    void ExposureSettled() { ++settledCalls; wants = false; }
};
struct FakeAe {
    bool enabled = false, autoMode = false, settled = false;
    void SetEnabled(bool e) { enabled = e; }
    void SetAuto(bool a) { autoMode = a; }
    bool Settled() const { return settled; }
    bool IsAuto() const { return autoMode; }
    bool IsEnabled() const { return enabled; }
};
struct FakeFocuser : raduk::core::IFocuser {
    bool open = true; int pos = 12345;
    bool Open(int) override { open = true; return true; }
    void Close() override { open = false; }
    bool IsOpen() const override { return open; }
    bool MoveTo(int p) override { pos = p; return true; }
    bool MoveRelative(int s) override { pos += s; return true; }
    bool Stop() override { return true; }
    bool IsMoving() const override { return false; }
    bool MoveToDirect(int p) override { pos = p; return true; }
    void SetApproachBacklash(int) override {}
    int  ApproachBacklash() const override { return 0; }
    void SetApproachDirection(int) override {}
    int   GetPosition() const override { return pos; }
    // Phase 161.0a.
    bool readFails = false;
    bool TryGetPosition(int& p) const override { if (readFails) return false; p = pos; return true; }
    bool MoveToFar(int p) override { pos = p; return true; }
    unsigned StopGeneration() const override { return 0; }
    bool MoveInSequence(unsigned, int p, bool) override { pos = p; return true; }
    void Service() override {}
    void SetMaxTravel(int) override {}
    int  MaxTravel() const override { return 0; }
    raduk::core::MoveRefusal LastRefusalKind() const override { return raduk::core::MoveRefusal::None; }
    std::string LastRefusal() const override { return ""; }
    int   GetMaxPosition() const override { return 200000; }
    float GetTemperature() const override { return 10.0f; }
    void SetReverse(bool) override {}
    void SetBacklash(int) override {}
    int  GetBacklash() const override { return 0; }
    int FocuserId() const override { return 0; }
};
struct Result { bool success; int bestPosition; float bestSharpness; float improvement; std::string message;
                float errorSteps = -1.0f; };   // phase 161.4

struct Rig {
    FakeRoutine af; FakeAe ae; FakeFocuser f; ManualClock clk; RecordingUiSink ui;
    std::vector<std::string> statuses, sessions; std::vector<bool> running;
    int shown = 0, failed = 0;
    AutofocusControllerT<FakeRoutine, FakeAe> c{af, ae, f, clk, ui, 20.0};
    Rig() {
        AutofocusHooks h;
        h.running = [this](bool r) { running.push_back(r); };
        h.status  = [this](const std::string& s) { statuses.push_back(s); };
        h.showAutoExposure = [this] { ++shown; };
        h.session = [this](const std::string& s) { sessions.push_back(s); };
        h.failed  = [this] { ++failed; };
        c.SetHooks(h);
    }
    std::string LastStatus() const { return statuses.empty() ? "" : statuses.back(); }
};

int main() {
    printf("Autofocus controller (phase 153.1)\n");

    {
        Rig r;
        r.c.Press(true, false, "no target in the frame");
        Check(!r.c.Busy() && r.LastStatus().find("Not now: no target in the frame") == 0,
              "NOT NOW: the first press asks for a second", r.LastStatus());
        r.clk.Advance(3.0);
        r.c.Press(true, false, "no target in the frame");
        Check(r.c.WaitingForAE() && r.ui.Saw("pressed twice"), "a second press within 5 s starts anyway");
        r.c.Abort();
        r.clk.Advance(10.0);
        r.c.Press(true, false, "no target in the frame");
        Check(!r.c.Busy(), "after the window, it asks again");
        r.clk.Advance(6.0);
        r.c.Press(true, false, "no target in the frame");
        Check(!r.c.Busy(), "a press after 5 s is a first press again");
        r.c.Press(true, true, "");
        Check(r.c.WaitingForAE(), "ready: one press starts");
        r.c.Press(false, true, "");
        Check(!r.c.Busy() && r.af.aborts >= 1 && r.LastStatus() == "Aborted" && r.ui.Saw("Abort requested"),
              "the button's second state aborts and says so");
    }
    {
        Rig r; r.f.open = false;
        r.c.Start();
        Check(!r.c.Busy() && r.LastStatus() == "No focuser connected" && r.shown == 0,
              "no focuser: said, and nothing else changes");
    }
    {
        Rig r;
        r.c.Start();
        Check(r.ae.enabled && r.ae.autoMode && r.shown == 1 && !r.running.empty() && r.running.back(),
              "starting puts AE on AUTO, shows it, and marks the button running");
        Check(r.LastStatus() == "AE AUTO on: settling exposure before focus", "and says it is waiting for AE");
        r.clk.Advance(5.0);
        Check(!r.c.Tick(false, false, true) && r.af.starts == 0, "no sweep while AE has not settled");
        r.ae.settled = true;
        Check(r.c.Tick(false, false, true) && r.af.starts == 1 && r.af.lastPos == 12345 && !r.af.lastFine,
              "the sweep starts from the focuser's position once AE settles");
        Check(r.ui.Saw("AE settled after 5.0s") && r.LastStatus() == "Sweeping, AE held until it ends" &&
              !r.sessions.empty() && r.sessions.back() == "AutoFocus: starting from pos=12345",
              "with the log, panel and session lines");
        Check(!r.c.Tick(false, false, true) && r.af.starts == 1, "and only once");
    }
    {
        Rig r; r.c.Start(); r.clk.Advance(1.0);
        Check(r.c.Tick(true, false, true) && r.af.starts == 1, "a recording starting does not wait for AE");
    }
    {
        Rig r; r.c.Start(); r.clk.Advance(19.9);
        Check(!r.c.Tick(false, false, true), "not before the settle limit");
        r.clk.Advance(0.2);
        Check(r.c.Tick(false, false, true) && r.ui.Saw("not settled, going anyway"),
              "at the limit it goes anyway, and says so");
    }
    {
        Rig r; r.c.Start(); r.ae.settled = true;
        r.c.Tick(false, true, true);
        Check(r.af.lastFine && r.ui.Saw("fills the frame"), "the Moon: the fine pass alone");
        Rig q; q.c.Start(); q.ae.settled = true;
        q.c.Tick(false, true, false);
        Check(!q.af.lastFine, "not when the fine stage is off");
    }
    {
        Rig r; r.c.Start(); const size_t n = r.statuses.size();
        r.c.Cancel();
        Check(!r.c.Busy() && r.af.aborts == 1 && r.statuses.size() == n, "Cancel stops quietly");
    }
    {
        Rig r;
        r.c.OnComplete(Result{true, 168000, 82.5f, 12.25f, ""}); r.c.Deliver();
        Check(r.LastStatus() == "AF done: pos=168000  sharp=82.5%  +12.2%" &&
              r.ui.Saw("[AF] Complete: pos=168000  sharp=82.5%  improvement=+12.2%") &&
              !r.running.empty() && !r.running.back() && r.failed == 0,
              "success: the panel, the log, the button", r.LastStatus());
        r.c.OnComplete(Result{true, 168000, 82.5f, 12.25f, "not bracketed"}); r.c.Deliver();
        Check(r.LastStatus().find("+12.2% \xE2\x80\x94 not bracketed") != std::string::npos,
              "a caveat on success still reaches the panel");
        r.c.OnComplete(Result{false, 0, 0, 0, "Focus got worse"}); r.c.Deliver();
        Check(r.LastStatus() == "Focus got worse" && r.sessions.back() == "AutoFocus failed: Focus got worse" &&
              r.ui.Saw("[AF] Failed: Focus got worse") && r.failed == 1,
              "failure: said everywhere, and Autorun told");
    }

    // 2026-12-12: autofocus turns AE to AUTO and leaves it there (the
    // owner's choice), so the result says so while it is still on.
    {
        Rig r; r.ae.settled = true;
        r.c.Start(); r.c.Tick(false, false, true);
        r.af.running = false;
        r.c.OnComplete(Result{true, 168000, 82.5f, 12.25f, ""}); r.c.Deliver();
        Check(r.LastStatus().find("AF done: pos=168000  sharp=82.5%  +12.2%") == 0 &&
              r.LastStatus().find("AE still AUTO") != std::string::npos,
              "AE left in AUTO: the panel's result warns", r.LastStatus());
        Check(r.ui.Saw("[AF] AE is still in AUTO") && !r.sessions.empty() &&
              r.sessions.back().find("AutoFocus: pos=168000") == 0 &&
              r.sessions.size() >= 2 && r.sessions[r.sessions.size() - 2].find("AE is still in AUTO") != std::string::npos,
              "and the log and the session log say it too");
        Check(r.ae.autoMode && r.ae.enabled, "autofocus itself still changes nothing about AE");
        // A second result without a new Start (nothing turned AE on): no warning.
        r.c.OnComplete(Result{true, 168000, 82.5f, 12.25f, ""}); r.c.Deliver();
        Check(r.LastStatus().find("AE still AUTO") == std::string::npos, "only the run that turned AE on warns");
    }
    {
        Rig r; r.ae.settled = true;
        r.c.Start(); r.c.Tick(false, false, true);
        r.ae.autoMode = false;               // the owner turned AE off during the sweep
        r.af.running = false;
        r.c.OnComplete(Result{true, 168000, 82.5f, 12.25f, ""}); r.c.Deliver();
        Check(r.LastStatus() == "AF done: pos=168000  sharp=82.5%  +12.2%" && !r.ui.Saw("AE is still in AUTO"),
              "AE off by the end: no warning", r.LastStatus());
    }
    {
        Rig r; r.ae.settled = true;
        r.c.Start(); r.c.Tick(false, false, true);
        r.af.running = false;
        r.c.OnComplete(Result{false, 0, 0, 0, "Focus got worse"}); r.c.Deliver();
        Check(r.LastStatus().find("Focus got worse") == 0 && r.LastStatus().find("AE still AUTO") != std::string::npos,
              "a failed run warns too: AE was turned on all the same", r.LastStatus());
    }
    {
        Rig r; r.ae.settled = true; r.ae.autoMode = true;   // AE already in AUTO, set by the owner
        r.c.StartTrim(12345);                                 // RUNS' trim: AE untouched
        r.af.running = false;
        r.c.OnComplete(Result{true, 12345, 80, 1, ""}); r.c.Deliver();
        Check(r.LastStatus().find("AE still AUTO") == std::string::npos, "a trim, which never touched AE, does not warn");
    }

    // Phase 161.3: CALIBRATE FOCUS goes in the way autofocus does (AE
    // first), starts the calibration and not a sweep, and ends through
    // its own hook.
    {
        Rig r;
        int calibrated = 0; bool okSeen = false;
        AutofocusHooks h;
        h.running = [&](bool b) { r.running.push_back(b); };
        h.status  = [&](const std::string& s) { r.statuses.push_back(s); };
        h.failed  = [&] { ++r.failed; };
        h.calibrated = [&](const raduk::core::FocusCalibration& c) { ++calibrated; okSeen = c.ok; };
        r.c.SetHooks(h);
        r.c.StartCalibration();
        Check(r.c.WaitingForAE() && r.ae.enabled && r.ae.autoMode && r.c.Calibrating(),
              "calibration: AE on and in AUTO first, as for autofocus");
        Check(!r.c.Tick(false, false, true) && r.af.calStarts == 0, "nothing starts while AE has not settled");
        r.ae.settled = true;
        Check(r.c.Tick(false, false, true) && r.af.calStarts == 1 && r.af.starts == 0 && r.af.lastPos == 12345,
              "then the calibration run, not a sweep, from the focuser's position");
        r.af.running = false; r.af.cal.ok = true; r.af.cal.haveSlack = true;
        r.c.OnComplete(Result{true, 12345, 0, 0, ""}); r.c.Deliver();
        Check(calibrated == 1 && okSeen && r.failed == 0 && !r.c.Calibrating() && !r.c.Busy(),
              "its result goes to the calibration hook, once");
        // And the next press of AUTO FOCUS is autofocus again.
        r.ae.settled = true;
        r.c.Start(); r.c.Tick(false, false, true);
        Check(r.af.starts == 1 && r.af.calStarts == 1, "the next start is a sweep again");
        r.af.running = false;
        r.c.OnComplete(Result{true, 168000, 80, 5, ""}); r.c.Deliver();
        Check(calibrated == 1, "whose result does not go to the calibration hook");
        // A run that measured nothing is a failure.
        r.ae.settled = true;
        r.c.StartCalibration(); r.c.Tick(false, false, true);
        r.af.running = false; r.af.cal = raduk::core::FocusCalibration{};
        r.c.OnComplete(Result{false, 0, 0, 0, "nothing could be measured"}); r.c.Deliver();
        Check(calibrated == 2 && !okSeen && r.failed == 1, "a calibration that measured nothing: said, and counted as a failure");
        // Aborted while still waiting for AE: the next start is a sweep.
        r.ae.settled = false;
        r.c.StartCalibration();
        r.c.Abort();
        Check(!r.c.Calibrating(), "aborted before it began: no calibration is left pending");
    }

    // Phase 161.1: the routine's thread only leaves the result; the hooks
    // run when the frame loop calls Deliver(), on its own thread.
    {
        Rig r;
        r.ae.settled = true;
        r.c.Start();
        r.c.Tick(false, false, true);
        const size_t before = r.statuses.size();
        r.af.running = false;                                   // the routine has finished
        r.c.OnComplete(Result{false, 0, 0, 0, "Focus got worse"});  // on its thread
        Check(r.statuses.size() == before && r.failed == 0,
              "a completion runs no hook on the routine's thread");
        Check(r.c.Busy(), "and autofocus still reads as busy: Autorun has not been told yet");
        Check(r.c.Deliver() && r.failed == 1 && r.LastStatus().find("Focus got worse") == 0,
              "Deliver() runs them: the panel, and Autorun told", r.LastStatus());
        Check(!r.c.Busy(), "and only then is it idle");
        Check(!r.c.Deliver(), "a second Deliver() has nothing to do");
    }

    // Phase 161: AE is part of autofocus from the first press to the
    // result. Settled before the sweep (above), held inside a stage,
    // released while the routine waits for it at the coarse focus.
    {
        Rig r;
        Check(r.c.ExposureHold() == nullptr, "idle: autofocus holds nothing");
        r.c.Start();
        Check(r.ae.enabled && r.ae.autoMode, "starting turns AE on, in AUTO");
        Check(r.c.ExposureHold() == nullptr, "waiting for AE: it must be free to act");
        r.ae.settled = true;
        r.c.Tick(false, false, true);
        Check(r.c.ExposureHold() != nullptr && std::string(r.c.ExposureHold()) == "autofocus",
              "sweeping: AE is held, and says for what");
        r.ae.settled = false;                 // held: it has not looked
        r.c.ExposureTicked(false);
        Check(r.af.settledCalls == 0, "no window open: nothing is told to the routine");

        r.af.wants = true;                    // parked at the coarse focus
        Check(r.c.ExposureHold() == nullptr, "between the stages: AE is released");
        r.c.ExposureTicked(false);
        Check(r.af.settledCalls == 0 && r.af.wants, "AE still working: the routine keeps waiting");
        r.ae.settled = true;
        r.c.ExposureTicked(false);
        Check(r.af.settledCalls == 1, "AE has looked and has nothing to change: the routine is told");
        Check(r.c.ExposureHold() != nullptr, "and AE is held again for the fine pass");

        r.af.wants = true; r.ae.settled = false;
        r.c.ExposureTicked(true);
        Check(r.af.settledCalls == 2, "a recording holds AE: the routine is not kept waiting");
        r.af.wants = true; r.ae.autoMode = false;
        r.c.ExposureTicked(false);
        Check(r.af.settledCalls == 3, "AE taken out of AUTO meanwhile: the same");
    }

    // Phase 161.0a: the sweep is centred on the focuser's position, so a
    // position that could not be read starts nothing.
    {
        Rig r;
        r.ae.settled = true;
        r.c.Start();
        r.f.readFails = true;
        Check(!r.c.Tick(false, false, true) && r.af.starts == 0,
              "a position that cannot be read: no sweep", r.LastStatus());
        Check(!r.c.Busy() && r.failed == 1 && !r.running.empty() && !r.running.back() &&
              r.LastStatus().find("could not be read") != std::string::npos,
              "said on the panel, the button released, Autorun told");
        r.f.readFails = false;
        r.c.Start();
        Check(r.c.Tick(false, false, true) && r.af.starts == 1 && r.af.lastPos == 12345,
              "and the next press, with a good read, sweeps from it");
    }

    // 2026-11-24, the RUNS baseline: a sweep can be centred on a given
    // position once, and every ending reports through `outcome`.
    {
        Rig r;
        std::vector<std::pair<bool, int>> outcomes;
        AutofocusHooks h = r.c.Hooks();
        h.outcome = [&](bool ok, int pos) { outcomes.push_back({ok, pos}); };
        r.c.SetHooks(h);
        r.ae.settled = true;
        r.c.CentreNextSweepAt(170923);
        r.c.Start();
        Check(r.c.Tick(false, false, true) && r.af.lastPos == 170923,
              "centred on the baseline, not where the focuser is", std::to_string(r.af.lastPos));
        Check(r.ui.Saw("centred on the RUNS baseline 170923 (the focuser is at 12345)"), "and it says so");
        r.c.Start();
        r.c.Tick(false, false, true);
        Check(r.af.lastPos == 12345, "one sweep only: the next is from the focuser");
        r.f.readFails = true;
        r.c.CentreNextSweepAt(170923);
        r.c.Start();
        r.c.Tick(false, false, true);
        Check(!outcomes.empty() && !outcomes.back().first, "a sweep that never started reports a failure");
        r.f.readFails = false;
        r.c.Start();
        r.c.Tick(false, false, true);
        Check(r.af.lastPos == 12345, "and its centre is not carried to the next");
    }

    {
        // Phase 198.1: in REFINE mode the same way in (AE first, inside the
        // target's range) starts a REFINE from where the focuser is, not a sweep.
        Rig r; r.f.pos = 183600;
        r.c.SetRefineMode(true);
        r.c.Start();
        Check(r.c.WaitingForAE() && r.ae.autoMode, "REFINE: AE settles first");
        r.clk.Advance(4.0);
        r.ae.settled = true;
        Check(r.c.Tick(false, false, true) && r.af.refineStarts == 1 && r.af.starts == 0 && r.af.lastPos == 183600,
              "REFINE starts from the focuser's position once AE settles, no sweep");
        Check(r.LastStatus().find("Refining focus") == 0 && !r.sessions.empty() &&
              r.sessions.back() == "AutoFocus REFINE: from pos=183600", "REFINE says so", r.LastStatus());
    }
    {
        // 2026-12-12: the target's standard exposure first, AE's hands off,
        // then REFINE a moment later; AE back as it was when focus ends.
        Rig r; r.f.pos = 154024;
        r.ae.enabled = true; r.ae.autoMode = false;   // the owner had AE on advisory
        int presets = 0; std::vector<int> aeShown;
        AutofocusHooks h = r.c.Hooks();
        h.focusExposure = [&](std::string& said) { ++presets; said = "Saturn 12 ms, gain 350 (test)"; return true; };
        h.showAeState = [&](int st) { aeShown.push_back(st); };
        r.c.SetHooks(h);
        r.c.SetRefineMode(true);
        r.c.Start();
        Check(presets == 1 && r.c.WaitingForAE() && !r.ae.autoMode && r.shown == 0,
              "preset: exposure set, AE not turned to AUTO, the AE panel not opened for it");
        Check(r.ui.Saw("exposure set to the target's standard for focusing: Saturn 12 ms"), "and the log says what was set");
        r.clk.Advance(0.5);
        Check(!r.c.Tick(false, false, true), "not before frames at the new exposure have come in");
        r.clk.Advance(0.6);
        Check(r.c.Tick(false, false, true) && r.af.refineStarts == 1 && r.af.lastPos == 154024,
              "then REFINE starts, without waiting for AE to settle");
        Check(r.ui.Saw("standard exposure in place after"), "the start line names the preset, not AE");
        r.af.wants = true;
        r.c.ExposureTicked(false);
        Check(r.af.settledCalls == 1 && !r.ae.autoMode, "between stages: no AE change, the exposure stays put");
        r.af.running = false;
        r.c.OnComplete(Result{true, 154090, 80.0f, 5.0f, ""});
        r.c.Deliver();
        Check(r.ae.enabled && !r.ae.autoMode && !aeShown.empty() && aeShown.back() == 1,
              "when focus ends AE is back to advisory, as before the press");
    }
    {
        // No preset for the target (a star): AE settles as before, and says why.
        Rig r;
        AutofocusHooks h = r.c.Hooks();
        h.focusExposure = [&](std::string& said) { said = "Vega has no standard exposure"; return false; };
        r.c.SetHooks(h);
        r.c.Start();
        Check(r.ae.autoMode && r.shown == 1 && r.ui.Saw("no standard exposure: Vega has no standard exposure"),
              "no preset: AE to AUTO as before, and the log says why");
    }
    {
        // An abort during a preset run hands AE back too (it was AUTO).
        Rig r; r.ae.enabled = true; r.ae.autoMode = true;
        AutofocusHooks h = r.c.Hooks();
        h.focusExposure = [&](std::string& said) { said = "Jupiter 5 ms, gain 300"; return true; };
        r.c.SetHooks(h);
        r.c.Start();
        Check(!r.ae.autoMode, "preset run: AE off AUTO while it runs");
        r.c.Abort();
        Check(r.ae.autoMode && r.ui.Saw("AE back to auto"), "abort: AE back to AUTO, as before the press");
    }
    {
        // A preset run that hands AE back to the owner's own AUTO ends
        // without the "AE still AUTO" warning: the run did not turn it on.
        Rig r; r.ae.enabled = true; r.ae.autoMode = true;
        AutofocusHooks h = r.c.Hooks();
        h.focusExposure = [&](std::string& said) { said = "Jupiter 5 ms, gain 300"; return true; };
        h.status = [&](const std::string& s) { r.statuses.push_back(s); };
        r.c.SetHooks(h);
        r.c.Start();
        r.clk.Advance(1.1);
        r.c.Tick(false, false, true);
        r.af.running = false;
        r.c.OnComplete(Result{true, 154090, 80.0f, 5.0f, ""});
        r.c.Deliver();
        bool warned = false;
        for (const auto& st : r.statuses) if (st.find("AE still AUTO") != std::string::npos) warned = true;
        Check(r.ae.autoMode && !warned && !r.ui.Saw("AE is still in AUTO"),
              "preset run back to the owner's AUTO: no AE-still-AUTO warning");
    }
    {
        // Phase 198.5: Shift+click, focus from far. The same way in (the
        // preset here), then the approach, not REFINE or the sweep, even
        // in REFINE mode; one run only.
        Rig r; r.f.pos = 150000;
        AutofocusHooks h = r.c.Hooks();
        h.focusExposure = [&](std::string& said) { said = "Jupiter 8 ms, gain 300 (test)"; return true; };
        r.c.SetHooks(h);
        r.c.SetRefineMode(true);
        r.c.StartFromFar();
        Check(r.c.WaitingForAE() && r.c.FromFar(), "focus from far: the preset first");
        r.clk.Advance(1.1);
        Check(r.c.Tick(false, false, true) && r.af.approachStarts == 1 && r.af.refineStarts == 0 &&
              r.af.starts == 0 && r.af.lastPos == 150000, "then the approach from the focuser's position");
        Check(r.LastStatus().find("Focusing from far") == 0 && !r.sessions.empty() &&
              r.sessions.back() == "AutoFocus from far: from pos=150000", "and it says so", r.LastStatus());
        r.af.running = false;
        r.c.OnComplete(Result{true, 152500, 80.0f, 5.0f, ""});
        r.c.Deliver();
        r.c.Start();
        r.clk.Advance(1.1);
        r.c.Tick(false, false, true);
        Check(r.af.approachStarts == 1 && r.af.refineStarts == 1, "the next press is the usual REFINE again");
    }
    {
        // A target that fills the frame has no disc to walk on.
        Rig r;
        r.c.StartFromFar();
        r.clk.Advance(30.0);
        Check(!r.c.Tick(false, true, true) && r.af.approachStarts == 0 && r.af.starts == 0,
              "focus from far on the Moon: not started");
        Check(r.LastStatus().find("Focus from far needs a planet's disc") == 0, "and says why", r.LastStatus());
    }
    {
        // Aborted while waiting for exposure: the next press is not from far.
        Rig r;
        r.c.StartFromFar();
        r.c.Press(false, true, "");
        Check(!r.c.FromFar(), "aborted before it began: focus from far is cleared");
    }
    // ── 2026-12-19: the owner's exposure put back; the standard fitted ──
    // The 2026-12-17 sky night (REPORT 20261218_061347): Jupiter's runs at
    // 2 ms, gain 300, peak 200; AUTO FOCUS set the standard 5 ms and left
    // it on afterwards. A fake camera holds what is set.
    struct Cam { double ms = 2.0; int gain = 300; int sets = 0; };
    auto camHooks = [](Rig& r, Cam& cam, double presetMs, int presetGain) {
        AutofocusHooks h = r.c.Hooks();
        h.focusExposure = [&cam, presetMs, presetGain](std::string& said) {
            cam.ms = presetMs; cam.gain = presetGain; said = "Jupiter (test)"; return true;
        };
        h.readExposure = [&cam](double& ms, int& g) { ms = cam.ms; g = cam.gain; return true; };
        h.setExposure  = [&cam](double ms, int g) { cam.ms = ms; cam.gain = g; ++cam.sets; };
        r.c.SetHooks(h);
    };
    auto light = [](double hl, double clip, double ms, int g) {
        raduk::profiles::LightNow l; l.measured = true; l.highlightDN = hl; l.clipPct = clip;
        l.exposureMs = ms; l.gain = g; return l;
    };
    {
        // Success: the owner's 2 ms, gain 300 back on the camera, and said.
        Rig r; Cam cam; camHooks(r, cam, 5.0, 300);
        r.c.SetRefineMode(true);
        r.c.Start();
        Check(cam.ms == 5.0, "no light fed: the standard goes on as it is");
        r.clk.Advance(1.1);
        Check(r.c.Tick(false, false, true) && r.af.refineStarts == 1, "no light ever fed: REFINE after the settle as before");
        r.af.running = false;
        r.c.OnComplete(Result{true, 154090, 80.0f, 5.0f, ""});
        r.c.Deliver();
        Check(cam.ms == 2.0 && cam.gain == 300 && r.ui.Saw("exposure and gain put back as before autofocus: 2 ms, gain 300"),
              "success: the owner's exposure and gain are put back");
    }
    {
        Rig r; Cam cam; camHooks(r, cam, 5.0, 300);
        r.c.SetRefineMode(true);
        r.c.Start(); r.clk.Advance(1.1); r.c.Tick(false, false, true);
        r.af.running = false;
        r.c.OnComplete(Result{false, -1, 0.0f, 0.0f, "refine: not moving: the scores do not rise to a peak"});
        r.c.Deliver();
        Check(cam.ms == 2.0 && cam.gain == 300, "a refused REFINE: put back too (both of 2026-12-17's presses)");
    }
    {
        Rig r; Cam cam; camHooks(r, cam, 5.0, 300);
        r.c.Start();
        r.c.Press(false, true, "");
        Check(cam.ms == 2.0 && cam.gain == 300, "an abort while waiting: put back");
        Cam cam2; Rig r2; camHooks(r2, cam2, 5.0, 300);
        r2.c.Start(); r2.clk.Advance(1.1); r2.c.Tick(false, false, true);
        r2.c.Cancel();
        Check(cam2.ms == 2.0, "an emergency cancel mid-run: put back");
    }
    {
        // The fit: peak 200 at 2 ms predicts 500 at 5 ms; aimed at 180: 1.8 ms.
        Rig r; Cam cam; camHooks(r, cam, 5.0, 300);
        r.c.NoteLight(light(200, 0.0, 2.0, 300));
        r.c.SetRefineMode(true);
        r.c.Start();
        Check(std::fabs(cam.ms - 1.8) < 1e-6 && cam.gain == 300, "would clip: the standard shortened to 1.8 ms before any frame",
              std::to_string(cam.ms));
        Check(r.ui.Saw("would clip (peak about 500 of 255"), "and the log says from what");
        r.af.running = false;
        r.clk.Advance(1.1); r.c.Tick(false, false, true);
        r.c.OnComplete(Result{true, 154090, 80.0f, 5.0f, ""});
        r.c.Deliver();
        Check(cam.ms == 2.0, "and the owner's 2 ms is back afterwards");
    }
    {
        // A standard that fits is left alone (only ever lowered).
        Rig r; Cam cam; camHooks(r, cam, 5.0, 300);
        r.c.NoteLight(light(60, 0.0, 2.0, 300));   // predicts 150
        r.c.Start();
        Check(cam.ms == 5.0 && r.ui.Saw("fits: peak about 150"), "a standard that fits stays as it is");
    }
    {
        // Light measured at other figures, or stale: no prediction.
        Rig r; Cam cam; camHooks(r, cam, 5.0, 300);
        r.c.NoteLight(light(200, 0.0, 2.0, 300));
        r.clk.Advance(10.0);   // stale
        r.c.Start();
        Check(cam.ms == 5.0 && r.ui.Saw("no target measured before it"), "a stale frame predicts nothing");
    }
    {
        // Clipped now: nothing predicted; the check at the standard halves it.
        Rig r; Cam cam; cam.ms = 40.0; cam.gain = 400; camHooks(r, cam, 15.0, 400);
        r.c.NoteLight(light(255, 12.0, 40.0, 400));   // Uranus at the owner's 40 ms, clipped
        r.c.SetRefineMode(true);
        r.c.Start();
        Check(cam.ms == 15.0 && r.ui.Saw("the target is clipped now"), "clipped now: the standard goes on, to be checked");
        r.clk.Advance(0.7);
        r.c.NoteLight(light(255, 6.0, 15.0, 400));
        r.clk.Advance(0.4);
        const bool waiting = !r.c.Tick(false, false, true);
        Check(waiting && cam.ms == 7.5 && r.af.refineStarts == 0,
              "clipped at the standard: halved to 7.5 ms, REFINE not started", std::to_string(cam.ms));
        Check(r.ui.Saw("clipped at the standard (6% of the disc, peak 255) at 15 ms, gain 400: 7.5 ms instead (1 of 3)"),
              "and the log says so");
        r.clk.Advance(1.1);
        Check(!r.c.Tick(false, false, true) && r.af.refineStarts == 0, "no frame at 7.5 ms yet: it waits");
        r.c.NoteLight(light(210, 0.0, 7.5, 400));
        Check(r.c.Tick(false, false, true) && r.af.refineStarts == 1, "unclipped at 7.5 ms: REFINE starts");
        r.af.running = false;
        r.c.OnComplete(Result{false, -1, 0.0f, 0.0f, "refine: test"});
        r.c.Deliver();
        Check(cam.ms == 40.0 && cam.gain == 400, "and the owner's 40 ms is back afterwards");
    }
    {
        // Still clipped after three halvings: focus anyway, said once.
        Rig r; Cam cam; camHooks(r, cam, 8.0, 300);
        r.c.NoteLight(light(255, 30.0, 2.0, 300));
        r.c.SetRefineMode(true);
        r.c.Start();
        double t = 0; bool started = false;
        for (int i = 0; i < 12 && !started; ++i) {
            r.clk.Advance(0.6); t += 0.6;
            r.c.NoteLight(light(255, 30.0, cam.ms, cam.gain));
            r.clk.Advance(0.6);
            started = r.c.Tick(false, false, true);
        }
        Check(started && std::fabs(cam.ms - 1.0) < 1e-9 && r.ui.Saw("still clipped at 1 ms, gain 300"),
              "three halvings (8 to 1 ms), then focus anyway and say so", std::to_string(cam.ms));
    }
    {
        // A frame never comes at the standard: it goes on after a short wait.
        Rig r; Cam cam; camHooks(r, cam, 5.0, 300);
        r.c.NoteLight(light(100, 0.0, 2.0, 300));
        r.c.SetRefineMode(true);
        r.c.Start();   // predicts 250: shortened to 3.6 ms
        r.clk.Advance(1.1);
        Check(!r.c.Tick(false, false, true), "waits for a frame at the figures now on");
        r.clk.Advance(3.0);
        Check(r.c.Tick(false, false, true) && r.af.refineStarts == 1, "and goes on without one after about 4 s");
    }
    {
        // AE's own path (no standard): nothing saved, nothing put back.
        Rig r; Cam cam;
        AutofocusHooks h = r.c.Hooks();
        h.focusExposure = [&](std::string& said) { said = "Vega has no standard exposure"; return false; };
        h.readExposure = [&cam](double& ms, int& g) { ms = cam.ms; g = cam.gain; return true; };
        h.setExposure  = [&cam](double ms, int g) { cam.ms = ms; cam.gain = g; ++cam.sets; };
        r.c.SetHooks(h);
        r.c.Start();
        cam.ms = 9.0;   // AE moved it
        r.af.running = true; r.af.running = false;
        r.c.OnComplete(Result{true, 1, 1.0f, 1.0f, ""});
        r.c.Deliver();
        Check(cam.ms == 9.0 && cam.sets == 0, "AE's path: exposure not put back (the owner's choice, 2026-12-12)");
    }
    {
        // RUNS' keeper never touches exposure.
        Rig r; Cam cam; camHooks(r, cam, 5.0, 300);
        r.c.StartKeep(154000);
        r.af.running = false;
        r.c.OnComplete(Result{true, 154000, 0.0f, 0.0f, "keeper"});
        r.c.Deliver();
        Check(cam.ms == 2.0 && cam.sets == 0, "RUNS keeper: exposure untouched");
    }
    {
        // 2026-12-23 (the owner, Dec 21): the AUTO FOCUS button in REFINE
        // mode fine-tunes at the owner's exposure, as RUNS does: no
        // standard exposure, no AE change, no wait, no REFINE's wide run.
        Rig r; Cam cam; camHooks(r, cam, 12.0, 350);
        r.f.pos = 161088;
        r.ae.enabled = true; r.ae.autoMode = false;
        r.c.SetRefineMode(true);
        r.c.Press(true, true, "");
        Check(r.af.fineTuneStarts == 1 && r.af.refineStarts == 0 && r.af.starts == 0 && r.af.lastPos == 161088,
              "the button: a fine-tune from where the focuser is, at once");
        Check(!r.c.WaitingForAE() && r.ae.enabled && !r.ae.autoMode, "the button: AE left as the owner had it");
        Check(cam.ms == 2.0 && cam.gain == 300 && cam.sets == 0, "the button: exposure and gain untouched (not the 12 ms, gain 350 standard)");
        Check(r.ui.Saw("fine-tune pressed at pos=161088: exposure 2 ms, gain 300 as set, held"), "the log names the exposure it held");
        Check(r.LastStatus().find("Fine-tuning focus") == 0 && !r.sessions.empty() &&
              r.sessions.back() == "AutoFocus fine-tune: from pos=161088", "the fine-tune says so", r.LastStatus());
        r.af.running = false;
        r.c.OnComplete(Result{true, 161088, 0.0f, 0.0f, "refine: not moving"});
        r.c.Deliver();
        Check(cam.sets == 0 && r.ae.enabled && !r.ae.autoMode, "and nothing is put back, since nothing was changed");
    }
    {
        // Autorun and the remote command still come in by Start(): the
        // standard exposure and the full REFINE, as before.
        Rig r; Cam cam; camHooks(r, cam, 5.0, 300);
        r.c.SetRefineMode(true);
        r.c.Start();
        r.clk.Advance(1.1);
        Check(r.c.Tick(false, false, true) && r.af.refineStarts == 1 && r.af.fineTuneStarts == 0,
              "Start(): the full REFINE after the standard exposure");
    }
    {
        // In sweep mode the button is as before.
        Rig r; r.c.Press(true, true, "");
        Check(r.af.fineTuneStarts == 0 && r.c.WaitingForAE(), "sweep mode: the button settles AE for a sweep, no fine-tune");
    }
    {
        // A position that cannot be read refuses the fine-tune with the reason.
        Rig r; r.c.SetRefineMode(true);
        r.f.readFails = true;
        r.c.Press(true, true, "");
        Check(r.af.fineTuneStarts == 0 && r.LastStatus().find("The focuser's position could not be read") == 0,
              "fine-tune: refused when the position cannot be read", r.LastStatus());
    }
    if (g_fail) { printf("af_controller: %d FAILED\n", g_fail); return 1; }
    printf("af_controller: all passed\n");
    return 0;
}
