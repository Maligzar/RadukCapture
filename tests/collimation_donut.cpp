// collimation_donut: phase 187.0. A defocused star's shadow offset is
// measured, and the learned screw response solves the turns that cancel it.
#include "core/CollimationDonut.h"
#include <cmath>
#include <cstdio>
#include <random>
#include <vector>

using namespace raduk::core;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

// A defocused star: a disc of radius R at (cx, cy) with a hole of radius
// 0.34 R (the 8SE's obstruction) shifted by (hx, hy), plus noise.
static std::vector<float> Donut(int n, double cx, double cy, double R, double hx, double hy, unsigned seed) {
    std::mt19937 rng(seed);
    std::normal_distribution<double> g(0, 2.0);
    std::vector<float> img((size_t)n * n);
    for (int y = 0; y < n; ++y)
        for (int x = 0; x < n; ++x) {
            double v = 100.0;
            const double d = std::hypot(x - cx, y - cy), dh = std::hypot(x - cx - hx, y - cy - hy);
            if (d <= R && dh > 0.34 * R) v += 800.0;
            img[(size_t)y * n + x] = (float)(v + g(rng));
        }
    return img;
}

int main() {
    const int n = 160;
    // 1. Centred: offset near zero.
    {
        const auto img = Donut(n, 80, 80, 40, 0, 0, 1);
        const auto r = MeasureDonut(img.data(), n, n);
        CHECK(r.valid);
        CHECK(std::fabs(r.ringX - 80) < 0.5 && std::fabs(r.ringY - 80) < 0.5);
        CHECK(r.offsetFraction < 0.02);
        CHECK(std::fabs(r.radiusPx - 40) < 2.0);
    }
    // 2. The hole shifted 4 px right, 2 px down: the measured offset points
    // that way. The ring's own centroid moves the other way (light is
    // missing on the hole's side), so the hole-minus-ring offset is larger
    // than the hole's shift: the sign and direction are what matter.
    {
        const auto img = Donut(n, 80, 80, 40, 4, 2, 2);
        const auto r = MeasureDonut(img.data(), n, n);
        CHECK(r.valid && r.offsetX > 3.5 && r.offsetY > 1.5);
        CHECK(std::fabs(r.angleDeg - std::atan2(2.0, 4.0) * 180 / 3.14159265) < 5.0);
        CHECK(r.offsetFraction > 0.08 && r.offsetFraction < 0.2);
    }
    // 3. A focused star (tiny) and an empty frame are refused with reasons.
    {
        const auto tiny = Donut(n, 80, 80, 3, 0, 0, 3);
        CHECK(!MeasureDonut(tiny.data(), n, n).valid);
        std::vector<float> flat((size_t)n * n, 100.0f);
        CHECK(!MeasureDonut(flat.data(), n, n).valid);
    }
    // 4. Learning and solving. A true (unknown) response: each screw moves
    // the shadow along its own direction, 120 degrees apart, 1.5 px per unit.
    {
        const double k = 1.5, ang[3] = {90.0, 210.0, 330.0};
        auto shadowAt = [&](const double t[3], double baseX, double baseY) {
            double hx = baseX, hy = baseY;
            for (int i = 0; i < 3; ++i) {
                hx += k * t[i] * std::cos(ang[i] * 3.14159265 / 180);
                hy += k * t[i] * std::sin(ang[i] * 3.14159265 / 180);
            }
            return MeasureDonut(Donut(n, 80, 80, 40, hx, hy, 7).data(), n, n);
        };
        const double zero[3] = {0, 0, 0};
        const double baseX = 5.0, baseY = -3.0;     // miscollimated to start
        const DonutResult before = shadowAt(zero, baseX, baseY);
        CHECK(before.valid && before.offsetFraction > 0.1);
        ScrewResponse s;
        CHECK(!SolveScrews(s, before).valid);       // not taught yet
        for (int i = 0; i < 3; ++i) {
            double t[3] = {0, 0, 0}; t[i] = 2.0;     // the owner turns screw i two units
            LearnScrew(s, i, before, shadowAt(t, baseX, baseY), 2.0);
        }
        CHECK(s.Ready());
        const ScrewPlan p = SolveScrews(s, before);
        CHECK(p.valid && p.residualPx < 0.5);
        std::printf("  plan: %s (residual %.2f px)\n", p.text.c_str(), p.residualPx);
        // Apply the plan to the true model: the shadow comes back near centre.
        const DonutResult after = shadowAt(p.turns, baseX, baseY);
        CHECK(after.valid && after.offsetFraction < 0.03);
        // Minimum norm: no turn bigger than it needs to be.
        double norm = 0; for (double t : p.turns) norm += t * t;
        CHECK(std::sqrt(norm) < 10.0);
    }
    // 5. Degenerate calibration (all screws the same way) is refused.
    {
        ScrewResponse s;
        for (int i = 0; i < 3; ++i) { s.dx[i] = 1.0; s.dy[i] = 0.5; s.learned[i] = true; }
        DonutResult d; d.valid = true; d.offsetX = 3; d.offsetY = 1;
        const auto p = SolveScrews(s, d);
        CHECK(!p.valid && std::string(p.why).find("same way") != std::string::npos);
    }

    if (fails) { std::printf("collimation_donut: %d failure(s)\n", fails); return 1; }
    std::printf("collimation_donut: all passed\n");
    return 0;
}
