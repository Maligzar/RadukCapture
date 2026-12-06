#pragma once
// ============================================================
//  AutorunRunner — a night's runs without a hand on RECORD (phase 113)
//
//  Surface detail comes from many clean runs, each inside the
//  derotation window and each on fresh focus. This repeats that:
//  check, focus if due, record, gap, again.
//
//  It is a pure state machine for the same reason MosaicRunner is.
//  It runs for hours with nobody watching, its failures are timing
//  ones, and none of them can be rehearsed on a telescope. Tick()
//  returns an Action and the caller performs it, so every path can
//  be reached from a test with no camera and no clock.
//
//  The mount is not touched. The focuser moves only between runs.
// ============================================================

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <string>

namespace raduk::core {

class AutorunRunner {
public:
    enum class Phase {
        Idle,
        Waiting,    // the gap between runs, then the checks
        Focusing,
        Recording,
        Complete,   // finished as intended; Reason() says how
        Aborted,    // somebody stopped it
        Failed,     // something went wrong; Reason() says what
    };

    struct Config {
        int    runs          = 10;
        double runSec        = 0.0;    // how long one run should take
        double gapSec        = 15.0;   // AE gets this to correct
        int    refocusEvery  = 3;      // 0 never focuses
        // 2026-11-24: RUNS is pressed with the target centred and in focus
        // (core/RunsBaseline.h), so the first run needs no sweep before it.
        // True keeps the old order (focus, then run 1).
        bool   focusFirst    = true;
        double minAltDeg     = 20.0;

        // A target that has left the frame gets this long to come back.
        double holdLimitSec  = 120.0;

        // A sweep that never ends. Five minutes is well past the longest
        // scan the routine can run.
        double focusLimitSec = 300.0;

        // Empty runs in a row before believing it. The gate skips every
        // frame under cloud, and a file of nothing helps nobody.
        int    maxEmptyRuns  = 2;

        // Phase 114. Wait for the sky before a sweep and before a run,
        // this long at most: a run in poor seeing beats no run at all.
        bool   holdForSeeing = false;
        double seeingHoldSec = 180.0;

        // Phase 144. A due focus sweep waits while the target is in a
        // prime spell (on Jupiter: the Red Spot near the meridian, or a
        // moon or shadow on the disc), and the runs go on, for this long
        // at most. Focus drifts slowly; the spell does not come back.
        bool   deferFocusInPrime = false;
        double primeDeferMaxSec  = 1800.0;

        // Phase 157.0c. Acquisition runs on a wide frame and puts the
        // profile's frame back when it locks, so a sweep or a run started
        // during it would see the frame change under it. They wait for it
        // to end, this long at most: acquisition ends by itself (locked,
        // lost or refused), and this only catches one that never does.
        double acquireHoldSec    = 600.0;

        // Phase 182.0 (the owner, 2026-11-30): how a session is bounded,
        // chosen when it is started from GoTo or the rail. A run in
        // progress is never cut short by these; they are checked before
        // the next sweep or run, so the last file closes whole.
        //   Runs      `runs` runs, as before.
        //   Minutes   until stopMinutes have passed since the start.
        //   ClockTime until stopAtSec, on the caller's clock (the caller
        //             turns a local time such as 23:30 into it).
        //   Window    until the sky window (core/SkyConditions.h, the
        //             MOUNT CONTROL lamp) is stopWindow or worse.
        // For the last three, `runs` is a cap when above 0, else none.
        // stopOnPoorSeeing adds, to any rule, an end when the measured
        // seeing has stayed closed for poorSeeingSec.
        enum class StopRule { Runs, Minutes, ClockTime, Window };
        StopRule stopRule      = StopRule::Runs;
        double   stopMinutes   = 0.0;
        double   stopAtSec     = 0.0;
        int      stopWindow    = 3;     // SkyWindow as int: 3 = Poor
        bool     stopOnPoorSeeing = false;
        double   poorSeeingSec = 600.0;
    };

    enum class Action { None, StartFocus, StartRun, StopRun, AbortFocus };

