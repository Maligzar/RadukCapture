// sky_map_orientation: which way round the sky map is (2026-12-19).
//
// The owner, 2026-12-17 under the sky: "When I am facing North and the
// Scope is East the map was showing East and West on the wrong sides of
// the screen." The all-sky view drew East on the left (Phase 63, a chart
// read looking up). It now draws the sky as the ground lies, seen from
// above: North at the top, East on the right, the way the operator
// stands at the scope facing north. These checks pin that, and that the
// inverse used for clicks and the compass letters agree with it.
#include "sky/SkyChart.h"

#include <cmath>
#include <cstdio>
#include <string>

using namespace raduk::sky;

static int g_fail = 0;
static void Check(bool ok, const char* what, const std::string& got = "") {
    std::printf("  [%s] %-62s %s\n", ok ? "PASS" : "FAIL", what, got.c_str());
    if (!ok) ++g_fail;
}
static std::string XY(float x, float y) {
    char b[64]; std::snprintf(b, sizeof(b), "(%.1f, %.1f)", x, y); return b;
}

int main() {
    std::printf("sky_map_orientation\n");
    const float cx = 400.0f, cy = 300.0f, R = 280.0f;
    float x = 0, y = 0;

    // The night's case: the scope low in the east, the operator facing north.
    AllSkyToXY(20.0, 90.0, cx, cy, R, x, y);
    Check(x > cx + 100.0f && std::fabs(y - cy) < 1.0f, "a scope due east plots right of centre", XY(x, y));
    AllSkyToXY(20.0, 270.0, cx, cy, R, x, y);
    Check(x < cx - 100.0f && std::fabs(y - cy) < 1.0f, "due west plots left of centre", XY(x, y));
    AllSkyToXY(20.0, 0.0, cx, cy, R, x, y);
    Check(y < cy - 100.0f && std::fabs(x - cx) < 1.0f, "due north plots at the top", XY(x, y));
    AllSkyToXY(20.0, 180.0, cx, cy, R, x, y);
    Check(y > cy + 100.0f && std::fabs(x - cx) < 1.0f, "due south plots at the bottom", XY(x, y));

    // Azimuth runs clockwise on the screen: north, then east, then south.
    AllSkyToXY(30.0, 45.0, cx, cy, R, x, y);
    Check(x > cx && y < cy, "north-east is upper right", XY(x, y));
    AllSkyToXY(30.0, 225.0, cx, cy, R, x, y);
    Check(x < cx && y > cy, "south-west is lower left", XY(x, y));

    // Altitude: the zenith at the centre, the horizon on the rim.
    AllSkyToXY(90.0, 123.0, cx, cy, R, x, y);
    Check(std::fabs(x - cx) < 0.01f && std::fabs(y - cy) < 0.01f, "the zenith is the centre", XY(x, y));
    AllSkyToXY(0.0, 90.0, cx, cy, R, x, y);
    Check(std::fabs(x - (cx + R)) < 0.01f, "the horizon is the rim", XY(x, y));

    // The compass letter for east is on the right, from the same projection.
    float ux = 0, uy = 0;
    CompassDir(90.0, ux, uy);
    Check(ux > 0.99f && std::fabs(uy) < 1e-4f, "the E label sits on the right", XY(ux, uy));
    CompassDir(270.0, ux, uy);
    Check(ux < -0.99f, "the W label sits on the left", XY(ux, uy));

    // The inverse (clicks, wheel zoom) round-trips everywhere on the disc.
    float worst = 0.0f;
    for (int alt = 1; alt <= 89; alt += 4)
        for (int az = 0; az < 360; az += 7) {
            float px, py, a2, z2;
            AllSkyToXY(alt, az, cx, cy, R, px, py);
            AllSkyFromXY(px, py, cx, cy, R, a2, z2);
            float dz = std::fabs(z2 - (float)az); if (dz > 180.0f) dz = 360.0f - dz;
            worst = std::fmax(worst, std::fmax(std::fabs(a2 - (float)alt), dz));
        }
    char b[48]; std::snprintf(b, sizeof(b), "worst %.4f deg", worst);
    Check(worst < 0.01f, "screen to alt/az inverts the projection", b);

    // A click right of centre is east of north, matching the zoomed view,
    // which has always put increasing azimuth on the right.
    float a2, z2;
    AllSkyFromXY(cx + 100.0f, cy, cx, cy, R, a2, z2);
    Check(std::fabs(z2 - 90.0f) < 0.01f, "a click right of centre reads azimuth 90", XY(a2, z2));

    std::printf(g_fail ? "FAILED: %d\n" : "all passed\n", g_fail);
    return g_fail ? 1 : 0;
}
