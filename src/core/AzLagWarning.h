#pragma once
// Phase 219.1 (roadmap RC1): the azimuth axis that lags its motor, said on
// screen as a fault of the mount rather than one more failed calibration.
//
// 2026-12-17: three calibrations in a row failed on "the azimuth axis kept
// moving long after the motor stopped (it lags its motor)". Each time the
// notification bar said only "Calibration failed: ... press PLANET LOCK to
// try again", and pressing it again failed the same way: the lag is drag or
// slip in the azimuth axis (a loose clutch, a cable or dew strap catching
// the base as it turns, a scope out of balance), which no retry fixes. On
// 2026-12-19 the same axis dragged on calibrations that passed, and that was
// only in the log ("[CAL] az: the planet kept moving 3.1 s ... (lag)").
//
// This says what the lag is, what to check, and, once it has happened more
// than once tonight, that a retry will not help. A refused ALIGN already
// has its own warning (main.cpp doAlign), so this is the other half of RC1.
//
// UNVERIFIED(item 176): the text was written from the 12-17 and 12-19 logs;
// it has not yet been seen on the bar after a real azimuth-lag calibration.

#include <string>
#include <cstdio>
#include "GuideLaw.h"   // kCalLagMinSec

namespace raduk::core {

// Two failures more than this far apart are separate troubles (the owner
// fixed something, or moved to another target), so the count starts again.
inline constexpr double kAzLagStreakGapSec = 30.0 * 60.0;

// The calibration's own reason for an azimuth step that never settled
// (CentroidTracker.cpp, measure()).
inline bool IsAzLagFailure(const std::string& why) {
    return why.find("azimuth axis kept moving") != std::string::npos;
}

// A passing calibration whose azimuth step kept going this long is worth a
// word: the same threshold that turns on move-and-wait for altitude.
inline bool AzLagWorthWarning(float azLagSec) {
    return azLagSec >= kCalLagMinSec;
}

// Azimuth-lag failures tonight, counted in a run.
struct AzLagTally {
    int    count  = 0;
    double lastSec = -1.0;
    // Returns this failure's place in the run (1 = the first).
    int OnFailure(double nowSec) {
        if (lastSec >= 0.0 && nowSec - lastSec > kAzLagStreakGapSec) count = 0;
        ++count;
        lastSec = nowSec;
        return count;
    }
};

// What the notification bar says when a calibration failed on azimuth lag;
// `nth` is OnFailure's answer.
inline std::string AzLagFailText(int nth) {
    if (nth <= 1)
        return "Calibration failed: the azimuth axis kept moving after its motor stopped. "
               "That is drag or slip in the mount's azimuth axis, not the guiding: check the "
               "azimuth clutch is tight, no cable or dew strap catches the base as it turns, and "
               "the scope is balanced. Tracking handed back to the mount - press PLANET LOCK "
               "to try again once it turns freely.";
    char buf[360];
    std::snprintf(buf, sizeof(buf),
        "Calibration failed on azimuth lag again (%d times tonight). Pressing PLANET LOCK "
        "again will not fix it: the azimuth axis drags or slips. Check the azimuth clutch, "
        "cables and dew straps at the base, and balance, before the next try. Tracking "
        "handed back to the mount.", nth);
    return buf;
}

// What it says when a calibration passed but azimuth kept moving.
inline std::string AzLagPassText(float azLagSec) {
    char buf[300];
    std::snprintf(buf, sizeof(buf),
        "Calibrated, but the azimuth axis kept moving %.1f s after its motor stopped: drag in "
        "the azimuth axis (clutch, a cable or dew strap at the base, balance). Guiding may "
        "fall behind in azimuth; worth checking before the next target.", azLagSec);
    return buf;
}

} // namespace raduk::core
