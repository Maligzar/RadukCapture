#pragma once
// ============================================================
// SunGuard.h — Phase 184.0: no slew points at the Sun, or passes it
//
// Until this phase a typed GoTo had no Sun check at all. Recall had one
// (ObservationRecord.h, 20 degrees) and the night plan had one
// (NightPlan.h, sunAvoidDeg), but the GoTo panel, the sky maps, the
// mosaic, LOCATE, the satellite desk and park all sent whatever they
// were given. An 8-inch SCT pointed at the Sun without a filter melts a
// camera in seconds, and anyone at the eyepiece or finder is hurt.
//
// Two checks, both pure so they can be tested on the bench:
//
//  1. THE END. The target's angular distance from the Sun. Done in
//     RA/Dec, which needs no site, so it works even before a site is set.
//     While the Sun is up -- or while nobody can say whether it is --
//     a target closer than the keep-out is refused.
//
//  2. THE WAY THERE. A NexStar alt-az slew drives both axes at once, at
//     the same rate, the short way round in azimuth (the same assumption
//     CordWrapTracker makes). So the tube does not travel a great circle:
//     it moves diagonally until the smaller of the two moves is done,
//     then along the remaining axis. That route is sampled every half
//     degree, and any sample inside the keep-out refuses the slew. A
//     target well clear of the Sun on the far side of it is exactly the
//     case the end check alone misses. Needs the site and the mount's
//     current position. Without a site the Sun's height is unknown, so
//     only the end is checked, and the verdict says so. With a site and
//     the Sun up but no position from the mount (just after connecting,
//     before its first reading, or a mount that will not answer), the
//     route cannot be checked, so the slew is refused: until 2026-12-15
//     it was allowed on the end alone, and that is the case a route
//     through the Sun hides in.
//
// A solar session (a full-aperture filter fitted, confirmed by the person
// at the GoTo panel) lifts the guard. Debt S4: it used to last until the
// app closed, so a session started at noon still had the guard off that
// night, with the filter long since off the tube. SolarSession, below,
// ends it at sunset, after 12 hours when no site is set (so sunset cannot
// be known), or when the person ends it. Whether to start one stays with
// the caller.
// ============================================================

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <string>

namespace raduk::core {

struct SunGuardConfig {
    // Same figure recall has used since phase 48. The night plan keeps
    // its own, wider, figure for planning.
    double keepOutDeg = 20.0;
    // The Sun counts as up above this altitude. Below the horizon by more
    // than its own radius plus refraction, the Earth is in the way.
    double sunUpAltDeg = -1.0;
    // Route sampling step.
    double stepDeg = 0.5;
};

struct SunGuardInput {
    // Target and Sun, equatorial. Always needed.
    double targetRaH = 0.0, targetDecDeg = 0.0;
    bool   sunKnown = false;
    double sunRaH = 0.0, sunDecDeg = 0.0;

    // Horizontal coordinates, for whether the Sun is up and for the
    // route. Optional: with no site set they cannot be known.
    bool   horizKnown = false;
    double sunAltDeg = 0.0, sunAzDeg = 0.0;
    double targetAltDeg = 0.0, targetAzDeg = 0.0;

