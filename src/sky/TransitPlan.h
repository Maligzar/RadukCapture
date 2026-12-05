// ============================================================
//  TransitPlan -- phase 190.0: when a satellite crosses the Moon, the
//  Sun or a planet from here, and how far to drive to be on the line
//
//  The ISS crossing the Moon takes about half a second; seen from a
//  few kilometres to the side it misses. The app already propagates the
//  elements (Sgp4.h, phase 116) and knows where the bodies are, so it
//  can find the crossings itself, offline, from the cached elements.
//
//  The search: every pass of the satellite over the window, at 5 s
//  steps while both are above the horizon; where the separation comes
//  within 3 deg, the closest approach is found by golden-section on the
//  separation. A crossing is a closest approach inside the body's
//  radius; a near miss is one inside `nearMissRadii` radii.
//
//  "How far to drive" is solved, not assumed: the observer is moved 1
//  km north and 1 km east, the satellite's offset from the body's
//  centre at closest approach is measured each time, and the 2x2
//  linear system says which ground move brings the offset to zero
//  (the centreline), and how wide the band is where it still crosses.
//  The satellite moves along its track meanwhile, so this is the
//  move to the centreline, not to the time of the original approach.
//
//  Element age is carried on every prediction: most of a stale set's
//  error is timing, which moves the line along the track (SatPass.h).
//  Times are UT Julian dates.
// ============================================================

#pragma once

#include "SatPass.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

