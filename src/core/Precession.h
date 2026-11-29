#pragma once
// ============================================================
// Precession.h -- phase 176: J2000 positions to the equinox of date
// ============================================================
//
// The catalogue is J2000; the NexStar hand control works in the equinox
// of date. In 2026 the two are about 0.36 degrees apart. The rigorous
// IAU 1976 precession (Meeus, Astronomical Algorithms, chapter 21,
// formula 21.4), good to well under an arcsecond over this century.
// Nutation (up to ~17") and aberration (~20") are left out: both are far
// below what a GoTo on this mount can show.
//
// Pure: degrees and a Julian date in, degrees out.
// ============================================================

#include <cmath>

namespace raduk::core {

inline void PrecessJ2000ToDate(double raDeg, double decDeg, double jd,
                               double& raOutDeg, double& decOutDeg) {
    const double D2R = 3.14159265358979323846 / 180.0;
    const double T = (jd - 2451545.0) / 36525.0;
    const double as = D2R / 3600.0;
    const double zeta  = (2306.2181 * T + 0.30188 * T * T + 0.017998 * T * T * T) * as;
    const double z     = (2306.2181 * T + 1.09468 * T * T + 0.018203 * T * T * T) * as;
    const double theta = (2004.3109 * T - 0.42665 * T * T - 0.041833 * T * T * T) * as;
    const double a0 = raDeg * D2R, d0 = decDeg * D2R;
    const double A = std::cos(d0) * std::sin(a0 + zeta);
    const double B = std::cos(theta) * std::cos(d0) * std::cos(a0 + zeta) - std::sin(theta) * std::sin(d0);
    const double C = std::sin(theta) * std::cos(d0) * std::cos(a0 + zeta) + std::cos(theta) * std::sin(d0);
    double ra = (std::atan2(A, B) + z) / D2R;
    ra = std::fmod(ra, 360.0); if (ra < 0) ra += 360.0;
    raOutDeg = ra;
    decOutDeg = std::asin(C > 1.0 ? 1.0 : (C < -1.0 ? -1.0 : C)) / D2R;
}

// The inverse: equinox of date back to J2000 (Meeus 21.4 with the
// rotation reversed), for positions the mount reports.
inline void PrecessDateToJ2000(double raDeg, double decDeg, double jd,
                               double& raOutDeg, double& decOutDeg) {
    const double D2R = 3.14159265358979323846 / 180.0;
    const double T = (jd - 2451545.0) / 36525.0;
    const double as = D2R / 3600.0;
    const double zeta  = (2306.2181 * T + 0.30188 * T * T + 0.017998 * T * T * T) * as;
    const double z     = (2306.2181 * T + 1.09468 * T * T + 0.018203 * T * T * T) * as;
    const double theta = (2004.3109 * T - 0.42665 * T * T - 0.041833 * T * T * T) * as;
    const double a = raDeg * D2R - z, d = decDeg * D2R;
    const double A = std::cos(d) * std::sin(a);
    const double B = std::cos(theta) * std::cos(d) * std::cos(a) + std::sin(theta) * std::sin(d);
    const double C = -std::sin(theta) * std::cos(d) * std::cos(a) + std::cos(theta) * std::sin(d);
    double ra = (std::atan2(A, B) - zeta) / D2R;
    ra = std::fmod(ra, 360.0); if (ra < 0) ra += 360.0;
    raOutDeg = ra;
    decOutDeg = std::asin(C > 1.0 ? 1.0 : (C < -1.0 ? -1.0 : C)) / D2R;
}

} // namespace raduk::core
