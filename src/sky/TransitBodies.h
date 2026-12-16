// ============================================================
//  TransitBodies -- phase 190.1: the six bodies the transit planner
//  looks for crossings of, seen from the site
//
//  TransitPlan.h (190.0) asks each body for its topocentric J2000
//  RA/Dec and its apparent radius. This file answers for the Moon, the
//  Sun, Venus, Mars, Jupiter and Saturn from the ephemerides the app
//  already carries, with the observer's parallax applied:
//
//   - The Moon: LunarViewAt with the site (up to a degree from the
//     geocentric place, and the satellite's whole miss is arcseconds).
//   - The Sun and the planets: the geocentric place and distance, turned
//     into a vector of date, less the observer's own vector, and back.
//     The Sun moves 9" this way; Venus near inferior conjunction about
//     30", which is more than its radius, so it is not optional.
//
//  The radius is the disc: Saturn's globe, not its rings (a crossing of
//  the rings alone is a near miss here, which is how it is imaged).
//  Times are UT Julian dates.
// ============================================================

#pragma once

#include "Ephemeris.h"     // J2000ToDate
#include "SkyObject.h"
#include "TransitPlan.h"

#include <cmath>
#include <string>
#include <vector>

namespace raduk::sky {

namespace transit_bodies_detail {

constexpr double kMoonRadiusKm = 1737.4;
constexpr double kSunRadiusKm  = 695700.0;

inline LVec Unit(double raH, double decDeg) {
    const double a = DegToRad(raH * 15.0), d = DegToRad(decDeg);
    return {std::cos(d) * std::cos(a), std::cos(d) * std::sin(a), std::sin(d)};
}

// A geocentric J2000 place and distance, seen from the observer.
inline void Topocentric(double jdUt, const LunarObserver& o, double raH, double decDeg,
                        double distKm, double radiusKm,
                        double& raOut, double& decOut, double& radiusArcsec) {
    const double td = JdTdFromUt(jdUt);
    const LVec geo = J2000ToDate(Unit(raH, decDeg), td) * distKm;
    const LVec rel = geo - ObserverVectorKm(o, jdUt);
    VecToRaDec(DateToJ2000(rel, td), raOut, decOut);
    const double d = rel.Len();
    radiusArcsec = d > radiusKm ? std::asin(radiusKm / d) / DegToRad(1.0) * 3600.0 : 0.0;
}

} // namespace transit_bodies_detail

// The Moon, from the site.
inline bool TransitMoonAt(double jdUt, const LunarObserver& o,
                          double& raH, double& decDeg, double& radiusArcsec) {
    const LunarView v = LunarViewAt(jdUt, o);
    if (!(v.distKm > transit_bodies_detail::kMoonRadiusKm)) return false;
    raH = v.raHours;
    decDeg = v.decDeg;
    radiusArcsec = std::asin(transit_bodies_detail::kMoonRadiusKm / v.distKm) / DegToRad(1.0) * 3600.0;
    return true;
}

// The Sun, from the site.
inline bool TransitSunAt(double jdUt, const LunarObserver& o,
                         double& raH, double& decDeg, double& radiusArcsec) {
    double ra = 0.0, dec = 0.0;
    SunRADec(jdUt, ra, dec);
    const double dist = SunDistanceKm(jdUt);
    if (!(dist > 0.0)) return false;
    transit_bodies_detail::Topocentric(jdUt, o, ra, dec, dist, transit_bodies_detail::kSunRadiusKm,
                                       raH, decDeg, radiusArcsec);
    return true;
}

// A planet by name ("Venus", "Mars", "Jupiter", "Saturn"), from the site.
inline bool TransitPlanetAt(const std::string& name, double jdUt, const LunarObserver& o,
                            double& raH, double& decDeg, double& radiusArcsec) {
    const PlanetElements* el = nullptr;
    for (const auto& e : kPlanets)
        if (name == e.name) { el = &e; break; }
    const PlanetBody* body = nullptr;
    for (const auto& b : kPlanetBodies)
        if (name == b.name) { body = &b; break; }
    if (!el || !body) return false;
    double ra = 0.0, dec = 0.0, distAu = 0.0;
    if (!PlanetRADec(*el, jdUt, ra, dec, &distAu) || !(distAu > 0.0)) return false;
    transit_bodies_detail::Topocentric(jdUt, o, ra, dec, distAu * AU_KM, body->radiusKm,
                                       raH, decDeg, radiusArcsec);
    return true;
}

// The names, in the order the planner lists bodies.
inline const std::vector<std::string>& TransitBodyNames() {
    static const std::vector<std::string> k = { "Moon", "Sun", "Venus", "Mars", "Jupiter", "Saturn" };
    return k;
}

// The bodies the planner searches. The Sun is always searched and
// always marked: pointing at it needs a solar session (phase 184), and
// that is decided where the telescope is moved, not here.
inline std::vector<TransitBody> StandardTransitBodies() {
    std::vector<TransitBody> out;
    for (const auto& n : TransitBodyNames()) {
        TransitBody b;
        b.name = n;
        if (n == "Moon") {
            b.where = [](double jd, const LunarObserver& o, double& r, double& d, double& rad) {
                return TransitMoonAt(jd, o, r, d, rad);
            };
        } else if (n == "Sun") {
            b.isSun = true;
            b.where = [](double jd, const LunarObserver& o, double& r, double& d, double& rad) {
                return TransitSunAt(jd, o, r, d, rad);
            };
        } else {
            b.where = [n](double jd, const LunarObserver& o, double& r, double& d, double& rad) {
                return TransitPlanetAt(n, jd, o, r, d, rad);
            };
        }
        out.push_back(std::move(b));
    }
    return out;
}

} // namespace raduk::sky