    // Where the tube is now. Optional: a mount that cannot report it.
    bool   fromKnown = false;
    double fromAltDeg = 0.0, fromAzDeg = 0.0;
};

struct SunGuardVerdict {
    bool        allowed = true;
    bool        sunUp = true;          // true when unknown
    bool        routeChecked = false;
    double      endSepDeg = 180.0;     // target to Sun
    double      routeMinSepDeg = 180.0;// closest approach on the way (when checked)
    std::string why;                   // filled when refused
};

namespace sunguard_detail {
constexpr double kD2R = 3.14159265358979323846 / 180.0;

inline double Clamp1(double c) { return c > 1.0 ? 1.0 : (c < -1.0 ? -1.0 : c); }

// Great-circle separation on a sphere, both points as (lat-like, lon-like)
// in degrees. Used for RA/Dec (lon = RA*15) and for alt/az alike.
inline double SepDeg(double lat1, double lon1, double lat2, double lon2) {
    const double c = std::sin(lat1 * kD2R) * std::sin(lat2 * kD2R) +
                     std::cos(lat1 * kD2R) * std::cos(lat2 * kD2R) *
                     std::cos((lon1 - lon2) * kD2R);
    return std::acos(Clamp1(c)) / kD2R;
}

inline double Norm360(double d) {
    d = std::fmod(d, 360.0);
    return d < 0 ? d + 360.0 : d;
}

inline double ShortTurn(double from, double to) {
    double d = Norm360(to) - Norm360(from);
    while (d >  180.0) d -= 360.0;
    while (d <= -180.0) d += 360.0;
    return d;
}
} // namespace sunguard_detail

// Closest approach to the Sun along a NexStar-style slew: both axes at
// the same rate, short way round in azimuth.
inline double SlewRouteMinSunSepDeg(double fromAlt, double fromAz,
                                    double toAlt, double toAz,
                                    double sunAlt, double sunAz,
                                    double stepDeg = 0.5) {
    using namespace sunguard_detail;
    const double dAlt = toAlt - fromAlt;
    const double dAz  = ShortTurn(fromAz, toAz);
    const double span = (std::max)(std::fabs(dAlt), std::fabs(dAz));
    if (!(stepDeg > 0.0)) stepDeg = 0.5;
    const int n = (int)std::ceil(span / stepDeg);
    double best = SepDeg(fromAlt, fromAz, sunAlt, sunAz);
    for (int i = 1; i <= n; ++i) {
        const double t = (i == n) ? span : i * stepDeg;  // degrees driven per axis
        const double a = fromAlt + (dAlt >= 0 ? 1.0 : -1.0) * (std::min)(t, std::fabs(dAlt));
        const double z = fromAz  + (dAz  >= 0 ? 1.0 : -1.0) * (std::min)(t, std::fabs(dAz));
        const double s = SepDeg(a, z, sunAlt, sunAz);
        if (s < best) best = s;
    }
    return best;
}

inline SunGuardVerdict CheckSunGuard(const SunGuardInput& in,
                                     const SunGuardConfig& cfg = {}) {
    using namespace sunguard_detail;
    SunGuardVerdict v;
    if (!in.sunKnown) {
        v.allowed = false;
        v.why = "the Sun's position is not known - refusing rather than guessing";
        return v;
    }
    v.sunUp = in.horizKnown ? (in.sunAltDeg > cfg.sunUpAltDeg) : true;
    v.endSepDeg = SepDeg(in.targetDecDeg, in.targetRaH * 15.0,
                         in.sunDecDeg, in.sunRaH * 15.0);
    if (!v.sunUp) return v;   // the Earth is in the way: nothing to guard

    char b[200];
    if (v.endSepDeg < cfg.keepOutDeg) {
        v.allowed = false;
        std::snprintf(b, sizeof(b),
                      "the target is %.0f deg from the Sun - no slew ends within %.0f deg of it%s",
                      v.endSepDeg, cfg.keepOutDeg,
                      in.horizKnown ? "" : " (no site set, so the Sun is taken as up)");
        v.why = b;
        return v;
    }
    if (in.horizKnown && !in.fromKnown) {
        // The Sun is up and the way there cannot be judged: refuse rather
        // than guess that it is clear.
        v.allowed = false;
        v.why = "the mount's position could not be read, so the way there cannot be checked - "
                "no slew while the Sun is up without it";
        return v;
    }
    if (in.horizKnown && in.fromKnown) {
        v.routeChecked = true;
        v.routeMinSepDeg = SlewRouteMinSunSepDeg(in.fromAltDeg, in.fromAzDeg,
                                                 in.targetAltDeg, in.targetAzDeg,
                                                 in.sunAltDeg, in.sunAzDeg, cfg.stepDeg);
        if (v.routeMinSepDeg < cfg.keepOutDeg) {
            v.allowed = false;
            std::snprintf(b, sizeof(b),
                          "the slew would pass %.0f deg from the Sun on the way - no slew passes within %.0f deg of it",
                          v.routeMinSepDeg, cfg.keepOutDeg);
            v.why = b;
            return v;
        }
    }
    return v;
}


// Phase 184.1: manual motion. A jog is a person watching the tube, so it
// is warned, not stopped: say so once when the pointing comes inside the
// keep-out while the Sun is up, and again only after it has left by a
// margin (no chatter at the edge). Fed the current separation a few times
// a second; returns the words to say, or "".
class SunProximityWatch {
public:
    explicit SunProximityWatch(double keepOutDeg = 20.0, double rearmDeg = 2.0)
        : m_keepOut(keepOutDeg), m_rearm(rearmDeg) {}

    std::string Tick(double sepDeg, bool sunUp, bool solarSession) {
        if (!sunUp || solarSession) { m_inside = false; return {}; }
        if (!m_inside && sepDeg < m_keepOut) {
            m_inside = true;
            char b[160];
            std::snprintf(b, sizeof(b),
                          "the telescope is pointing %.0f deg from the Sun - move it away now",
                          sepDeg);
            return b;
        }
        if (m_inside && sepDeg >= m_keepOut + m_rearm) m_inside = false;
        return {};
    }
    bool Inside() const { return m_inside; }

private:
    double m_keepOut, m_rearm;
    bool   m_inside = false;
};

// Debt S4: a solar session that ends. Before, a plain flag was set at the
// GoTo panel and nothing ever cleared it but closing the app, and nothing
// on screen said the guard was off after the one notification faded.
//
// Read from any thread (the GoTo guard runs on whichever thread asks for
// the GoTo, the satellite desk on its own); Start, End and Tick come from
// the window thread.
class SolarSession {
public:
    // Without a site, sunset cannot be known: a session ends after this.
    static constexpr double kNoSiteHours = 12.0;

    void Start(double jdNow) {
        m_startJd.store(jdNow);
        m_on.store(true);
    }
    bool Active() const { return m_on.load(); }
    double StartedJd() const { return m_startJd.load(); }

    // Ends it now. True when one was running.
    bool End() { return m_on.exchange(false); }

    // A few times a minute. Returns why it ended, once, or "" while it
    // runs (or when none is running). siteKnown false: sunAltDeg is unused.
    std::string Tick(double jdNow, bool siteKnown, double sunAltDeg,
                     const SunGuardConfig& cfg = {}) {
        if (!m_on.load()) return {};
        if (siteKnown) {
            if (sunAltDeg <= cfg.sunUpAltDeg && End()) return "the Sun has set";
            return {};
        }
        if ((jdNow - m_startJd.load()) * 24.0 >= kNoSiteHours && End())
            return "12 hours have passed, and with no site set the app cannot tell when the Sun sets";
        return {};
    }

private:
    std::atomic<bool>   m_on{false};
    std::atomic<double> m_startJd{0.0};
};

} // namespace raduk::core
