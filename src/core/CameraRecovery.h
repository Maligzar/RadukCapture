#pragma once
// ============================================================
// CameraRecovery.h -- debt C6: SDK errors that are not a timeout
//
// The capture loop knew three outcomes of a failed GetFrame: a timeout
// (routine at long exposures), a removed or closed camera (the
// self-healing path), and everything else, which it counted as a
// timeout. A timeout blocks for its full wait; most other SDK errors
// return at once. So a camera stuck returning one of them spun the
// TIME_CRITICAL capture thread flat out, and when the wedge restart then
// failed, nothing escalated: the camera was flagged and never re-opened.
//
// Two small rules, pure so tests/camera_replug.cpp checks them:
//   - OtherErrorBackoff: a growing pause after each such error
//     (1, 2, 4 ... ms, capped at kOtherErrorMaxSleepMs), cleared by a
//     frame. The wedge clock still runs, so a restart still comes when
//     nothing has arrived for the wedge budget.
//   - RestartEscalation: after kReconnectAfterRestarts wedge
//     restarts with no frame in between, whether the restart call itself
//     failed or it succeeded and frames still did not come, try a full
//     re-open (ICamera::Reconnect), the same step that brings a replugged
//     camera back. Only a frame clears the count.
// ============================================================

#include <algorithm>

namespace raduk::core {

inline constexpr int kOtherErrorMaxSleepMs = 200;
// UNVERIFIED(item 113): a camera returning SDK errors re-opens itself after three restarts without a frame
inline constexpr int kReconnectAfterRestarts = 3;

struct OtherErrorBackoff {
    int consecutive = 0;
    // The pause to take after this error.
    int NextSleepMs() {
        const int shift = (std::min)(consecutive, 8);
        ++consecutive;
        return (std::min)(1 << shift, kOtherErrorMaxSleepMs);
    }
    void Reset() { consecutive = 0; }
};

struct RestartEscalation {
    int withoutFrame = 0;
    // Feed each wedge restart. True: try a full re-open now.
    bool OnRestart() {
        if (++withoutFrame < kReconnectAfterRestarts) return false;
        withoutFrame = 0;   // the next three earn the next try
        return true;
    }
    void Reset() { withoutFrame = 0; }   // a frame arrived
};

} // namespace raduk::core
