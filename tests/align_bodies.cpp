// ============================================================
//  ALIGN and GoTo agree on every planet and the Moon
//
//  2026-12-19, 20:01: an ALIGN on a centred Saturn told the hand
//  control RA 0.50322 h, Dec +0.5317 (J2000). The sky map, whose GoTo
//  had just put Saturn in the frame, had it at 0.52732 h, +0.6816. The
//  ALIGN list kept its own planet table: Jupiter's and Saturn's rows
//  were J2000 elements, and the code precessed them as if they were of
//  date, a second time. The mount learnt an error of 0.39 degrees.
//
//  The ALIGN list now takes its positions from the sky map's own
//  ephemeris (sky/AlignBodies.h). This test holds the two to it:
//
//   1. For every planet and the Moon, at several dates, with and
//      without a site, the ALIGN list's J2000 position is the one the
//      GoTo catalogue (SkyObjectCatalog::UpdatePlanets) holds, and so
//      the equinox-of-date position the hand control is sent is the
//      same too.
//   2. Both are near the planets' real positions. The references are
//      geocentric astrometric J2000 positions from PyEphem (VSOP87 and
//      ELP), checked against ERFA's plan94 to under 0.002 degrees,
//      worked out on 2026-12-20 for this test. The tolerances are the
//      map's own accuracy, so a regression anywhere in the shared
//      ephemeris fails here.
//   3. The night itself: Saturn and Jupiter at 2026-12-20 03:01 UT are
//      nowhere near the double-precessed positions ALIGN used to send.
//
//  Known, not fixed here: the map's Uranus is about 1.0 degree and its
//  Neptune about 0.6 degree from where they are (mean elements leave out
//  the planets' pull on each other). Those are checked against a looser
//  bound so the gap is visible and cannot grow unseen.
// ============================================================

#include "sky/AlignBodies.h"
#include "core/Precession.h"

#include <cmath>
#include <cstdio>
#include <string>

using namespace raduk::sky;

static int g_fail = 0;

static void Check(bool ok, const std::string& what, const std::string& detail) {
    printf("  [%s] %-58s %s\n", ok ? "PASS" : "FAIL", what.c_str(), detail.c_str());
    if (!ok) g_fail++;
}

// Great-circle separation, degrees.
static double SepDeg(double ra1H, double dec1, double ra2H, double dec2) {
    const double D2R = 3.14159265358979323846 / 180.0;
    const double a1 = ra1H * 15.0 * D2R, d1 = dec1 * D2R;
    const double a2 = ra2H * 15.0 * D2R, d2 = dec2 * D2R;
    double c = std::sin(d1) * std::sin(d2) + std::cos(d1) * std::cos(d2) * std::cos(a1 - a2);
    if (c > 1.0) c = 1.0;
    if (c < -1.0) c = -1.0;
    return std::acos(c) / D2R;
}

static char g_buf[256];
static const char* Fmt(const char* f, double a, double b = 0, double c = 0) {
    snprintf(g_buf, sizeof g_buf, f, a, b, c);
    return g_buf;
}

// What a GoTo from the map would use: the catalogue's own entry.
static bool CatalogueAt(double jd, const LunarObserver& site, const std::string& name,
                        double& raH, double& dec) {
    SkyObjectCatalog cat;
    cat.SetObserver(site);
    cat.UpdatePlanets(jd);
    for (const auto& o : cat.Objects())
        if (o.name == name) { raH = o.ra; dec = o.dec; return true; }
    return false;
}

static const double kDates[] = {
    2461394.625694444,   // 2026-12-20 03:01 UT, the Saturn ALIGN
    2460827.5,           // 2025-06-01 00:00 UT
    2461479.75,          // 2027-03-15 06:00 UT
    2462502.5,           // 2030-01-01 00:00 UT
    2459045.75,          // 2020-07-15 06:00 UT
};

