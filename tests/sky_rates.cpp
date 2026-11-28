// sky_rates: phase 175.0, the rate each alt-az axis must turn to hold a
// fixed point of the sky.
#include "core/SkyRates.h"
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
    std::printf("sky_rates: %s (%d failures)\n", fails ? "FAIL" : "PASS", fails);
    return fails ? 1 : 0;
}
