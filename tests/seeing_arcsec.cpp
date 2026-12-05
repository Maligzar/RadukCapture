// seeing_arcsec: phase 188.0. Jitter of a known r0 gives that seeing back;
// drift and a narrow shake are found and left out.
#include "core/SeeingArcsec.h"
#include <cmath>
#include <cstdio>
#include <random>

using namespace raduk::core;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

static const double kD = 0.203, kLam = 550e-9, kScale = 0.203;

// One-axis rms in arcsec that Kolmogorov predicts for r0.
static double PredictedJitter(double r0) {
    const double s2 = 0.170 * kLam * kLam * std::pow(kD, -1.0 / 3.0) * std::pow(r0, -5.0 / 3.0);
    return std::sqrt(s2) * 206264.806;
}

static SeeingInput Series(double r0, int n, double fps, double driftPxPerS, double shakeHz,
                          double shakeAmpPx, unsigned seed) {
    std::mt19937 rng(seed);
    const double sPx = PredictedJitter(r0) / kScale;
    std::normal_distribution<double> g(0.0, sPx);
    SeeingInput in;
    in.arcsecPerPx = kScale; in.apertureM = kD; in.wavelengthM = kLam; in.exposureMs = 2.0;
    for (int i = 0; i < n; ++i) {
        const double t = i / fps;
        const double sh = shakeAmpPx * std::sin(6.283185307179586 * shakeHz * t);
        in.t.push_back(t);
        in.x.push_back(100 + driftPxPerS * t + 0.02 * t * t + g(rng) + sh);
        in.y.push_back(80 - 0.5 * driftPxPerS * t + g(rng) + 0.6 * sh);
    }
    return in;
}

int main() {
    const double r0 = 0.10;
    const double truth = 0.98 * kLam / r0 * 206264.806;   // 1.13"
    std::printf("predicted jitter %.2f\" rms for r0 10 cm, seeing %.2f\"\n", PredictedJitter(r0), truth);

    // 1. Clean jitter.
    {
        auto r = MeasureSeeing(Series(r0, 2048, 100, 0, 0, 0, 1));
        std::printf("clean: %s\n", r.summary.c_str());
        CHECK(r.ok); CHECK(!r.shake); CHECK(!r.lowerBound);
        CHECK(std::fabs(r.seeingArcsec - truth) / truth < 0.08);
        CHECK(std::fabs(r.r0Cm - 10.0) < 1.0);
    }
    // 2. Drift: 2 px/s and a curve are removed.
    {
        auto r = MeasureSeeing(Series(r0, 2048, 100, 2.0, 0, 0, 2));
        std::printf("drift: %s\n", r.summary.c_str());
        CHECK(r.ok); CHECK(std::fabs(r.seeingArcsec - truth) / truth < 0.08);
    }
    // 3. Shake at 6.3 Hz, larger than the seeing: found, left out.
    {
        auto r = MeasureSeeing(Series(r0, 2048, 100, 1.0, 6.3, 6.0, 3));
        std::printf("shake: %s\n", r.summary.c_str());
        CHECK(r.ok); CHECK(r.shake);
        CHECK(std::fabs(r.shakeHz - 6.3) < 0.1);
        CHECK(std::fabs(r.seeingArcsec - truth) / truth < 0.15);
    }
    // 4. Worse seeing reads worse; better reads better.
    {
        auto bad = MeasureSeeing(Series(0.05, 1024, 100, 0, 0, 0, 4));
        auto good = MeasureSeeing(Series(0.20, 1024, 100, 0, 0, 0, 5));
        std::printf("r0 5 cm: %.2f\"  r0 20 cm: %.2f\"\n", bad.seeingArcsec, good.seeingArcsec);
        CHECK(bad.seeingArcsec > 2.0 && good.seeingArcsec < 0.7);
    }
    // 5. Planet disc and long exposure are lower bounds; noise is subtracted.
    {
        auto in = Series(r0, 1024, 100, 0, 0, 0, 6);
        in.extendedObject = true;
        auto r = MeasureSeeing(in);
        CHECK(r.ok && r.lowerBound);
        CHECK(r.summary.find("at least") != std::string::npos);
        in.extendedObject = false; in.exposureMs = 30;
        CHECK(MeasureSeeing(in).lowerBound);
        in.exposureMs = 2; in.centroidNoisePx = 1000;
        CHECK(!MeasureSeeing(in).ok);
    }
    // 6. Refusals.
    {
        auto in = Series(r0, 100, 100, 0, 0, 0, 7);
        CHECK(!MeasureSeeing(in).ok);
        in = Series(r0, 512, 100, 0, 0, 0, 7); in.arcsecPerPx = 0;
        CHECK(!MeasureSeeing(in).ok);
    }
    if (fails) { std::printf("seeing_arcsec: %d failure(s)\n", fails); return 1; }
    std::printf("seeing_arcsec: all passed\n");
    return 0;
}
