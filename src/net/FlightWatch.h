#pragma once
// ============================================================
// FlightWatch.h -- phase 204.1: each aircraft's path through this sky
//
// Phase 204.0 (FlightFeed.h) gives a position, a height, a speed and a
// track for each aircraft round the site; phase 213.0 (sky/AircraftSky.h)
// turns one position into altitude, azimuth and range from the site. This
// joins the two: an aircraft's dead-reckoned path over the next seconds,
// one point a step, as seen from the site, so the map, the preview label
// (204.2), the recording's tag (204.3) and the crossing warning (204.4)
// all ask one question the same way: how close does it come to where the
// scope points, when, and how fast is it moving across the sky?
//
// Height: the GNSS height when the feed has it, else the pressure
// altitude corrected by the day's sea-level pressure (NaN = no weather,
// used as it is). The dead reckoning stops at kFlightMaxExtrapolateSec
// after the fix, so an older fix gives a shorter path; the path only ever
// says what the fix can support.
//
// Accuracy, inferred from the plan's budget and not yet measured: a fix
// 10 s old is good to about 100 m along its track, about 0.6 deg at 10 km.
// So from the internet feed this can say "near the field"; only a fresh
// fix from a receiver can say "in the field".
//
// Pure: no Windows. tests/flight_watch.cpp gates it.
// ============================================================

#include <cmath>
#include <vector>

#include "FlightFeed.h"
#include "../sky/AircraftSky.h"

namespace raduk::net {

struct FlightSite {
    double latDeg = 0.0, lonDeg = 0.0, elevM = 0.0;
};

// The height to place a predicted position at: the feed's GNSS height as
// dead-reckoned, else the pressure altitude (dead-reckoned the same way)
// corrected by the day's pressure.
inline double PredictedHeightFt(const Aircraft& a, const PredictedPosition& p, double seaLevelHpa) {
    const double ft = std::isfinite(p.altFt) ? p.altFt : a.BestAltFt();
    if (a.AltIsGeometric()) return ft;
    return raduk::sky::PressureAltToTrueFt(ft, seaLevelHpa);
}

// UNVERIFIED(item 188): a predicted pass matched against a plane seen crossing near the scope
// The aircraft's path as seen from the site, from now to aheadSec later
// (or as far as its fix can be dead-reckoned), one point every stepSec.
// Empty when it cannot be placed now.
inline std::vector<raduk::sky::AirTrackPt> AircraftSkyTrack(const Aircraft& a, double nowUnix,
                                                            const FlightSite& site, double seaLevelHpa,
                                                            double aheadSec = 30.0, double stepSec = 1.0) {
    std::vector<raduk::sky::AirTrackPt> out;
    if (a.onGround || !a.HasAlt() || stepSec <= 0.0) return out;
    const int n = (int)std::floor(aheadSec / stepSec + 1e-9);
    out.reserve((size_t)n + 1);
    for (int i = 0; i <= n; ++i) {
        const double t = i * stepSec;
        const PredictedPosition p = PredictAircraft(a, nowUnix + t);
        if (!p.ok) break;
        const double ft = PredictedHeightFt(a, p, seaLevelHpa);
        if (!std::isfinite(ft)) break;
        const auto l = raduk::sky::AircraftLookAt(site.latDeg, site.lonDeg, site.elevM, p.latDeg, p.lonDeg, ft);
        raduk::sky::AirTrackPt q;
        q.t = t; q.altDeg = l.altDeg; q.azDeg = l.azDeg; q.rangeKm = l.rangeKm;
        out.push_back(q);
    }
    return out;
}

} // namespace raduk::net
