#pragma once
// ============================================================
// SkyRates.h -- phase 175.0: how fast each alt-az axis must turn
// ============================================================
//
// PLANET LOCK used to measure the mount's tracking rate once, at
// calibration, and hold it. On 2026-11-24 that measurement said alt
// +1.3 "/s (Saturn at az 174, alt 56, just east of the meridian), and the
// calibration's "drift taken out" step, working through a poor response
// matrix (axes 74 deg apart, alt response 59 % of expected), turned it into
// -3.19 "/s: the wrong sign. The planet walked off at 8 "/s.
//
// A target fixed on the sky turns both axes at rates set only by where it
// is (alt, az) and the latitude. This is that rate, from the sky model,
// so the lock's base rate is right wherever the tube points, through the
// meridian included, whatever the hand control's alignment thinks. The
// guider's integral then carries only what the model cannot know (a
// planet's own motion, refraction, the mount's errors).
//
// Pure: angles in, rates out. Rates are in the mount's encoder arcseconds
// per second, signed as GetAltAz reports: alt up positive, az from north
// through east.
// ============================================================

#include <cmath>

namespace raduk::core {

inline constexpr double kSiderealArcsecPerSec = 15.041067;   // 360 deg / sidereal day

// Rates of a fixed equatorial point now at (altDeg, azDeg), latitude latDeg.
// Computed by turning the sky through a small hour-angle step either side
// and differencing, which is exact to far better than the mount can drive
// and has no special cases at the meridian.
// Phase 211: the same, for a target that also moves against the stars,
// at raRateAs (seconds of arc of right ascension per second, + east) and
// decRateAs (+ north). The Moon is the case: about 0.5 "/s east, which a
// rate for a fixed point leaves to the guider's integral, and which the
// integral then has to find again after every loss. Seen from here the
// Moon's motion includes the parallax of the observer turning with the
// Earth, so the rates passed in are TOPOCENTRIC (MoonTopocentricRates in
// sky/LunarGeometry.h). The hour angle then advances at the sidereal rate
// less the target's own RA rate.
inline bool MovingAxisRatesAt(double altDeg, double azDeg, double latDeg,
                              double raRateAs, double decRateAs,
                              double& altRateAs, double& azRateAs) {
    const double D2R = 3.14159265358979323846 / 180.0;
    const double lat = latDeg * D2R, a = altDeg * D2R, z = azDeg * D2R;
    if (std::fabs(std::cos(a)) < 1e-6) return false;   // the zenith: azimuth undefined
    // alt/az -> hour angle, declination
    const double sd = std::sin(a) * std::sin(lat) + std::cos(a) * std::cos(lat) * std::cos(z);
    const double dec = std::asin(sd > 1.0 ? 1.0 : (sd < -1.0 ? -1.0 : sd));
    const double ha = std::atan2(-std::sin(z) * std::cos(a),
                                 std::sin(a) * std::cos(lat) - std::cos(a) * std::sin(lat) * std::cos(z));
    auto toAltAz = [&](double h, double d, double& alt, double& az) {
        const double sa = std::sin(lat) * std::sin(d) + std::cos(lat) * std::cos(d) * std::cos(h);
        alt = std::asin(sa > 1.0 ? 1.0 : (sa < -1.0 ? -1.0 : sa));
        az = std::atan2(-std::cos(d) * std::cos(lat) * std::sin(h), std::sin(d) - std::sin(lat) * sa);
    };
    const double dt = 1.0;                                     // seconds
    const double dh = (kSiderealArcsecPerSec - raRateAs) * dt / 3600.0 * D2R;
    const double dd = decRateAs * dt / 3600.0 * D2R;
    double a0, z0, a1, z1;
    toAltAz(ha - dh, dec - dd, a0, z0);
    toAltAz(ha + dh, dec + dd, a1, z1);
    double dz = z1 - z0;
    while (dz >  3.14159265358979) dz -= 2 * 3.14159265358979;
    while (dz < -3.14159265358979) dz += 2 * 3.14159265358979;
    altRateAs = (a1 - a0) / D2R * 3600.0 / (2.0 * dt);
    azRateAs  = dz / D2R * 3600.0 / (2.0 * dt);
    return std::isfinite(altRateAs) && std::isfinite(azRateAs);
}

inline bool AxisRatesAt(double altDeg, double azDeg, double latDeg,
                        double& altRateAs, double& azRateAs) {
    return MovingAxisRatesAt(altDeg, azDeg, latDeg, 0.0, 0.0, altRateAs, azRateAs);
}

} // namespace raduk::core