    // What the rig says this tick. The caller fills the last four only
    // when AboutToCheck() is true: the disk call can be slow.
    struct Inputs {
        bool     recording   = false;
        bool     focusing    = false;
        // 2026-11-24: the last run is still going from RAM to disk; the
        // next sweep or run waits for it (a new recording is refused).
        bool     flushing    = false;
        uint32_t frames      = 0;       // in the current or latest run
        bool     targetSeen  = false;
        double   altDeg      = -1.0;    // 0 or below is unknown
        bool     diskHasRoom = false;
        bool     seeingOpen  = false;
        bool     prime       = false;   // phase 144
        bool     acquiring   = false;   // phase 157.0c: an auto-acquire is running
        int      skyWindow   = -1;      // phase 182.0: SkyWindow as int, -1 unknown
    };

    // Why a sequence may not start. nullptr means it may.
    static const char* Refusal(const Config& c) {
        using SR = Config::StopRule;
        if (c.stopRule == SR::Runs && c.runs < 1) return "no runs asked for";
        if (c.stopRule == SR::Minutes && c.stopMinutes <= 0.0) return "no length of time asked for";
        if (c.stopRule == SR::ClockTime && c.stopAtSec <= 0.0) return "no end time asked for";
        if (c.stopRule == SR::Window && (c.stopWindow < 1 || c.stopWindow > 4))
            return "no sky window to stop at";
        if (c.stopOnPoorSeeing && c.poorSeeingSec <= 0.0) return "no time for the seeing to stay poor";
        if (c.runSec <= 0.0)    return "no run length: set a limit";
        if (c.gapSec < 0.0)     return "the gap is negative";
        if (c.refocusEvery < 0) return "the refocus interval is negative";
        return nullptr;
    }

    // The longest one run may take: half again what was expected, and a
    // minute more so a short run is not held to a few seconds.
    static double RunLimitSec(double runSec) {
        return runSec * 1.5 + 60.0;
    }

    bool Start(const Config& c, double nowSec) {
        if (const char* why = Refusal(c)) { Fail(why); return false; }
        m_cfg       = c;
        m_done      = 0;
        m_empty     = 0;
        m_emptyRow  = 0;
        m_focusBad  = 0;
        m_sinceFocus = 0;
        m_focusDue  = c.refocusEvery > 0 && c.focusFirst;
        m_held      = false;
        m_seeingHeld   = false;
        m_seeingWaived = false;
        m_seeingGaveUp = 0;
        m_acqHeld      = false;
        m_flushHeld    = false;
        m_deferring    = false;
        m_focusDeferred = 0;
        m_stopPending = false;
        m_focusStopPending = false;
        m_reason.clear();
        m_startedAt   = nowSec;   // 182.0
        m_poorSeeing  = false;
        Enter(Phase::Waiting, nowSec);
        m_waitSec = 0.0;      // the first run has no gap before it
        return true;
    }

    // Stops wherever it is. A run in progress is closed rather than
    // abandoned, by one last StopRun from Tick.
    void Abort(const char* why) {
        if (!Running()) return;
        if (m_phase == Phase::Recording) m_stopPending = true;
        if (m_phase == Phase::Focusing)  m_focusStopPending = true;
        m_phase  = Phase::Aborted;
        m_reason = why ? why : "stopped";
    }

    // The caller could not start the run it was told to.
    void RunRefused() {
        m_phase  = Phase::Failed;
        m_reason = "the recording would not start";
    }

    // The sweep ended without finding focus. It restores where it began,
    // so the runs go on, and the summary says it happened.
    void NoteFocusFailed() { ++m_focusBad; }

    // True when Tick will run the checks, so the caller knows to fill them.
    bool AboutToCheck(double nowSec) const {
        return m_phase == Phase::Waiting && nowSec - m_entered >= m_waitSec;
    }

    Action Tick(double nowSec, const Inputs& in) {
        // Owed from an Abort or a Fail, ahead of everything else.
        if (m_stopPending) {
            m_stopPending = false;
            return Action::StopRun;
        }
        if (m_focusStopPending) {
            m_focusStopPending = false;
            return Action::AbortFocus;
        }

        const double elapsed = nowSec - m_entered;

        switch (m_phase) {
        case Phase::Waiting:
            if (elapsed < m_waitSec) break;
            return Check(nowSec, in);

        case Phase::Focusing:
            // Checked first: a focuser stuck busy is exactly what this
            // limit is for.
            if (elapsed > m_cfg.focusLimitSec) {
                Fail("the focus sweep did not finish");
                return Action::AbortFocus;
            }
            if (in.focusing) break;
            m_focusDue   = false;
            m_sinceFocus = 0;
            m_held       = false;
            Enter(Phase::Waiting, nowSec);
            m_waitSec = 0.0;
            break;

        case Phase::Recording:
            if (!in.recording) {
                RunEnded(nowSec, in.frames);
                break;
            }
            // Every stop in CaptureManager is checked when a frame
            // arrives, so a camera that died mid-run never reaches any of
            // them and the run would go on for ever.
            if (elapsed > RunLimitSec(m_cfg.runSec)) {
                Fail("a run did not end: is the camera still sending?");
                return Action::StopRun;
            }
            break;

        default:
            break;
        }
        return Action::None;
    }