static void SameAsGoTo() {
    printf("\n1. ALIGN and GoTo give the same position\n");
    LunarObserver geo;                       // unset: the geocentre
    LunarObserver site;                      // a site in Arizona
    site.latDeg = 34.0; site.lonDeg = -112.0; site.elevM = 600.0; site.set = true;

    for (const LunarObserver* obs : {&geo, &site}) {
        for (double jd : kDates) {
            const auto bodies = AlignBodiesAt(jd, *obs);
            Check(bodies.size() == 8 && bodies[0].name == "Moon",
                  std::string("list is the Moon then 7 planets ") + (obs->set ? "(site)" : "(geo)"),
                  Fmt("%.0f bodies", (double)bodies.size()));
            for (const auto& b : bodies) {
                double ra = 0, dec = 0;
                const bool found = CatalogueAt(jd, *obs, b.name, ra, dec);
                const double sepArcsec = found ? SepDeg(b.raJ2000H, b.decJ2000, ra, dec) * 3600.0 : 1e9;

                // The hand control is sent the equinox of date: the same
                // conversion of the same J2000 must give the same answer.
                double raA = 0, decA = 0, raG = 0, decG = 0;
                raduk::core::PrecessJ2000ToDate(b.raJ2000H * 15.0, b.decJ2000, jd, raA, decA);
                raduk::core::PrecessJ2000ToDate(ra * 15.0, dec, jd, raG, decG);
                const double sepDate = SepDeg(raA / 15.0, decA, raG / 15.0, decG) * 3600.0;

                Check(found && sepArcsec < 0.01 && sepDate < 0.01,
                      b.name + (obs->set ? " (site) " : " (geo) ") + Fmt("JD %.2f J2000 and of date", jd),
                      Fmt("%.4f\" / %.4f\"", sepArcsec, sepDate));
            }
        }
    }
}

struct Ref { double jd; const char* name; double raH; double dec; };

// PyEphem, geocentric astrometric J2000 (a_ra, a_dec), epoch J2000.
static const Ref kRefs[] = {
    {2461394.625694444, "Moon",     1.96431, +17.2106},
    {2461394.625694444, "Mercury", 17.32916, -23.8018},
    {2461394.625694444, "Venus",   14.69300, -12.4412},
    {2461394.625694444, "Mars",    10.67957, +11.4597},
    {2461394.625694444, "Jupiter",  9.93977, +13.4895},
    {2461394.625694444, "Saturn",   0.53292,  +0.7227},
    {2461394.625694444, "Uranus",   4.01798, +20.4809},
    {2461394.625694444, "Neptune",  0.11311,  -0.7750},
    {2460827.5,         "Moon",     9.23868, +19.2994},
    {2460827.5,         "Mercury",  4.74092, +23.1749},
    {2460827.5,         "Venus",    1.57054,  +7.5206},
    {2460827.5,         "Mars",     9.57197, +15.9657},
    {2460827.5,         "Jupiter",  5.82945, +23.2363},
    {2460827.5,         "Saturn",   0.06399,  -1.8807},
    {2460827.5,         "Uranus",   3.70294, +19.4518},
    {2460827.5,         "Neptune",  0.12695,  -0.5901},
    {2461479.75,        "Moon",     5.12877, +27.4770},
    {2461479.75,        "Mercury", 21.93069, -13.2367},
    {2461479.75,        "Venus",   21.25220, -16.0476},
    {2461479.75,        "Mars",     9.74252, +17.7136},
    {2461479.75,        "Jupiter",  9.37836, +16.4836},
    {2461479.75,        "Saturn",   0.93981,  +3.5925},
    {2461479.75,        "Uranus",   3.98337, +20.4045},
    {2461479.75,        "Neptune",  0.24004,  +0.0907},
    {2462502.5,         "Moon",    15.67736, -22.0579},
    {2462502.5,         "Mercury", 18.64296, -20.4882},
    {2462502.5,         "Venus",   19.34927, -18.9457},
    {2462502.5,         "Mars",    21.14011, -17.6575},
    {2462502.5,         "Jupiter", 15.19944, -16.8154},
    {2462502.5,         "Saturn",   3.07876, +14.9438},
    {2462502.5,         "Uranus",   4.92357, +22.6430},
    {2462502.5,         "Neptune",  0.52655,  +1.7761},
    {2459045.75,        "Moon",     3.09436, +13.8671},
    {2459045.75,        "Mercury",  6.39397, +19.3915},
    {2459045.75,        "Venus",    4.71381, +17.6938},
    {2459045.75,        "Mars",     0.68061,  +0.6148},
    {2459045.75,        "Jupiter", 19.58342, -21.9766},
    {2459045.75,        "Saturn",  20.06332, -20.6226},
    {2459045.75,        "Uranus",   2.51674, +14.3848},
    {2459045.75,        "Neptune", 23.44955,  -4.7474},
};

