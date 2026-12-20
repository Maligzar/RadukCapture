// ============================================================
//  moon_register -- phase 212: where on the Moon a frame is
//
//  sky/MoonRegister.h matches a frame against tonight's Moon drawn from an
//  albedo map. Here the map is made up (seas and a few thousand craters
//  stamped on an equirectangular grid, the WAC map's size), so the test
//  needs no file and no WIC, and the frames are drawn from it at the rig's
//  0.203"/px, 3840x2160, with noise:
//    1. the geometry: a place on the sky, the frame's axes, round trips;
//    2. a frame at a known place and angle is found within 3" and 1 deg,
//       from a guess 10' off and with the angle unknown;
//    3. a mirrored frame is found mirrored;
//    4. a dark or flat frame is refused, not answered;
//    5. near the terminator, with relief the map does not have: whatever
//       is accepted is right (the bench, moon-tracking-bench, has the
//       same with the real map).
// ============================================================

#include "sky/MoonRegister.h"

#include <cstdio>
#include <random>

using namespace raduk::sky;

static int g_fail = 0;
static void Check(bool ok, const char* what) {
    printf("  [%s] %s\n", ok ? " ok " : "FAIL", what);
    if (!ok) ++g_fail;
}

#include "MoonFixtures.h"

int main() {
    printf("Moon registration: where on the Moon a frame is (phase 212)\n");
    MakeMap();
    LunarObserver o;
    o.latDeg = 33.87; o.lonDeg = -112.14; o.elevM = 550.0; o.set = true;
    const double jd = 2461394.730556;   // 2026-12-20 05:32 UT, 80% lit
    const LunarView v = LunarViewAt(jd, o);
    const double moonR = std::asin(MOON_RADIUS_KM / v.distKm) * ARCSEC_PER_RAD;
    std::mt19937 rng(5);

    printf("\n1. Geometry\n");
    {
        double e = 0, n = 0;
        Check(PlaceOnSky(jd, o, 0.0, 0.0, e, n) && std::hypot(e, n) < moonR * 0.2,
              "the mean centre of the disc is near the middle tonight");
        Check(!PlaceOnSky(jd, o, 0.0, 180.0, e, n), "the far side is not on the sky");
        double ue, un, re, rn;
        moonreg::FrameAxes(30.0, false, ue, un, re, rn);
        Check(std::fabs(ue * re + un * rn) < 1e-9 && std::fabs(ue * ue + un * un - 1) < 1e-9,
              "the frame's up and right are square and unit");
        Check(std::fabs((ue * rn - un * re) - 1.0) < 1e-9, "unmirrored, right is west of up");
        double x = 0, y = 0;
        SkyToFrame(100.0, 200.0, 100.0, 200.0, 30.0, false, 0.2, x, y);
        Check(std::fabs(x) < 1e-9 && std::fabs(y) < 1e-9, "the frame centre is at the frame centre");
        SkyToFrame(100.0 + 20.0 * ue, 200.0 + 20.0 * un, 100.0, 200.0, 30.0, false, 0.2, x, y);
        Check(std::fabs(x) < 1e-6 && std::fabs(y + 100.0) < 1e-6, "20\" toward up is 100 px up");
    }

    auto request = [&](const std::vector<uint8_t>& f, double gE, double gN) {
        MoonRegisterRequest q;
        q.data = f.data(); q.width = 3840; q.height = 2160; q.bitDepth = 8;
        q.plateScaleArcsecPx = 0.203; q.jdUt = jd; q.obs = o; q.albedo = Albedo;
        q.haveGuess = true; q.guessEastArcsec = gE; q.guessNorthArcsec = gN; q.searchRadiusArcsec = 900.0;
        return q;
    };
    const moonreg::SkyPlane p = moonreg::PlaneOf(v);
    auto litPlace = [&](double minAlt, double maxAlt, double& fE, double& fN) {
        std::uniform_real_distribution<double> U(-1.0, 1.0);
        for (int g = 0; g < 20000; ++g) {
            fE = U(rng) * moonR * 0.8; fN = U(rng) * moonR * 0.8;
            double sa = 0;
            if (moonreg::SkyBrightness(v, p, fE, fN, Albedo, &sa) > 0 && sa > minAlt && sa < maxAlt) return true;
        }
        return false;
    };

    printf("\n2. A frame at a known place, angle unknown, guess 10' off\n");
    {
        int right = 0, okc = 0;
        for (int t = 0; t < 3; ++t) {
            double fE, fN;
            litPlace(20.0, 90.0, fE, fN);
            const double ang = 40.0 + 110.0 * t;
            const auto f = Frame(v, fE, fN, ang, false, 0.0, rng);
            const auto r = RegisterMoonFrame(request(f, fE + 420.0, fN - 420.0));
            const double err = std::hypot(r.eastArcsec - fE, r.northArcsec - fN);
            const double aerr = std::fabs(std::remainder(r.angleDeg - ang, 360.0));
            printf("    at (%.0f, %.0f)\" angle %.0f: %s score %.2f margin %.2f, off %.1f\", angle off %.2f deg%s\n",
                   fE, fN, ang, r.ok ? "ok" : r.why.c_str(), r.score, r.margin, err, aerr, r.mirrored ? ", MIRRORED" : "");
            if (r.ok) ++okc;
            if (r.ok && err < 3.0 && aerr < 1.0 && !r.mirrored) ++right;
        }
        Check(okc == 3, "all three are answered");
        Check(right == 3, "within 3\" and 1 deg, not mirrored");
    }

    printf("\n3. A mirrored frame, angle known roughly\n");
    {
        double fE, fN;
        litPlace(20.0, 90.0, fE, fN);
        const auto f = Frame(v, fE, fN, 200.0, true, 0.0, rng);
        auto q = request(f, fE, fN);
        q.haveAngle = true; q.angleDeg = 195.0;
        const auto r = RegisterMoonFrame(q);
        printf("    %s score %.2f, off %.1f\", angle %.2f%s\n", r.ok ? "ok" : r.why.c_str(), r.score,
               std::hypot(r.eastArcsec - fE, r.northArcsec - fN), r.angleDeg, r.mirrored ? ", mirrored" : "");
        Check(r.ok && r.mirrored, "found, and found mirrored");
        Check(std::hypot(r.eastArcsec - fE, r.northArcsec - fN) < 3.0 &&
              std::fabs(std::remainder(r.angleDeg - 200.0, 360.0)) < 1.0, "in the right place at the right angle");
    }

    printf("\n4. Nothing to match\n");
    {
        std::vector<uint8_t> dark((size_t)3840 * 2160, 3), flat((size_t)3840 * 2160, 160);
        const auto r1 = RegisterMoonFrame(request(dark, 0.0, 0.0));
        const auto r2 = RegisterMoonFrame(request(flat, 0.0, 0.0));
        printf("    dark: %s; flat: %s\n", r1.why.c_str(), r2.why.c_str());
        Check(!r1.ok, "a dark frame is refused");
        Check(!r2.ok, "a flat frame is refused");
        Check(!RegisterMoonFrame(MoonRegisterRequest{}).ok, "no frame is refused");
    }

    printf("\n5. Near the terminator, relief the map does not have\n");
    {
        int answered = 0, wrong = 0;
        for (int t = 0; t < 6; ++t) {
            double fE, fN;
            litPlace(2.0, 15.0, fE, fN);
            const double ang = 25.0 + 57.0 * t;
            const auto f = Frame(v, fE, fN, ang, false, 1.5, rng);
            const auto r = RegisterMoonFrame(request(f, fE - 300.0, fN + 300.0));
            const double err = std::hypot(r.eastArcsec - fE, r.northArcsec - fN);
            printf("    Sun %.1f deg up: %s score %.2f margin %.2f, off %.1f\"\n", r.sunAltDeg,
                   r.ok ? "ok" : r.why.c_str(), r.score, r.margin, err);
            if (r.ok) { ++answered; if (err > 10.0) ++wrong; }
        }
        printf("    %d of 6 answered\n", answered);
        Check(wrong == 0, "whatever is accepted near the terminator is right");
    }

    printf("\n%s\n", g_fail ? "FAILED" : "PASS");
    return g_fail ? 1 : 0;
}
