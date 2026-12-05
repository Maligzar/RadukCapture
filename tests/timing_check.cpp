// timing_check: phase 191.0. A simulated PPS LED through a camera whose
// stamps are off by a set amount: the offset and its spread come back.
#include "core/TimingCheck.h"
#include <cmath>
#include <cstdio>
#include <random>

using namespace raduk::core;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

// fps frames a second, exposure E, true offset delta (true start = stamp
// + delta) with jitter, LED on for pulse seconds at each whole second.
static std::vector<TimingFrame> Record(double fps, double E, double delta, double jitter, double pulse,
                                       double seconds, double noise, unsigned seed) {
    std::mt19937 rng(seed);
    std::normal_distribution<double> gj(0.0, jitter), gn(0.0, noise);
    std::vector<TimingFrame> out;
    const double t0 = 43200.123;   // stamps start off the second
    for (int i = 0; i < (int)(seconds * fps); ++i) {
        const double stamp = t0 + i / fps;
        const double a = stamp + delta + gj(rng), b = a + E;
        double lit = 0.0;
        for (double k = std::floor(a) - 1; k <= std::ceil(b); k += 1.0) {
            const double lo = std::max(a, k), hi = std::min(b, k + pulse);
            if (hi > lo) lit += hi - lo;
        }
        out.push_back({stamp, 20.0 + 200.0 * lit / E + gn(rng)});
    }
    return out;
}

int main() {
    // 1. 97.3 fps (so the second falls at every phase of the frame), 8 ms exposure (2.3 ms gap), stamps 37 ms late.
    {
        auto f = Record(97.3, 0.008, -0.037, 0.0003, 0.1, 30, 1.0, 1);
        auto r = MeasureTiming(f, 0.008);
        std::printf("97.3 fps: %s\n", r.summary.c_str());
        CHECK(r.ok);
        CHECK(std::fabs(r.offsetMs + 37.0) < 0.3);
        CHECK(r.spreadMs > 0.1 && r.spreadMs < 0.8);
        CHECK(r.used >= 15);
        CHECK(r.inGap > 0);   // some switch-ons land in the 2 ms gap
    }
    // 2. Stamps early, and a positive offset.
    {
        auto f = Record(50, 0.015, 0.012, 0.0001, 0.1, 30, 0.5, 2);
        auto r = MeasureTiming(f, 0.015);
        std::printf("50 fps: %s\n", r.summary.c_str());
        CHECK(r.ok && std::fabs(r.offsetMs - 12.0) < 0.3);
    }
    // 3. Refusals: no LED, too faint, too short an exposure for the gap.
    {
        auto f = Record(100, 0.008, -0.037, 0.0003, 0.1, 30, 1.0, 3);
        for (auto& x : f) x.level = 20.0;
        CHECK(!MeasureTiming(f, 0.008).ok);
        auto faint = Record(97.3, 0.008, 0, 0, 0.1, 30, 30.0, 4);   // LED 200, noise 30
        { auto rf = MeasureTiming(faint, 0.008); std::printf("faint: %s\n", rf.ok ? rf.summary.c_str() : rf.why.c_str()); CHECK(!rf.ok); }
        CHECK(!MeasureTiming(f, 0.0).ok);
        // 1 ms exposure at 10 fps: almost every switch-on is in the gap.
        auto gap = Record(10.03, 0.001, 0, 0, 0.3, 20, 1.0, 5);
        auto rg = MeasureTiming(gap, 0.001);
        std::printf("gap case: %s\n", rg.ok ? rg.summary.c_str() : rg.why.c_str());
        CHECK(!rg.ok);
    }
    if (fails) { std::printf("timing_check: %d failure(s)\n", fails); return 1; }
    std::printf("timing_check: all passed\n");
    return 0;
}
