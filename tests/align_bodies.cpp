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
//   2. Both are where the planets really are: within 0.04 degree for
//      every planet and 0.01 for the Moon, at eleven dates from 2000 to
//      2040. The references are geocentric astrometric J2000 positions
//      from PyEphem (VSOP87 and ELP, an independent theory from the
//      app's Planet94.h), worked out on 2026-12-20 for this test.
//   3. The night itself: Saturn and Jupiter at 2026-12-20 03:01 UT are
//      nowhere near the double-precessed positions ALIGN used to send,
//      and Uranus is not the mean-element position a degree away that
//      the map and ALIGN both used until Planet94.h.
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
    // 2026-12-20 03:01 UT, the Saturn ALIGN
    {2461394.625694444 , "Moon",      1.96431,  +17.2106},
    {2461394.625694444 , "Mercury",  17.32916,  -23.8018},
    {2461394.625694444 , "Venus",    14.69300,  -12.4412},
    {2461394.625694444 , "Mars",     10.67957,  +11.4597},
    {2461394.625694444 , "Jupiter",   9.93977,  +13.4895},
    {2461394.625694444 , "Saturn",    0.53292,   +0.7227},
    {2461394.625694444 , "Uranus",    4.01798,  +20.4809},
    {2461394.625694444 , "Neptune",   0.11311,   -0.7750},
    // 2000-01-01 12:00
    {2451545.0         , "Moon",     14.83038,  -10.9029},
    {2451545.0         , "Mercury",  18.13902,  -24.4204},
    {2451545.0         , "Venus",    15.99341,  -18.4519},
    {2451545.0         , "Mars",     22.03498,  -13.1805},
    {2451545.0         , "Jupiter",   1.59132,   +8.5959},
    {2451545.0         , "Saturn",    2.58440,  +12.6163},
    {2451545.0         , "Uranus",   21.16559,  -17.0188},
    {2451545.0         , "Neptune",  20.36286,  -19.2124},
    // 2005-01-01 18:00
    {2453371.25        , "Moon",     10.63192,  +12.9618},
    {2453371.25        , "Mercury",  17.14560,  -21.2228},
    {2453371.25        , "Venus",    17.18725,  -22.2136},
    {2453371.25        , "Mars",     16.14382,  -20.8110},
    {2453371.25        , "Jupiter",  13.08998,   -5.5578},
    {2453371.25        , "Saturn",    7.78727,  +21.1390},
    {2453371.25        , "Uranus",   22.40086,  -10.7941},
    {2453371.25        , "Neptune",  21.08463,  -16.7785},
    // 2010-01-01 00:00
    {2455197.5         , "Moon",      6.95395,  +23.5129},
    {2455197.5         , "Mercury",  19.34507,  -20.4917},
    {2455197.5         , "Venus",    18.56155,  -23.6494},
    {2455197.5         , "Mars",      9.48847,  +18.7990},
    {2455197.5         , "Jupiter",  21.91903,  -13.6564},
    {2455197.5         , "Saturn",   12.32739,   +0.3669},
    {2455197.5         , "Uranus",   23.58798,   -3.4846},
    {2455197.5         , "Neptune",  21.79233,  -13.7683},
    // 2015-01-01 06:00
    {2457023.75        , "Moon",      3.47510,  +15.6621},
    {2457023.75        , "Mercury",  19.74162,  -23.4267},
    {2457023.75        , "Venus",    19.94329,  -22.1266},
    {2457023.75        , "Mars",     21.58692,  -15.5572},
    {2457023.75        , "Jupiter",   9.61249,  +15.1380},
    {2457023.75        , "Saturn",   15.93036,  -18.4037},
    {2457023.75        , "Uranus",    0.77784,   +4.2920},
    {2457023.75        , "Neptune",  22.48555,  -10.2925},
    // 2020-07-15 06:00
    {2459045.75        , "Moon",      3.09436,  +13.8671},
    {2459045.75        , "Mercury",   6.39397,  +19.3915},
    {2459045.75        , "Venus",     4.71381,  +17.6938},
    {2459045.75        , "Mars",      0.68061,   +0.6148},
    {2459045.75        , "Jupiter",  19.58342,  -21.9766},
    {2459045.75        , "Saturn",   20.06332,  -20.6226},
    {2459045.75        , "Uranus",    2.51674,  +14.3848},
    {2459045.75        , "Neptune",  23.44955,   -4.7474},
    // 2025-06-01 00:00
    {2460827.5         , "Moon",      9.23868,  +19.2994},
    {2460827.5         , "Mercury",   4.74092,  +23.1749},
    {2460827.5         , "Venus",     1.57054,   +7.5206},
    {2460827.5         , "Mars",      9.57197,  +15.9657},
    {2460827.5         , "Jupiter",   5.82945,  +23.2363},
    {2460827.5         , "Saturn",    0.06399,   -1.8807},
    {2460827.5         , "Uranus",    3.70294,  +19.4518},
    {2460827.5         , "Neptune",   0.12695,   -0.5901},
    // 2027-03-15 06:00
    {2461479.75        , "Moon",      5.12877,  +27.4770},
    {2461479.75        , "Mercury",  21.93069,  -13.2367},
    {2461479.75        , "Venus",    21.25220,  -16.0476},
    {2461479.75        , "Mars",      9.74252,  +17.7136},
    {2461479.75        , "Jupiter",   9.37836,  +16.4836},
    {2461479.75        , "Saturn",    0.93981,   +3.5925},
    {2461479.75        , "Uranus",    3.98337,  +20.4045},
    {2461479.75        , "Neptune",   0.24004,   +0.0907},
    // 2030-01-01 00:00
    {2462502.5         , "Moon",     15.67736,  -22.0579},
    {2462502.5         , "Mercury",  18.64296,  -20.4882},
    {2462502.5         , "Venus",    19.34927,  -18.9457},
    {2462502.5         , "Mars",     21.14011,  -17.6575},
    {2462502.5         , "Jupiter",  15.19944,  -16.8154},
    {2462502.5         , "Saturn",    3.07876,  +14.9438},
    {2462502.5         , "Uranus",    4.92357,  +22.6430},
    {2462502.5         , "Neptune",   0.52655,   +1.7761},
    // 2035-01-01 00:00
    {2464328.5         , "Moon",     12.35723,   -0.5651},
    {2464328.5         , "Mercury",  19.89963,  -22.8841},
    {2464328.5         , "Venus",    15.43391,  -15.3057},
    {2464328.5         , "Mars",     15.35641,  -17.8730},
    {2464328.5         , "Jupiter",   0.36140,   +0.9295},
    {2464328.5         , "Saturn",    8.36442,  +19.7992},
    {2464328.5         , "Uranus",    6.57916,  +23.5314},
    {2464328.5         , "Neptune",   1.21566,   +5.9288},
    // 2040-01-01 00:00
    {2466154.5         , "Moon",      7.88663,  +24.5439},
    {2466154.5         , "Mercury",  18.52783,  -24.7943},
    {2466154.5         , "Venus",    16.10241,  -18.9610},
    {2466154.5         , "Mars",      6.88919,  +26.6404},
    {2466154.5         , "Jupiter",  12.08907,   +0.8185},
    {2466154.5         , "Saturn",   12.74209,   -2.2137},
    {2466154.5         , "Uranus",    8.27195,  +20.3580},
    {2466154.5         , "Neptune",   1.92052,   +9.9163},
};

