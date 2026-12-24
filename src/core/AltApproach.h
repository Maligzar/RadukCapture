#pragma once
// Phase 219.3: a GoTo that ends with the altitude gears loaded the way the
// tube's weight pulls (the owner, 2026-12-24).
//
// The owner's 8SE is slightly front-heavy: "if it points low it struggles
// to pull it up ... I can sit the tube level and most of the time it sleeps
// fine", and the tube cannot move on the dovetail. With the imbalance that
// slight, friction decides which side of the altitude gear teeth carry the
// tube after a slew, and a slew that ended downward leaves the slack to be
// taken up by the first upward correction (the altitude slack of 2026-12-17
// and 19; 2026-12-21 measured more than 30" of it near the meridian).
//
// After a GoTo arrives, the altitude axis now moves a short way against the
// chosen direction and the same way back, so the last thing the gears did
// was lift the heavy front and the mount ends where the GoTo put it. The
// hand control's own GoTo Approach setting does this for its GoTos only;
// this covers every GoTo the app makes, whatever the hand control is set to.
//
// The weight that holds the gears there is the imbalance's torque about the
// altitude axis, which goes as cos(altitude): at 60 deg half of what it is
// level, at 75 deg a quarter. Above kAltLiftFadeDeg the lift still ends
// upward but the weight barely holds it, and the log says so; above
// kAltLiftMaxDeg (the zenith lockout's neighbourhood) it is not done.
//
// The PLANET LOCK's own preload (218.0, AltPreloadSign) is separate: it
// loads the gears the way tracking drives, for the calibration.
//
// UNVERIFIED(item 178): the 360" legs were chosen to exceed the slack
// measured on 2026-12-21; not yet seen at the scope.

#include "IMount.h"

#include <cctype>
#include <cmath>
#include <cstdio>
#include <functional>
#include <string>

