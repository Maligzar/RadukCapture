// sky_rates: phase 175.0, the rate each alt-az axis must turn to hold a
// fixed point of the sky.
#include "core/SkyRates.h"
#include "sky/LunarGeometry.h"
#include <cstdio>

using namespace raduk::core;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

int main() {
    const double D2R = 3.14159265358979323846 / 180.0, w = kSiderealArcsecPerSec;
    const double lat = 33.0;   // a test latitude, not the site's
    double ra, rz;
    // On the meridian, due south: altitude is momentarily still, and the
    // azimuth rate is the textbook w (sin(lat) + cos(lat) tan(alt)) ... in
    // the sense the textbook formula gives for this convention.
    CHECK(AxisRatesAt(56.0, 180.0, lat, ra, rz));
    std::printf("  meridian at 56 deg: alt %+.3f az %+.3f \"/s\n", ra, rz);
    CHECK(std::fabs(ra) < 0.01);
    const double azExpect = w * (std::sin(lat * D2R) + std::cos(lat * D2R) * std::tan(56.0 * D2R));
    CHECK(std::fabs(std::fabs(rz) - azExpect) < 0.05);
    // East of the meridian it rises, west of it it sets: the sign change
    // that lost Saturn's lock.
    double raE, rzE, raW, rzW;
    CHECK(AxisRatesAt(56.0, 174.0, lat, raE, rzE));
    CHECK(AxisRatesAt(56.0, 186.0, lat, raW, rzW));
    std::printf("  az 174: alt %+.2f \"/s; az 186: alt %+.2f \"/s\n", raE, raW);
    CHECK(raE > 0.5 && raW < -0.5 && std::fabs(raE + raW) < 0.01);
    // Matches the analytic alt rate everywhere: +w cos(lat) sin(az) (east rises).
    for (double az = 10; az < 360; az += 35)
        for (double alt = 10; alt < 85; alt += 15) {
            CHECK(AxisRatesAt(alt, az, lat, ra, rz));
            CHECK(std::fabs(ra - (w * std::cos(lat * D2R) * std::sin(az * D2R))) < 0.01);
        }
    // Jupiter-high, near transit: the azimuth rate is several times faster.
    CHECK(AxisRatesAt(80.0, 178.0, lat, ra, rz));
    std::printf("  80 deg near transit: alt %+.2f az %+.2f \"/s\n", ra, rz);
    CHECK(std::fabs(rz) > 4.0 * w);
    // The zenith has no azimuth: refused, not a number.
    CHECK(!AxisRatesAt(90.0, 0.0, lat, ra, rz));
    // Phase 211: a target with its own motion. No motion is the fixed point.
    {
        double a0, z0, a1, z1;
        CHECK(AxisRatesAt(47.0, 123.0, lat, a0, z0));
        CHECK(MovingAxisRatesAt(47.0, 123.0, lat, 0.0, 0.0, a1, z1));
        CHECK(a0 == a1 && z0 == z1);
        // Moving east at the sidereal rate is standing still against the
        // ground: hour angle frozen, both axes still.
        CHECK(MovingAxisRatesAt(47.0, 123.0, lat, w, 0.0, a1, z1));
        CHECK(std::fabs(a1) < 1e-6 && std::fabs(z1) < 1e-6);
    }
    // The Moon on 2026-12-19 at 22:32 MST (05:32 UT), near the owner's site
    // (33.87 N, 112.14 W, rounded), alt 59.52 az 244.97. Reference from
    // astropy 8.0.3 (get_body, AltAz, no refraction), sidereal for the point
    // the Moon occupied: lunar az +17.13 alt -10.93, sidereal az +17.28
    // alt -11.33 "/s. The test holds the DIFFERENCE, which is what the
    // Moon's motion adds, to 0.03 "/s.
    {
        raduk::sky::LunarObserver o;
        o.latDeg = 33.87; o.lonDeg = -112.14; o.elevM = 550.0; o.set = true;
        const double jd = 2461394.730556;   // 2026-12-20 05:32 UT
        double raR = 0, decR = 0;
        CHECK(raduk::sky::MoonTopocentricRates(jd, o, raR, decR));
        double aM, zM, aS, zS;
        CHECK(MovingAxisRatesAt(59.52, 244.97, 33.87, raR, decR, aM, zM));
        CHECK(AxisRatesAt(59.52, 244.97, 33.87, aS, zS));
        std::printf("  Moon 2026-12-20 05:32 UT: RA %+.3f Dec %+.3f \"/s; adds az %+.3f alt %+.3f \"/s\n",
                    raR, decR, zM - zS, aM - aS);
        CHECK(std::fabs((zM - zS) - (17.13 - 17.28)) < 0.03);
        CHECK(std::fabs((aM - aS) - (-10.93 + 11.33)) < 0.03);
        // Topocentric, not geocentric: from the geocentre the same instant
        // reads about 0.57 "/s of RA, from the site about 0.38.
        raduk::sky::LunarObserver g;
        double raG = 0, decG = 0;
        CHECK(raduk::sky::MoonTopocentricRates(jd, g, raG, decG));
        CHECK(raG > raR + 0.1);
    }
    std::printf("sky_rates: %s (%d failures)\n", fails ? "FAIL" : "PASS", fails);
    return fails ? 1 : 0;
}