// The shared ephemeris's accuracy over 2020 to 2030, degrees, with a
// little room. Measured against the references above on 2026-12-20:
// Moon 0.002, Mercury 0.11, Venus 0.05, Mars 0.16, Jupiter 0.04,
// Saturn 0.09, Uranus 1.00, Neptune 0.61.
static double ToleranceDeg(const std::string& name) {
    if (name == "Moon")    return 0.01;
    if (name == "Jupiter") return 0.08;
    if (name == "Venus")   return 0.10;
    if (name == "Saturn")  return 0.15;
    if (name == "Mercury" || name == "Mars") return 0.25;
    return 1.2;   // Uranus and Neptune: the known gap (see the header)
}

static void NearTheRealSky() {
    printf("\n2. Near the real sky (geocentric, PyEphem references)\n");
    LunarObserver geo;
    for (const auto& r : kRefs) {
        for (const auto& b : AlignBodiesAt(r.jd, geo)) {
            if (b.name != r.name) continue;
            const double sep = SepDeg(b.raJ2000H, b.decJ2000, r.raH, r.dec);
            const double tol = ToleranceDeg(b.name);
            Check(sep < tol,
                  b.name + Fmt(" JD %.2f within %.2f deg", r.jd, tol)
                      + (tol > 1.0 ? " (known gap)" : ""),
                  Fmt("%.3f deg", sep));
        }
    }
}

static void TheNightItself() {
    printf("\n3. 2026-12-20 03:01 UT: no longer the double-precessed positions\n");
    const double jd = 2461394.625694444;
    LunarObserver geo;
    for (const auto& b : AlignBodiesAt(jd, geo)) {
        if (b.name == "Saturn") {
            // What ALIGN sent that night, from the log.
            const double old = SepDeg(b.raJ2000H, b.decJ2000, 0.50322, 0.5317);
            Check(old > 0.3, "Saturn J2000 is not the old 0.50322 h, +0.5317",
                  Fmt("%.3f deg from it", old));
            Check(SepDeg(b.raJ2000H, b.decJ2000, 0.52732, 0.6816) < 0.001,
                  "Saturn J2000 is the sky map's 0.52732 h, +0.6816",
                  Fmt("%.5f h %+.4f", b.raJ2000H, b.decJ2000));
            // Of date, what the hand control is sent: the log's 0.5263 h,
            // +0.6804 was the bug; the real Saturn was near 0.5562, +0.8727.
            double ra = 0, dec = 0;
            raduk::core::PrecessJ2000ToDate(b.raJ2000H * 15.0, b.decJ2000, jd, ra, dec);
            Check(SepDeg(ra / 15.0, dec, 0.5263, 0.6804) > 0.3,
                  "Saturn of date is not the old 0.5263 h, +0.6804",
                  Fmt("%.5f h %+.4f", ra / 15.0, dec));
            Check(SepDeg(ra / 15.0, dec, 0.55620, 0.8727) < 0.15,
                  "Saturn of date is within 0.15 deg of the real one",
                  Fmt("%.3f deg", SepDeg(ra / 15.0, dec, 0.55620, 0.8727)));
        }
        if (b.name == "Jupiter") {
            // The old ALIGN list's Jupiter at this moment: 9.91464 h, +13.6204.
            Check(SepDeg(b.raJ2000H, b.decJ2000, 9.91464, 13.6204) > 0.3,
                  "Jupiter J2000 is not the old 9.91464 h, +13.6204",
                  Fmt("%.3f deg from it", SepDeg(b.raJ2000H, b.decJ2000, 9.91464, 13.6204)));
        }
    }
}

int main() {
    printf("ALIGN bodies: one ephemeris with the sky map's GoTo\n");
    SameAsGoTo();
    NearTheRealSky();
    TheNightItself();
    printf("\n%s (%d failed)\n", g_fail ? "FAILED" : "ALL PASSED", g_fail);
    return g_fail ? 1 : 0;
}
