#pragma once
// ============================================================
// SatSunGuard.h — the Sun guard for anything the satellite desk flies
//
// Phase 184.0 put the Sun guard on every GoTo (MountProxy::SetGoToGuard).
// The satellite desk was the one path it did not cover, because after
// its single GoTo the desk FLIES the mount by rate commands, at up to
// 3 deg/s, and no rate command passes the GoTo guard. Worse, the desk
// ignored the GoTo's answer: a refused GoTo left the tracker counting
// down to the pass and then flying from wherever the tube happened to
// be. That was debt item S3.
//
// Three checks close it, all pure so the bench can rehearse them:
//
//  1. BEFORE IT STARTS. The whole window is sampled every couple of
//     seconds, and a pass that comes inside the keep-out while the Sun
//     is up is refused with nothing moved (PassMinSunSepDeg).
//  2. THE GOTO'S ANSWER. A refused GoTo ends the run at once
//     (SatTracker::GoToRefused).
//  3. WHILE IT FLIES. Every tick the tracker is told how close the
//     target, the target a few seconds on, and the tube itself are to
//     the Sun (SunSepIfUp), and stops both axes inside the keep-out.
//
// A solar session, or RADUK_EMU_SUNGUARD=0 in the emulator, lifts all
// three, exactly as it lifts the GoTo guard. That decision is the
// caller's; these functions only measure.
// ============================================================

#include <functional>

#include "SunGuard.h"
#include "../sky/SatPass.h"

namespace raduk::core {

// Where the Sun is in this site's sky.
inline void SunAltAzAt(double jdUt, const raduk::sky::LunarObserver& site,
                       double& altDeg, double& azDeg) {
    raduk::sky::LocalHorizon(raduk::sky::SunDirectionOfDate(jdUt), jdUt, site,
                             altDeg, azDeg);
}

// How far an alt/az point is from the Sun, or -1 when the Sun is down
// (the Earth is in the way: nothing to guard).
inline double SunSepIfUp(double jdUt, const raduk::sky::LunarObserver& site,
                         double altDeg, double azDeg,
                         double sunUpAltDeg = SunGuardConfig{}.sunUpAltDeg) {
    double sAlt = 0.0, sAz = 0.0;
    SunAltAzAt(jdUt, site, sAlt, sAz);
    if (sAlt <= sunUpAltDeg) return -1.0;
    return sunguard_detail::SepDeg(altDeg, azDeg, sAlt, sAz);
}

// The closest a pass comes to the Sun, over [fromJd, toJd], counting only
// moments when the Sun is up. 180 when it never is. `look` is whatever
// predicts the target (elements or a JPL table); a sample it cannot
// answer is skipped.
inline double PassMinSunSepDeg(
        const std::function<raduk::sky::SatLook(double)>& look,
        double fromJd, double toJd, const raduk::sky::LunarObserver& site,
        double stepSec = 2.0,
        double sunUpAltDeg = SunGuardConfig{}.sunUpAltDeg) {
    double best = 180.0;
    if (!look || !(toJd > fromJd)) return best;
    if (!(stepSec > 0.0)) stepSec = 2.0;
    const double step = stepSec / 86400.0;
    const int n = (int)((toJd - fromJd) / step) + 1;
    for (int i = 0; i <= n; ++i) {
        const double jd = (i == n) ? toJd : fromJd + i * step;
        const raduk::sky::SatLook l = look(jd);
        if (!l.ok) continue;
        const double s = SunSepIfUp(jd, site, l.altDeg, l.azDeg, sunUpAltDeg);
        if (s >= 0.0 && s < best) best = s;
    }
    return best;
}

} // namespace raduk::core