namespace raduk::core {

enum class AltApproachDir { Off, Up, Down };

// rig.ini [Rig] GoToAltApproach: up (the default, for a front-heavy tube),
// down (back-heavy), off. Anything else is up.
inline AltApproachDir ParseAltApproach(const std::string& s) {
    std::string t;
    for (char c : s) if (c != ' ' && c != '\t') t += (char)std::tolower((unsigned char)c);
    if (t == "off" || t == "0" || t == "no") return AltApproachDir::Off;
    if (t == "down") return AltApproachDir::Down;
    return AltApproachDir::Up;
}

inline constexpr double kAltLiftFadeDeg = 70.0;   // above: the weight holds the gears only weakly
inline constexpr double kAltLiftMaxDeg  = 85.0;   // above: not done (near the zenith lockout)
inline constexpr double kAltLiftMinDeg  = 3.0;    // a first leg must not go below this

struct AltLiftPlan {
    bool   go       = false;
    int    finalDir = 0;        // +1 ends moving up, -1 down
    float  legAs    = 0.0f;     // each leg, arcseconds of altitude
    float  rateAs   = 0.0f;     // "/s
    int    legMs    = 0;
    double holdShare = 1.0;     // cos(alt): the weight's hold against level
    bool   weak     = false;    // above kAltLiftFadeDeg
    std::string why;            // for the log, go or not
};

inline AltLiftPlan PlanAltLift(AltApproachDir dir, double altDeg, float legAs = 360.0f, float rateAs = 120.0f) {
    AltLiftPlan p;
    p.holdShare = std::cos(altDeg * 3.14159265358979 / 180.0);
    char b[200];
    if (dir == AltApproachDir::Off) { p.why = "off (GoToAltApproach=off)"; return p; }
    if (!(legAs > 0.0f) || !(rateAs > 0.0f)) { p.why = "off (no leg)"; return p; }
    if (!std::isfinite(altDeg)) { p.why = "not done: the altitude is not known"; return p; }
    p.finalDir = dir == AltApproachDir::Up ? +1 : -1;
    const double legDeg = legAs / 3600.0;
    if (altDeg > kAltLiftMaxDeg) {
        std::snprintf(b, sizeof(b), "not done at altitude %.1f: too near the zenith, where the tube's weight holds nothing", altDeg);
        p.why = b; return p;
    }
    // The leg that goes the other way first: down for an upward finish.
    const double lowest = p.finalDir > 0 ? altDeg - legDeg : altDeg;
    const double highest = p.finalDir > 0 ? altDeg : altDeg + legDeg;
    if (lowest < kAltLiftMinDeg) {
        std::snprintf(b, sizeof(b), "not done at altitude %.1f: the first leg would go below %.0f deg", altDeg, kAltLiftMinDeg);
        p.why = b; return p;
    }
    if (highest > kAltLiftMaxDeg + legDeg) {
        std::snprintf(b, sizeof(b), "not done at altitude %.1f: the first leg would go too near the zenith", altDeg);
        p.why = b; return p;
    }
    p.go = true;
    p.legAs = legAs; p.rateAs = rateAs;
    p.legMs = (int)std::lround(1000.0 * legAs / rateAs);
    p.weak = altDeg > kAltLiftFadeDeg;
    std::snprintf(b, sizeof(b), "%s %.0f\" then %s %.0f\" at %.0f \"/s, ending %s; at altitude %.1f the tube's weight holds %.0f%% "
                  "of what it does level%s",
                  p.finalDir > 0 ? "down" : "up", legAs, p.finalDir > 0 ? "up" : "down", legAs, rateAs,
                  p.finalDir > 0 ? "upward" : "downward", altDeg, p.holdShare * 100.0,
                  p.weak ? " (weak this high: the gears may slip back to either side)" : "");
    p.why = b;
    return p;
}

// Runs a plan on the mount. wait(ms) sleeps and returns false if the move
// should stop (STOP, shutdown). The axis's positive direction is checked
// against the mount's own altitude reading after the first leg: a leg that
// went the wrong way, or not at all, stops the lift and says so. Ends with
// a stop, after which the driver puts tracking back as for any jog.
// Returns false, with why, when it did not finish.
inline bool RunAltLift(IMount& m, const AltLiftPlan& p,
                       const std::function<bool(int)>& wait, std::string& why) {
    if (!p.go) { why = p.why; return false; }
    double a0 = 0.0, z0 = 0.0, a1 = 0.0, z1 = 0.0;
    const bool haveA0 = m.GetAltAz(a0, z0);
    // direction 0 is the axis's positive way; up is positive on an alt-az fork.
    const int firstFlag = p.finalDir > 0 ? 1 : 0, finalFlag = p.finalDir > 0 ? 0 : 1;
    if (!m.SlewVariable(1, firstFlag, p.rateAs)) { why = "the mount refused the first leg"; return false; }
    if (!wait(p.legMs)) { m.StopSlew(1); why = "stopped during the first leg"; return false; }
    if (haveA0 && m.GetAltAz(a1, z1)) {
        const double movedAs = (a1 - a0) * 3600.0;
        const double wantAs = -p.finalDir * p.legAs;
        if (movedAs * wantAs <= 0.0 || std::fabs(movedAs) < 0.25 * p.legAs) {
            m.StopSlew(1);
            char b[160];
            std::snprintf(b, sizeof(b), "the first leg moved altitude %+.0f\" where %+.0f\" was due: stopped, not trusting the axis's sense",
                          movedAs, wantAs);
            why = b;
            return false;
        }
    }
    if (!m.SlewVariable(1, finalFlag, p.rateAs)) { m.StopSlew(1); why = "the mount refused the last leg"; return false; }
    if (!wait(p.legMs)) { m.StopSlew(1); why = "stopped during the last leg"; return false; }
    m.StopSlew(1);
    why = p.why;
    return true;
}

} // namespace raduk::core
