#pragma once
// ============================================================
// AircraftSky.h -- phase 213.0: where an aircraft is in this sky
//
// Phase 204.0 brought the aircraft round the site (net/FlightFeed.h: a
// latitude, a longitude and a height for each, straight from adsb.fi or a
// receiver, never Leoben). The map needs each one as the observer sees
// it: altitude above the horizon and azimuth, and how far away.
//
// The site and the aircraft go to Earth-centred coordinates on the WGS84
// ellipsoid, the difference is turned into east-north-up at the site, and
// the look angles follow. A flat-Earth shortcut would put an aircraft
// 40 km out at 10,000 ft about 0.1 degree too high; this has no such error.
// Height: the feed's geometric height is above the ellipsoid and the
// site's rig.ini SiteElevationM above sea level; round Phoenix the two
// datums differ by about 30 m, which moves a plane 5 km away by 0.3
// degree at most. No refraction: an aircraft is near and the bending is
// a few arcminutes near the horizon.
//
// PlaneTrails keeps where each aircraft has been for the last minute and
// a half, so the map can draw a fading contrail behind it.
//
// Phase 204.1 adds the height a pressure altitude really means on the
// day, the angle between two points of the sky, and the closest an
// aircraft's dead-reckoned track comes to where the scope points, with
// when and how fast it crosses.
//
// Pure: no Windows. tests/sky_scene.cpp gates it.
// ============================================================

#include <cmath>
#include <cstdio>
#include <deque>
#include <map>
#include <string>
#include <vector>

