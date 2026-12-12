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
// UNVERIFIED(item 89): the lock taken again by itself after a hand-back at the scope

namespace raduk::core {

inline constexpr double kRelockWaitSec   = 20.0;     // let the hand control settle
inline constexpr double kRelockWindowSec = 1200.0;   // 20 minutes
inline constexpr int    kRelockMaxTries  = 2;

// A GoTo in flight, from its start to its arrival. A GoTo that is
// cancelled may never report arrival, so it counts for kGoToMaxSec at most.
inline constexpr double kGoToMaxSec = 300.0;
inline bool GoToInFlight(double startedSec, double arrivedSec, double nowSec) {
    if (!(startedSec > 0.0) || arrivedSec >= startedSec) return false;
    return nowSec - startedSec < kGoToMaxSec;
}

enum class RelockStep : int { Idle, Wait, Go, GiveUp };

inline const char* RelockStepName(RelockStep s) {
    switch (s) {
        case RelockStep::Idle:   return "idle";
        case RelockStep::Wait:   return "wait";
        case RelockStep::Go:     return "go";
        case RelockStep::GiveUp: return "give up";
    }
    return "?";
}

struct RelockInputs {
    double now = 0.0;          // seconds, any steady clock
    bool   searching = false;  // the tracker is in SEARCHING (where an abandon leaves it)
    bool   planetSeen = false; // a valid centroid
    bool   recording = false;
    bool   slewing = false;
};

struct RelockState {
    bool   pending = false;
    double abandonedAt = 0.0;
    double windowStart = -1.0;
    int    tries = 0;          // tries started inside the window

    void OnAbandon(double now) {
        if (windowStart < 0.0 || now - windowStart > kRelockWindowSec) { windowStart = now; tries = 0; }
        abandonedAt = now;
        pending = true;
    }

    // Called every pass of the main loop. Go means: start the lock now
    // (and the try is counted). GiveUp comes once, when the tries in the
    // window are spent.
    RelockStep Decide(const RelockInputs& in) {
        if (!pending) return RelockStep::Idle;
        if (!in.searching) { pending = false; return RelockStep::Idle; }   // someone else took it
        if (tries >= kRelockMaxTries) { pending = false; return RelockStep::GiveUp; }
        if (in.now - abandonedAt < kRelockWaitSec || !in.planetSeen || in.recording || in.slewing)
            return RelockStep::Wait;
        ++tries;
        pending = false;
        return RelockStep::Go;
    }
};

} // namespace raduk::core