    // ── Readout ────────────────────────────────────────────────
    Phase State() const { return m_phase; }
    int   Done()  const { return m_done; }
    int   Total() const { return m_cfg.runs; }
    // 182.0: Total() is the planned count only under StopRule::Runs; for
    // the other rules it is a cap, 0 for none.
    bool  Counted() const { return m_cfg.stopRule == Config::StopRule::Runs; }
    const Config& Settings() const { return m_cfg; }
    Config::StopRule Rule() const { return m_cfg.stopRule; }
    double RunSec() const { return m_cfg.runSec; }
    int   Empty() const { return m_empty; }
    int   FocusFailures() const { return m_focusBad; }
    int   SeeingGaveUp() const { return m_seeingGaveUp; }
    // Runs recorded with a sweep due and put off for a prime spell.
    int   FocusDeferred() const { return m_focusDeferred; }
    bool  DeferringFocus() const { return m_deferring; }
    // Waiting on the sky, for anything a person reads.
    bool  HoldingForSeeing() const {
        return m_phase == Phase::Waiting && m_seeingHeld;
    }
    // Waiting for an acquisition to end (157.0c).
    bool  HoldingForAcquisition() const {
        return m_phase == Phase::Waiting && m_acqHeld;
    }
    // 2026-12-06 (the owner's report 20261206_015626: "Runs is not starting
    // a Record after the first Run"; it was waiting for the seeing, and
    // nothing on screen said so). What the sequence is waiting on now, and
    // for how long at most; secLeft < 0 when there is no limit.
    enum class Wait { None, Gap, Flushing, Acquiring, TargetLost, Seeing, Focusing };
    struct WaitState { Wait what = Wait::None; double secLeft = -1.0; };
    WaitState WaitInfo(double nowSec) const {
        WaitState w;
        auto left = [&](double limit, double since) { return (std::max)(0.0, limit - (nowSec - since)); };
        if (m_phase == Phase::Focusing) { w.what = Wait::Focusing; return w; }
        if (m_phase != Phase::Waiting) return w;
        const double elapsed = nowSec - m_entered;
        if (elapsed < m_waitSec)  { w.what = Wait::Gap; w.secLeft = m_waitSec - elapsed; }
        else if (m_flushHeld)     { w.what = Wait::Flushing; }
        else if (m_acqHeld)       { w.what = Wait::Acquiring;  w.secLeft = left(m_cfg.acquireHoldSec, m_acqSince); }
        else if (m_held)          { w.what = Wait::TargetLost; w.secLeft = left(m_cfg.holdLimitSec, m_heldSince); }
        else if (m_seeingHeld)    { w.what = Wait::Seeing;     w.secLeft = left(m_cfg.seeingHoldSec, m_seeingSince); }
        return w;
    }
    const std::string& Reason() const { return m_reason; }
    bool Running() const {
        return m_phase == Phase::Waiting || m_phase == Phase::Focusing ||
               m_phase == Phase::Recording;
    }
    // Which run is under way or next, from 1.
    int Ordinal() const { return m_done + 1; }

private:
    // Phase 182.0: the session's own end, checked before anything else
    // would start. Returns true when it has finished.
    bool StopRuleMet(double nowSec, const Inputs& in) {
        using SR = Config::StopRule;
        switch (m_cfg.stopRule) {
        case SR::Minutes:
            if (nowSec - m_startedAt >= m_cfg.stopMinutes * 60.0) {
                Finish("its time is up");
                return true;
            }
            break;
        case SR::ClockTime:
            if (nowSec >= m_cfg.stopAtSec) {
                Finish("the end time was reached");
                return true;
            }
            break;
        case SR::Window:
            if (in.skyWindow >= 0 && in.skyWindow >= m_cfg.stopWindow) {
                Finish("the sky window fell to the stop level");
                return true;
            }
            break;
        default:
            break;
        }
        if (m_cfg.stopOnPoorSeeing) {
            if (!in.seeingOpen) {
                if (!m_poorSeeing) { m_poorSeeing = true; m_poorSince = nowSec; }
                if (nowSec - m_poorSince >= m_cfg.poorSeeingSec) {
                    Finish("the seeing stayed poor");
                    return true;
                }
            } else {
                m_poorSeeing = false;
            }
        }
        return false;
    }

