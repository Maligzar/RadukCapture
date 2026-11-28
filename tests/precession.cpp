// precession: J2000 to the equinox of date (phase 176).
#include "core/Precession.h"
#include <cstdio>

using namespace raduk::core;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

int main() {
    // Meeus, Astronomical Algorithms, example 21.b: theta Persei with its
    // proper motion applied, J2000 to 2028 Nov 13.19 TD.
    double ra, dec;
    PrecessJ2000ToDate(41.054063, 49.227750, 2462088.69, ra, dec);
    std::printf("  theta Per: %.6f %.6f (Meeus 41.547214 49.348483)\n", ra, dec);
    CHECK(std::fabs(ra - 41.547214) * 3600.0 < 1.0);
    CHECK(std::fabs(dec - 49.348483) * 3600.0 < 1.0);
    // At J2000 itself nothing moves.
    PrecessJ2000ToDate(123.4, -56.7, 2451545.0, ra, dec);
    CHECK(std::fabs(ra - 123.4) < 1e-9 && std::fabs(dec + 56.7) < 1e-9);
    // 2026: about 0.36 degrees on the sky for a target near the equator
    // (GoToPanel.h's note), e.g. Saturn's neighbourhood at RA 8 deg.
    PrecessJ2000ToDate(8.0, 0.5, 2461373.5, ra, dec);
    const double sep = std::hypot(ra - 8.0, dec - 0.5);
    std::printf("  near RA 8 deg, Dec 0.5, 2026-11-28: moved %.3f deg\n", sep);
    CHECK(sep > 0.3 && sep < 0.42);
    std::printf("precession: %s (%d failures)\n", fails ? "FAIL" : "PASS", fails);
    return fails ? 1 : 0;
}