namespace raduk::sky {

struct AirLook {
    double altDeg = 0.0, azDeg = 0.0;
    double rangeKm = 0.0;     // slant range
    double groundKm = 0.0;    // along the ground, to the point below it
};

namespace air_detail {

constexpr double kPi = 3.14159265358979323846;
constexpr double kA  = 6378137.0;             // WGS84
constexpr double kF  = 1.0 / 298.257223563;
constexpr double kE2 = kF * (2.0 - kF);

inline void Ecef(double latDeg, double lonDeg, double hM, double& x, double& y, double& z) {
    const double la = latDeg * kPi / 180.0, lo = lonDeg * kPi / 180.0;
    const double s = std::sin(la), c = std::cos(la);
    const double n = kA / std::sqrt(1.0 - kE2 * s * s);
    x = (n + hM) * c * std::cos(lo);
    y = (n + hM) * c * std::sin(lo);
    z = (n * (1.0 - kE2) + hM) * s;
}

} // namespace air_detail

inline AirLook AircraftLookAt(double siteLatDeg, double siteLonDeg, double siteElevM,
                              double acLatDeg, double acLonDeg, double acAltFt) {
    using namespace air_detail;
    double sx, sy, sz, ax, ay, az;
    Ecef(siteLatDeg, siteLonDeg, siteElevM, sx, sy, sz);
    Ecef(acLatDeg, acLonDeg, acAltFt * 0.3048, ax, ay, az);
    const double dx = ax - sx, dy = ay - sy, dz = az - sz;
    const double la = siteLatDeg * kPi / 180.0, lo = siteLonDeg * kPi / 180.0;
    const double e = -std::sin(lo) * dx + std::cos(lo) * dy;
    const double n = -std::sin(la) * std::cos(lo) * dx - std::sin(la) * std::sin(lo) * dy + std::cos(la) * dz;
    const double u =  std::cos(la) * std::cos(lo) * dx + std::cos(la) * std::sin(lo) * dy + std::sin(la) * dz;
    AirLook l;
    const double horiz = std::sqrt(e * e + n * n);
    l.rangeKm = std::sqrt(e * e + n * n + u * u) / 1000.0;
    l.altDeg = std::atan2(u, horiz) * 180.0 / kPi;
    double a = std::atan2(e, n) * 180.0 / kPi;
    if (a < 0.0) a += 360.0;
    l.azDeg = a;
    l.groundKm = horiz / 1000.0;
    return l;
}

// "12,300 ft", the way a pilot or a flight tracker says it.
inline std::string FeetText(double ft) {
    if (!std::isfinite(ft)) return "";
    const long v = (long)std::lround(ft / 100.0) * 100;
    char b[32];
    if (v >= 1000) std::snprintf(b, sizeof(b), "%ld,%03ld ft", v / 1000, v % 1000);
    else           std::snprintf(b, sizeof(b), "%ld ft", v);
    return b;
}

// ── Phase 204.1: height, rate and the closest pass ────────────

// A pressure altitude is read on the standard 1013.25 hPa datum, so on a
// high-pressure day an aircraft is higher than its altimeter says and on a
// low one lower: about 27 ft for every hPa near sea level. Given the day's
// sea-level pressure (the weather, phase 165), this turns the pressure
// altitude into a height above sea level on the ISA formula. With no
// pressure it hands the pressure altitude back unchanged.
inline double PressureAltToTrueFt(double pressureAltFt, double seaLevelHpa) {
    if (!std::isfinite(pressureAltFt)) return pressureAltFt;
    if (!std::isfinite(seaLevelHpa) || seaLevelHpa < 850.0 || seaLevelHpa > 1090.0) return pressureAltFt;
    constexpr double kH = 44330.77;          // m, ISA scale of the pressure-height formula
    constexpr double kN = 5.25588;
    const double hM = pressureAltFt * 0.3048;
    const double base = 1.0 - hM / kH;
    if (base <= 0.0) return pressureAltFt;
    const double pHpa = 1013.25 * std::pow(base, kN);           // the static pressure it reads
    const double trueM = kH * (1.0 - std::pow(pHpa / seaLevelHpa, 1.0 / kN));
    return trueM / 0.3048;
}

// The height to place an aircraft at: its GNSS height when the feed has it,
// else its pressure altitude corrected by the day's pressure.
inline double AircraftHeightFt(double geomFt, double pressureAltFt, double seaLevelHpa) {
    if (std::isfinite(geomFt)) return geomFt;
    return PressureAltToTrueFt(pressureAltFt, seaLevelHpa);
}

// Angle between two points of the sky, by altitude and azimuth (degrees).
inline double SkySepDeg(double alt1, double az1, double alt2, double az2) {
    using air_detail::kPi;
    const double d = kPi / 180.0;
    const double c = std::sin(alt1 * d) * std::sin(alt2 * d)
                   + std::cos(alt1 * d) * std::cos(alt2 * d) * std::cos((az1 - az2) * d);
    return std::acos(std::fmax(-1.0, std::fmin(1.0, c))) / d;
}

// Where an aircraft will be in this sky, a point each step of its
// dead-reckoned track (net/FlightWatch.h builds it from the feed).
struct AirTrackPt {
    double t = 0.0;                 // seconds from now
    double altDeg = 0.0, azDeg = 0.0;
    double rangeKm = 0.0;
};

struct AirApproach {
    bool   ok = false;              // the track had two points or more
    double sepNowDeg = 0.0;         // from the point now
    double minSepDeg = 0.0;         // the closest it comes in the track
    double tMinSec = 0.0;           // when, seconds from now
    double altAtMinDeg = 0.0;       // its altitude then (below 0 = behind the horizon)
    double rangeAtMinKm = 0.0;
    double rateDegPerSec = 0.0;     // how fast it crosses the sky now
};

namespace air_detail {
inline void Unit(double altDeg, double azDeg, double v[3]) {
    const double d = kPi / 180.0;
    v[0] = std::cos(altDeg * d) * std::sin(azDeg * d);   // east
    v[1] = std::cos(altDeg * d) * std::cos(azDeg * d);   // north
    v[2] = std::sin(altDeg * d);                         // up
}
// Angle from target T to the point a fraction s along the chord a..b.
inline double SepAlong(const double a[3], const double b[3], const double T[3], double s) {
    double p[3] = { a[0] + s * (b[0] - a[0]), a[1] + s * (b[1] - a[1]), a[2] + s * (b[2] - a[2]) };
    const double n = std::sqrt(p[0] * p[0] + p[1] * p[1] + p[2] * p[2]);
    if (n <= 0.0) return 180.0;
    const double c = (p[0] * T[0] + p[1] * T[1] + p[2] * T[2]) / n;
    return std::acos(std::fmax(-1.0, std::fmin(1.0, c))) * 180.0 / kPi;
}
} // namespace air_detail

// The closest the track comes to a point of the sky (where the scope
// points, or the target), searched between the track's points too: a jet
// 10 km away moves over a degree a second, more than a whole field, so a
// one-second step alone would step over a crossing.
inline AirApproach ClosestApproach(const std::vector<AirTrackPt>& track, double targetAltDeg, double targetAzDeg) {
    using namespace air_detail;
    AirApproach r;
    if (track.size() < 2) return r;
    double T[3];
    Unit(targetAltDeg, targetAzDeg, T);
    r.ok = true;
    r.sepNowDeg = SkySepDeg(track[0].altDeg, track[0].azDeg, targetAltDeg, targetAzDeg);
    r.minSepDeg = r.sepNowDeg;
    r.tMinSec = track[0].t;
    r.altAtMinDeg = track[0].altDeg;
    r.rangeAtMinKm = track[0].rangeKm;
    const double dt0 = track[1].t - track[0].t;
    if (dt0 > 0.0)
        r.rateDegPerSec = SkySepDeg(track[0].altDeg, track[0].azDeg, track[1].altDeg, track[1].azDeg) / dt0;
    for (size_t i = 0; i + 1 < track.size(); ++i) {
        double a[3], b[3];
        Unit(track[i].altDeg, track[i].azDeg, a);
        Unit(track[i + 1].altDeg, track[i + 1].azDeg, b);
        // The angle along one short chord has a single minimum: a
        // golden-section search finds it to a small fraction of the step.
        double lo = 0.0, hi = 1.0;
        constexpr double g = 0.6180339887498949;
        double x1 = hi - g * (hi - lo), x2 = lo + g * (hi - lo);
        double f1 = SepAlong(a, b, T, x1), f2 = SepAlong(a, b, T, x2);
        for (int k = 0; k < 40; ++k) {
            if (f1 < f2) { hi = x2; x2 = x1; f2 = f1; x1 = hi - g * (hi - lo); f1 = SepAlong(a, b, T, x1); }
            else         { lo = x1; x1 = x2; f1 = f2; x2 = lo + g * (hi - lo); f2 = SepAlong(a, b, T, x2); }
        }
        double s = 0.5 * (lo + hi), f = SepAlong(a, b, T, s);
        const double fe = SepAlong(a, b, T, 1.0);
        if (fe < f) { s = 1.0; f = fe; }
        if (f < r.minSepDeg) {
            r.minSepDeg = f;
            r.tMinSec = track[i].t + s * (track[i + 1].t - track[i].t);
            r.altAtMinDeg = track[i].altDeg + s * (track[i + 1].altDeg - track[i].altDeg);
            r.rangeAtMinKm = track[i].rangeKm + s * (track[i + 1].rangeKm - track[i].rangeKm);
        }
    }
    return r;
}

// ── Contrails ────────────────────────────────────────────────

class PlaneTrails {
public:
    static constexpr double kKeepSec = 90.0;     // how long a trail is
    static constexpr double kForgetSec = 60.0;   // an aircraft not heard of this long is dropped

    struct Pt { double t, altDeg, azDeg; };

    // One sighting of hex at time t (seconds, any clock).
    void Add(const std::string& hex, double t, double altDeg, double azDeg) {
        auto& d = m_trails[hex];
        if (!d.empty() && t <= d.back().t) return;   // the same fix again
        d.push_back({ t, altDeg, azDeg });
        while (!d.empty() && t - d.front().t > kKeepSec) d.pop_front();
    }

    // Drops what has aged out, as of time t.
    void Prune(double t) {
        for (auto it = m_trails.begin(); it != m_trails.end();) {
            auto& d = it->second;
            while (!d.empty() && t - d.front().t > kKeepSec) d.pop_front();
            if (d.empty() || t - d.back().t > kForgetSec) it = m_trails.erase(it);
            else ++it;
        }
    }

    const std::deque<Pt>* Get(const std::string& hex) const {
        auto it = m_trails.find(hex);
        return it == m_trails.end() ? nullptr : &it->second;
    }
    size_t Count() const { return m_trails.size(); }

private:
    std::map<std::string, std::deque<Pt>> m_trails;
};

} // namespace raduk::sky