    Action Check(double nowSec, const Inputs& in) {
        if (StopRuleMet(nowSec, in)) return Action::None;   // 182.0
        // Below the floor it is not coming back tonight, so this is an
        // end rather than a fault. Checked ahead of the target because a
        // sinking planet may have left the frame for that reason.
        if (in.altDeg > 0.0 && in.altDeg < m_cfg.minAltDeg) {
            Finish("the target went below the altitude floor");
            return Action::None;
        }
        if (!in.diskHasRoom) {
            Fail("no room on the capture disk for another run");
            return Action::None;
        }
        // 2026-12-06: held, not silent: WaitInfo() says so.
        if (in.flushing) {
            if (!m_flushHeld) { m_flushHeld = true; m_flushSince = nowSec; }
            return Action::None;
        }
        m_flushHeld = false;
        // 157.0c: ahead of the target, because on the wide frame the
        // target may not be found yet, and that is not it leaving.
        if (in.acquiring) {
            if (!m_acqHeld) { m_acqHeld = true; m_acqSince = nowSec; }
            if (nowSec - m_acqSince > m_cfg.acquireHoldSec)
                Fail("acquisition did not finish");
            return Action::None;
        }
        m_acqHeld = false;

        if (!in.targetSeen) {
            if (!m_held) { m_held = true; m_heldSince = nowSec; }
            if (nowSec - m_heldSince > m_cfg.holdLimitSec)
                Fail("the target left the frame and did not come back");
            return Action::None;
        }
        m_held = false;

        // Before the sweep as well as the run: a V-curve fitted in bad
        // seeing is a worse focus. Giving up holds for the whole cycle,
        // or the wait would start again after the sweep.
        if (m_cfg.holdForSeeing && !m_seeingWaived) {
            if (!in.seeingOpen) {
                if (!m_seeingHeld) { m_seeingHeld = true; m_seeingSince = nowSec; }
                if (nowSec - m_seeingSince <= m_cfg.seeingHoldSec)
                    return Action::None;
                m_seeingWaived = true;
                ++m_seeingGaveUp;
            }
            m_seeingHeld = false;
        }

        if (m_focusDue) {
            bool defer = false;
            if (m_cfg.deferFocusInPrime && in.prime) {
                if (!m_deferring) { m_deferring = true; m_deferSince = nowSec; }
                defer = nowSec - m_deferSince <= m_cfg.primeDeferMaxSec;
            }
            if (!defer) {
                m_deferring = false;
                Enter(Phase::Focusing, nowSec);
                return Action::StartFocus;
            }
            ++m_focusDeferred;
        } else {
            m_deferring = false;
        }
        m_seeingWaived = false;
        Enter(Phase::Recording, nowSec);
        return Action::StartRun;
    }

    void RunEnded(double nowSec, uint32_t frames) {
        ++m_done;
        ++m_sinceFocus;
        if (frames == 0) { ++m_empty; ++m_emptyRow; }
        else             { m_emptyRow = 0; }

        if (m_emptyRow >= m_cfg.maxEmptyRuns) {
            Fail("runs are coming back empty: cloud, or the gate is shut");
            return;
        }
        if (m_cfg.stopRule == Config::StopRule::Runs ? m_done >= m_cfg.runs
                                                     : (m_cfg.runs > 0 && m_done >= m_cfg.runs)) {
            Finish(m_cfg.stopRule == Config::StopRule::Runs ? "all runs done" : "the run cap was reached");
            return;
        }
        if (m_cfg.refocusEvery > 0 && m_sinceFocus >= m_cfg.refocusEvery)
            m_focusDue = true;
        Enter(Phase::Waiting, nowSec);
        m_waitSec = m_cfg.gapSec;
    }

    void Enter(Phase p, double nowSec) { m_phase = p; m_entered = nowSec; }
    void Finish(const char* why) { m_phase = Phase::Complete; m_reason = why; }
    void Fail(const char* why)   { m_phase = Phase::Failed;   m_reason = why; }