// The shared ephemeris's accuracy, degrees. Planets: Planet94.h, whose
// worst against these references over 1990 to 2040 was 89" (Saturn;
// Mars 53", Jupiter 49", Uranus 47", Venus 21", Mercury 10", Neptune
// 5"), measured 2026-12-20. The Moon: LunarGeometry's Meeus Ch.47,
// worst 0.002 degree. Before Planet94 the mean elements were off by up
// to 1.0 degree (Uranus) and this would fail for Uranus, Neptune, Mars
// and Saturn.
static double ToleranceDeg(const std::string& name) {
    return name == "Moon" ? 0.01 : 0.04;   // 0.04 deg = 2.4', a fifth of the frame's width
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
                  b.name + Fmt(" JD %.2f within %.2f deg", r.jd, tol),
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
            Check(SepDeg(b.raJ2000H, b.decJ2000, 0.53292, 0.7227) < 0.04,
                  "Saturn J2000 is where Saturn was, 0.53292 h, +0.7227",
                  Fmt("%.5f h %+.4f", b.raJ2000H, b.decJ2000));
            // Of date, what the hand control is sent: the log's 0.5263 h,
            // +0.6804 was the bug; the real Saturn was near 0.5562, +0.8727.
            double ra = 0, dec = 0;
            raduk::core::PrecessJ2000ToDate(b.raJ2000H * 15.0, b.decJ2000, jd, ra, dec);
            Check(SepDeg(ra / 15.0, dec, 0.5263, 0.6804) > 0.3,
                  "Saturn of date is not the old 0.5263 h, +0.6804",
                  Fmt("%.5f h %+.4f", ra / 15.0, dec));
            Check(SepDeg(ra / 15.0, dec, 0.55620, 0.8727) < 0.04,
                  "Saturn of date is within 0.04 deg of the real one",
                  Fmt("%.3f deg", SepDeg(ra / 15.0, dec, 0.55620, 0.8727)));
        }
        if (b.name == "Uranus") {
            // The map's and ALIGN's Uranus that night, from mean elements:
            // 4.08728 h, +20.6891, a degree from where it was.
            Check(SepDeg(b.raJ2000H, b.decJ2000, 4.08728, 20.6891) > 0.8,
                  "Uranus is not the old mean-element 4.08728 h, +20.6891",
                  Fmt("%.3f deg from it", SepDeg(b.raJ2000H, b.decJ2000, 4.08728, 20.6891)));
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