namespace raduk::sky {

// Where a body is from the observer: topocentric J2000 RA/Dec and its
// apparent radius. Returns false if unknown.
using TransitBodyFn = std::function<bool(double jdUt, const LunarObserver& o,
                                         double& raHours, double& decDeg, double& radiusArcsec)>;

struct TransitBody {
    std::string name;
    TransitBodyFn where;
    bool isSun = false;   // needs a solar session (184) to point at
};

struct TransitEvent {
    std::string body;
    double jd = 0.0;                 // closest approach
    double sepArcsec = 0.0;          // centre to centre
    double radiusArcsec = 0.0;
    bool   crossing = false;         // sep < radius
    double durationSec = 0.0;        // on the disc, if crossing
    double altDeg = 0.0, azDeg = 0.0;
    double rangeKm = 0.0;
    double offsetE = 0.0, offsetN = 0.0;  // arcsec, satellite from body centre
    // The ground move to the centreline, and the band's half-width there.
    bool   driveSolved = false;
    double driveNorthKm = 0.0, driveEastKm = 0.0, driveKm = 0.0;
    double bandHalfWidthKm = 0.0;
    double elementsAgeDays = 0.0;
    bool   isSun = false;
};

struct TransitSearch {
    double minAltDeg = 15.0;
    double coarseStepSec = 5.0;
    double refineWithinDeg = 3.0;
    double nearMissRadii = 6.0;
};

namespace transit_detail {

constexpr double kArcsecPerDeg = 3600.0;

// Satellite offset from the body centre on the sky, arcsec (east, north).
inline bool Offset(const Sgp4& s, const TransitBody& b, double jd, const LunarObserver& o,
                   double& e, double& n, double& radius, SatLook* lookOut = nullptr) {
    const SatLook l = SatLookAt(s, jd, o);
    if (!l.ok) return false;
    double ra = 0, dec = 0;
    if (!b.where(jd, o, ra, dec, radius)) return false;
    double dRa = (l.raHours - ra) * 15.0;
    while (dRa > 180) dRa -= 360;
    while (dRa < -180) dRa += 360;
    e = dRa * std::cos(DegToRad(0.5 * (dec + l.decDeg))) * kArcsecPerDeg;
    n = (l.decDeg - dec) * kArcsecPerDeg;
    if (lookOut) *lookOut = l;
    return true;
}

inline double Sep(const Sgp4& s, const TransitBody& b, double jd, const LunarObserver& o) {
    double e = 0, n = 0, r = 0;
    if (!Offset(s, b, jd, o, e, n, r)) return 1e12;
    return std::hypot(e, n);
}

// Closest approach in [a, c] by golden-section.
inline double Closest(const Sgp4& s, const TransitBody& b, const LunarObserver& o, double a, double c) {
    const double g = 0.3819660112501051;
    double x1 = a + g * (c - a), x2 = c - g * (c - a);
    double f1 = Sep(s, b, x1, o), f2 = Sep(s, b, x2, o);
    for (int i = 0; i < 80 && (c - a) * 86400.0 > 1e-4; ++i) {
        if (f1 < f2) { c = x2; x2 = x1; f2 = f1; x1 = a + g * (c - a); f1 = Sep(s, b, x1, o); }
        else         { a = x1; x1 = x2; f1 = f2; x2 = c - g * (c - a); f2 = Sep(s, b, x2, o); }
    }
    return 0.5 * (a + c);
}

// Minimum separation and its offset over a short window around jd.
inline bool ClosestOffset(const Sgp4& s, const TransitBody& b, const LunarObserver& o, double jd,
                          double& e, double& n) {
    const double w = 20.0 / 86400.0;
    const double t = Closest(s, b, o, jd - w, jd + w);
    double r = 0;
    return Offset(s, b, t, o, e, n, r);
}

inline LunarObserver Moved(const LunarObserver& o, double northKm, double eastKm) {
    LunarObserver m = o;
    m.latDeg += northKm / 111.195;
    m.lonDeg += eastKm / (111.195 * std::cos(DegToRad(o.latDeg)));
    return m;
}

// Signed perpendicular miss: the offset's component across the
// satellite's apparent track, from two samples either side.
inline bool CrossTrack(const Sgp4& s, const TransitBody& b, const LunarObserver& o, double jd,
                       double& miss) {
    double e = 0, n = 0;
    if (!ClosestOffset(s, b, o, jd, e, n)) return false;
    // The track direction from the satellite's motion over 0.2 s.
    double e1, n1, e2, n2, r;
    if (!Offset(s, b, jd - 0.1 / 86400.0, o, e1, n1, r) || !Offset(s, b, jd + 0.1 / 86400.0, o, e2, n2, r))
        return false;
    double te = e2 - e1, tn = n2 - n1;
    const double L = std::hypot(te, tn);
    if (L <= 0) return false;
    te /= L; tn /= L;
    miss = e * tn - n * te;   // left of track positive
    return true;
}

} // namespace transit_detail

// The ground move that puts the observer on the centreline.
inline void SolveDrive(const Sgp4& s, const TransitBody& b, const LunarObserver& o, TransitEvent& ev) {
    using namespace transit_detail;
    double m0, mN, mE;
    if (!CrossTrack(s, b, o, ev.jd, m0)) return;
    if (!CrossTrack(s, b, Moved(o, 1.0, 0.0), ev.jd, mN)) return;
    if (!CrossTrack(s, b, Moved(o, 0.0, 1.0), ev.jd, mE)) return;
    const double gN = mN - m0, gE = mE - m0;   // arcsec per km
    const double g2 = gN * gN + gE * gE;
    if (g2 <= 0) return;
    // The shortest move along the gradient that zeroes the cross-track miss.
    const double k = -m0 / g2;
    ev.driveNorthKm = k * gN;
    ev.driveEastKm = k * gE;
    ev.driveKm = std::hypot(ev.driveNorthKm, ev.driveEastKm);
    ev.bandHalfWidthKm = ev.radiusArcsec / std::sqrt(g2);
    ev.driveSolved = true;
}

inline std::vector<TransitEvent> FindTransits(const Sgp4& s, const Tle& tle, const LunarObserver& o,
                                              const std::vector<TransitBody>& bodies,
                                              double startJd, double hours,
                                              const TransitSearch& cfg = {}) {
    using namespace transit_detail;
    std::vector<TransitEvent> out;
    const double step = cfg.coarseStepSec / 86400.0;
    const double endJd = startJd + hours / 24.0;
    for (const auto& b : bodies) {
        double prevSep = 1e12, prevPrevSep = 1e12;
        for (double jd = startJd; jd <= endJd; jd += step) {
            const SatLook l = SatLookAt(s, jd, o);
            if (!l.ok || l.altDeg < cfg.minAltDeg) { prevSep = prevPrevSep = 1e12; continue; }
            const double sep = Sep(s, b, jd, o);
            // A local minimum under the refine limit, one step back.
            if (prevSep < prevPrevSep && prevSep <= sep && prevSep < cfg.refineWithinDeg * kArcsecPerDeg) {
                TransitEvent ev;
                ev.body = b.name;
                ev.isSun = b.isSun;
                ev.jd = Closest(s, b, o, jd - 2 * step, jd);
                SatLook at;
                double e = 0, n = 0, r = 0;
                if (Offset(s, b, ev.jd, o, e, n, r, &at)) {
                    ev.offsetE = e; ev.offsetN = n;
                    ev.sepArcsec = std::hypot(e, n);
                    ev.radiusArcsec = r;
                    ev.altDeg = at.altDeg; ev.azDeg = at.azDeg; ev.rangeKm = at.rangeKm;
                    ev.crossing = ev.sepArcsec < r;
                    ev.elementsAgeDays = ElementsAgeDays(tle, ev.jd);
                    if (ev.sepArcsec < cfg.nearMissRadii * r) {
                        if (ev.crossing) {
                            // Chord over the satellite's apparent rate.
                            double e1, n1, e2, n2, rr;
                            Offset(s, b, ev.jd - 0.05 / 86400.0, o, e1, n1, rr);
                            Offset(s, b, ev.jd + 0.05 / 86400.0, o, e2, n2, rr);
                            const double rate = std::hypot(e2 - e1, n2 - n1) / 0.1;   // arcsec/s
                            const double chord = 2.0 * std::sqrt(r * r - ev.sepArcsec * ev.sepArcsec);
                            if (rate > 0) ev.durationSec = chord / rate;
                        }
                        SolveDrive(s, b, o, ev);
                        out.push_back(ev);
                    }
                }
            }
            prevPrevSep = prevSep;
            prevSep = sep;
        }
    }
    std::sort(out.begin(), out.end(), [](const TransitEvent& a, const TransitEvent& b) { return a.jd < b.jd; });
    return out;
}

inline std::string DescribeTransit(const char* sat, const TransitEvent& e) {
    char b[400];
    if (e.crossing)
        std::snprintf(b, sizeof b, "%s crosses the %s: %.2f s on the disc, %.0f\" from centre, alt %.0f, az %.0f, range %.0f km",
                      sat, e.body.c_str(), e.durationSec, e.sepArcsec, e.altDeg, e.azDeg, e.rangeKm);
    else
        std::snprintf(b, sizeof b, "%s misses the %s by %.0f\" (%.1f radii), alt %.0f, az %.0f",
                      sat, e.body.c_str(), e.sepArcsec - e.radiusArcsec, e.sepArcsec / e.radiusArcsec, e.altDeg, e.azDeg);
    std::string s = b;
    if (e.driveSolved) {
        std::snprintf(b, sizeof b, "; centreline %.1f km %s%s, band +/- %.1f km", e.driveKm,
                      e.driveNorthKm >= 0 ? "N" : "S", e.driveEastKm >= 0 ? "E" : "W", e.bandHalfWidthKm);
        s += b;
    }
    std::snprintf(b, sizeof b, "; elements %.1f days old%s", e.elementsAgeDays,
                  e.elementsAgeDays > SAT_STALE_ELEMENTS_DAYS ? " (stale: the time may be off)" : "");
    s += b;
    if (e.isSun) s += "; needs a solar session with the filter fitted";
    return s;
}

} // namespace raduk::sky