    Config m_cfg;
    Phase  m_phase      = Phase::Idle;
    double m_entered    = 0.0;
    double m_waitSec    = 0.0;
    double m_heldSince  = 0.0;
    bool   m_held       = false;
    int    m_done       = 0;
    int    m_empty      = 0;
    int    m_emptyRow   = 0;
    int    m_focusBad   = 0;
    int    m_sinceFocus = 0;
    bool   m_focusDue   = false;
    bool   m_seeingHeld   = false;
    bool   m_seeingWaived = false;
    double m_seeingSince  = 0.0;
    bool   m_acqHeld      = false;
    double m_acqSince     = 0.0;
    bool   m_flushHeld    = false;   // 2026-12-06
    double m_flushSince   = 0.0;
    int    m_seeingGaveUp = 0;
    bool   m_deferring    = false;
    double m_deferSince   = 0.0;
    int    m_focusDeferred = 0;
    bool   m_stopPending = false;
    bool   m_focusStopPending = false;
    std::string m_reason;
    double m_startedAt   = 0.0;    // 182.0
    bool   m_poorSeeing  = false;
    double m_poorSince   = 0.0;
};

// How long a run will take: the derotation window when there is one,
// because it is what the run is held to. Otherwise the limit that is set.
// 0 means unknown, which Refusal turns away. A frame limit needs the rate.
inline double AutorunRunSec(double derotWindowSec, bool limitByFrames,
                            uint32_t limitFrames, double limitTimeSec,
                            double fps) {
    double limit = 0.0;
    if (limitByFrames) {
        if (limitFrames > 0 && fps > 0.0) limit = limitFrames / fps;
    } else {
        limit = limitTimeSec > 0.0 ? limitTimeSec : 0.0;
    }
    if (derotWindowSec <= 0.0) return limit;
    return (limit > 0.0 && limit < derotWindowSec) ? limit : derotWindowSec;
}

// Bytes one run will write, a tenth over for the sidecars and the
// frames a rate estimate misses.
inline uint64_t AutorunRunBytes(int width, int height, int bitDepth,
                                double fps, double runSec) {
    if (width <= 0 || height <= 0 || fps <= 0.0 || runSec <= 0.0) return 0;
    const double frame = (double)width * height * (bitDepth > 8 ? 2 : 1);
    return (uint64_t)(frame * fps * runSec * 1.1);
}

// Nothing here has run through a night on a real rig. Every path is
// exercised by tests/autorun.cpp, which is a different claim.
inline constexpr bool AUTORUN_PROVEN_ON_SKY = false;


// 2026-12-06: what a person reads while RUNS waits between runs. Short,
// for a button: "SEEING 2:12", "WRITING", "GAP 0:09"; empty when nothing
// is holding it.
inline std::string RunsWaitText(const AutorunRunner::WaitState& w) {
    using W = AutorunRunner::Wait;
    const char* what = "";
    switch (w.what) {
    case W::Gap:        what = "GAP";        break;
    case W::Flushing:   what = "WRITING";    break;
    case W::Acquiring:  what = "LOCKING";    break;
    case W::TargetLost: what = "NO TARGET";  break;
    case W::Seeing:     what = "SEEING";     break;
    case W::Focusing:   what = "FOCUS";      break;
    default:            return {};
    }
    if (w.secLeft < 0.0) return what;
    const int s = (int)(w.secLeft + 0.999);
    char b[32];
    std::snprintf(b, sizeof b, "%s %d:%02d", what, s / 60, s % 60);
    return b;
}

// The log line when a wait begins: what it waits on and the most it waits.
inline std::string RunsWaitLine(const AutorunRunner::WaitState& w, int ordinal) {
    using W = AutorunRunner::Wait;
    char b[200];
    switch (w.what) {
    case W::Flushing:
        std::snprintf(b, sizeof b, "[AUTORUN] run %d waits for the last run to finish writing to disk (FLUSHING)\n", ordinal);
        return b;
    case W::TargetLost:
        std::snprintf(b, sizeof b, "[AUTORUN] run %d waits for the target to come back into the frame: %.0f s at most, then the sequence ends\n",
                      ordinal, w.secLeft);
        return b;
    case W::Seeing:
        std::snprintf(b, sizeof b, "[AUTORUN] run %d waits for the seeing: %.0f s at most, then it goes anyway (AutorunSeeingPct=0 never waits)\n",
                      ordinal, w.secLeft);
        return b;
    default:
        return {};
    }
}
} // namespace raduk::core
