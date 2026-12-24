#pragma once
// ============================================================
// RelockPolicy.h - Phase 202.2: lock again after a hand-back
// ============================================================
//
// 2026-12-12, 04:56:41: the runaway watch abandoned the lock at Jupiter's
// meridian and handed tracking back to the hand control. The app went to
// SEARCHING and stayed there: the hand control held the planet, but
// nothing locked again, and runs went on with the planet sliding off its
// spot until the owner noticed ("it will not pick back up").
//
// Now, after an abandon, the lock is tried again by itself: once the
// planet is seen, no run is recording (a calibration moves the mount;
// the runs sequence already waits while an auto-acquire runs), no GoTo is
// moving and kRelockWaitSec have passed. At most kRelockMaxTries in any
// kRelockWindowSec; past that it says so and leaves it to PLANET LOCK.
// Anything else that takes the tracker out of SEARCHING (STOP, a GoTo's
// own lock, PLANET LOCK) ends the wait.
//
// 2026-12-12, 05:07, from the night's telemetry: a lock taken again at
// the meridian fails. Jupiter's altitude rate was -1.14 "/s, so the
// altitude axis sat in its gears' slack, and calibration failed with "the
// altitude axis kept moving long after the motor stopped". So a relock also
// waits while the planet's altitude rate, from the sky model, is below
// kRelockMinAltRateAs (the guide law's own slow-axis line, reverseGuardMinBase).
// The hand control keeps tracking meanwhile, and the wait counts no try.
//
// Phase 218.0, 2026-12-20, 03:40:51: the lock was abandoned with Jupiter
// still in the 480x360 frame while a run recorded. This waited for the run
// to end (03:42:22); the planet drifted out at 03:41:41. When the abandon
// kept its calibration (the altitude motor fell behind, CentroidTracker
// LastAbortKeptCalibration), nothing has to be measured again: Resume
// comes after kRelockKeptWaitSec, while a run records and whatever the
// altitude rate, once the planet is seen. It counts as a try. If the
// resume cannot start, the caller says so with OnResumeFailed and the
// ordinary wait (and its calibration) follows.
//
// UNVERIFIED(item 95): the lock taken again by itself after a hand-back at the scope

namespace raduk::core {

inline constexpr double kRelockWaitSec   = 20.0;     // let the hand control settle
inline constexpr double kRelockWindowSec = 1200.0;   // 20 minutes
inline constexpr int    kRelockMaxTries  = 2;
inline constexpr double kRelockMinAltRateAs = 5.0;  // "/s; equals GuideLawParams::reverseGuardMinBase
inline constexpr double kRelockRateUnknown  = 1e9;  // no sky model, no mount position: no altitude wait
inline constexpr double kRelockKeptWaitSec  = 2.0;  // phase 218.0: a kept calibration resumes this soon

// A GoTo in flight, from its start to its arrival. A GoTo that is
// cancelled may never report arrival, so it counts for kGoToMaxSec at most.
inline constexpr double kGoToMaxSec = 300.0;
inline bool GoToInFlight(double startedSec, double arrivedSec, double nowSec) {
    if (!(startedSec > 0.0) || arrivedSec >= startedSec) return false;
    return nowSec - startedSec < kGoToMaxSec;
}

enum class RelockStep : int { Idle, Wait, Go, GiveUp, SlowAlt, Resume };

inline const char* RelockStepName(RelockStep s) {
    switch (s) {
        case RelockStep::Idle:   return "idle";
        case RelockStep::Wait:   return "wait";
        case RelockStep::Go:     return "go";
        case RelockStep::GiveUp: return "give up";
        case RelockStep::SlowAlt: return "slow altitude";
        case RelockStep::Resume: return "resume";
    }
    return "?";
}

struct RelockInputs {
    double now = 0.0;          // seconds, any steady clock
    bool   searching = false;  // the tracker is in SEARCHING (where an abandon leaves it)
    bool   planetSeen = false; // a valid centroid
    bool   recording = false;
    bool   slewing = false;
    double altRateAs = kRelockRateUnknown;   // |the planet's altitude rate|, "/s, from the sky model
};

struct RelockState {
    bool   pending = false;
    double abandonedAt = 0.0;
    double windowStart = -1.0;
    int    tries = 0;          // tries started inside the window
    bool   slowAltSaid = false; // SlowAlt is returned once per wait
    bool   calKept = false;     // phase 218.0: the abandon kept its calibration

    void OnAbandon(double now, bool keptCalibration = false) {
        if (windowStart < 0.0 || now - windowStart > kRelockWindowSec) { windowStart = now; tries = 0; }
        abandonedAt = now;
        pending = true;
        slowAltSaid = false;
        calKept = keptCalibration;
    }
    // Phase 218.0: the resume could not start; wait as for any abandon.
    void OnResumeFailed() { calKept = false; pending = true; }

    // Called every pass of the main loop. Go means: start the lock now
    // (and the try is counted). GiveUp comes once, when the tries in the
    // window are spent. SlowAlt comes once, when the only thing it waits
    // on is a slow altitude axis; after that it reads Wait.
    RelockStep Decide(const RelockInputs& in) {
        if (!pending) return RelockStep::Idle;
        if (!in.searching) { pending = false; return RelockStep::Idle; }   // someone else took it
        if (tries >= kRelockMaxTries) { pending = false; return RelockStep::GiveUp; }
        if (calKept) {
            if (in.now - abandonedAt < kRelockKeptWaitSec || !in.planetSeen || in.slewing) return RelockStep::Wait;
            ++tries;
            pending = false;
            calKept = false;
            return RelockStep::Resume;
        }
        if (in.now - abandonedAt < kRelockWaitSec || !in.planetSeen || in.recording || in.slewing)
            return RelockStep::Wait;
        if (in.altRateAs < kRelockMinAltRateAs) {
            if (slowAltSaid) return RelockStep::Wait;
            slowAltSaid = true;
            return RelockStep::SlowAlt;
        }
        ++tries;
        pending = false;
        return RelockStep::Go;
    }
};

} // namespace raduk::core
