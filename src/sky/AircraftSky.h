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
