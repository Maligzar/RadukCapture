// detail_meter: phase 185.0. The finest period above the noise, in pixels
// and arcseconds, falls as blur rises, and noise alone is not detail.
#include "core/DetailMeter.h"
#include <cmath>
#include <cstdio>
#include <random>
#include <vector>

using namespace raduk::core;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

// A textured "surface": white noise blurred by a Gaussian of sigma px,
// scaled to a fixed contrast, plus sensor noise.
static std::vector<float> Scene(int n, double sigma, double noise, unsigned seed) {
    std::mt19937 rng(seed);
    std::normal_distribution<double> g(0.0, 1.0);
    std::vector<double> tex((size_t)n * n);
    for (auto& v : tex) v = g(rng);
    std::vector<double> tmp(tex.size());
    const int R = (int)std::ceil(3 * sigma);
    std::vector<double> k(2 * R + 1);
    double ks = 0; for (int i = -R; i <= R; ++i) ks += (k[i + R] = std::exp(-i * i / (2 * sigma * sigma)));
    for (auto& v : k) v /= ks;
    for (int y = 0; y < n; ++y) for (int x = 0; x < n; ++x) {
        double s = 0; for (int i = -R; i <= R; ++i) s += k[i + R] * tex[(size_t)y * n + ((x + i + n) % n)];
        tmp[(size_t)y * n + x] = s; }
    for (int y = 0; y < n; ++y) for (int x = 0; x < n; ++x) {
        double s = 0; for (int i = -R; i <= R; ++i) s += k[i + R] * tmp[(size_t)((y + i + n) % n) * n + x];
        tex[(size_t)y * n + x] = s; }
    double sd = 0; for (double v : tex) sd += v * v; sd = std::sqrt(sd / tex.size());
    std::vector<float> out(tex.size());
    for (size_t i = 0; i < tex.size(); ++i) out[i] = (float)(100.0 + 20.0 * tex[i] / sd + noise * g(rng));
    return out;
}

int main() {
    const int n = 256;
    DetailInput in; in.width = n; in.height = n; in.windowPx = 256;
    in.arcsecPerPx = 0.203; in.apertureMm = 203.2;

    // 1. Sharper scenes resolve finer periods; monotonic in blur.
    double prev = 0.0;
    for (double sigma : {1.0, 2.0, 4.0}) {
        const auto img = Scene(n, sigma, 1.0, 7);
        in.pixels = img.data();
        const DetailResult r = MeasureDetail(in);
        CHECK(r.valid);
        CHECK(r.finestPeriodPx > prev);
        prev = r.finestPeriodPx;
        // Loose bounds only: the trend is the point, and the exact
        // figure depends on contrast and noise.
        CHECK(r.finestPeriodPx > 1.2 * sigma && r.finestPeriodPx < 12.0 * sigma);
        std::printf("  sigma %.1f px: finest period %.2f px = %.2f\" (limit %.2f\", %.0f%%)\n",
                    sigma, r.finestPeriodPx, r.finestPeriodArcsec, r.opticalLimitArcsec, 100 * r.fractionOfLimit);
    }
    // 2. More noise hides fine detail: the same scene, noisier, gives a coarser period.
    {
        const auto clean = Scene(n, 2.0, 0.5, 11), noisy = Scene(n, 2.0, 8.0, 11);
        in.pixels = clean.data(); const auto a = MeasureDetail(in);
        in.pixels = noisy.data(); const auto b = MeasureDetail(in);
        CHECK(a.valid && b.valid && b.finestPeriodPx > a.finestPeriodPx);
    }
    // 3. Noise alone is not detail.
    {
        std::mt19937 rng(3); std::normal_distribution<double> g(0, 5);
        std::vector<float> img((size_t)n * n);
        for (auto& v : img) v = (float)(100 + g(rng));
        in.pixels = img.data();
        const auto r = MeasureDetail(in);
        CHECK(!r.valid);
    }
    // 4. The optical limit: lambda/D for 203.2 mm at 550 nm is 0.558".
    {
        const auto img = Scene(n, 1.0, 1.0, 5);
        in.pixels = img.data();
        const auto r = MeasureDetail(in);
        CHECK(std::fabs(r.opticalLimitArcsec - 0.558) < 0.002);
        CHECK(r.fractionOfLimit > 0.0 && r.fractionOfLimit <= 1.0);
    }
    // 5. Small frames shrink the window; too small is refused; a flat image has no floor.
    {
        const auto img = Scene(128, 1.5, 1.0, 9);
        DetailInput s = in; s.width = 128; s.height = 128; s.pixels = img.data();
        const auto r = MeasureDetail(s);
        CHECK(r.valid && r.windowPx == 128);
        std::vector<float> tiny(20 * 20, 1.0f);
        DetailInput t = in; t.width = 20; t.height = 20; t.pixels = tiny.data();
        CHECK(!MeasureDetail(t).valid);
        std::vector<float> flat((size_t)n * n, 50.0f);
        in.pixels = flat.data();
        CHECK(!MeasureDetail(in).valid);
    }

    // 6. Phase 185.1: on an 8-bit RGB frame larger than the window, cropped
    //    around the target, sharper still reads finer, and an off-centre
    //    target is found where it is said to be.
    {
        const int W = 640, H = 480;
        auto rgbOf = [&](double sigma, int tx, int ty) {
            const auto tex = Scene(n, sigma, 0.5, 21);
            std::vector<uint8_t> rgb((size_t)W * H * 3, 10);
            double lo = 1e9, hi = -1e9;
            for (float v : tex) { lo = std::min(lo, (double)v); hi = std::max(hi, (double)v); }
            for (int y = 0; y < n; ++y) for (int x = 0; x < n; ++x) {
                const int X = tx - n / 2 + x, Y = ty - n / 2 + y;
                if (X < 0 || Y < 0 || X >= W || Y >= H) continue;
                const uint8_t g = (uint8_t)(40 + 180 * (tex[(size_t)y * n + x] - lo) / (hi - lo));
                uint8_t* p = &rgb[((size_t)Y * W + X) * 3];
                p[0] = g; p[1] = g; p[2] = g;
            }
            return rgb;
        };
        const auto sharp = rgbOf(1.0, 420, 250), soft = rgbOf(3.0, 420, 250);
        const auto a = MeasureDetailRgb8(sharp.data(), W, H, 420, 250, 0.203, 203.2);
        const auto b = MeasureDetailRgb8(soft.data(), W, H, 420, 250, 0.203, 203.2);
        std::printf("  rgb8: sharp %.2f\", soft %.2f\"\n", a.finestPeriodArcsec, b.finestPeriodArcsec);
        CHECK(a.valid && b.valid && a.windowPx == 256);
        CHECK(b.finestPeriodArcsec > a.finestPeriodArcsec);
        // The flat background beside it has nothing.
        const auto c = MeasureDetailRgb8(sharp.data(), W, H, 100, 100, 0.203, 203.2, 128);
        CHECK(!c.valid);
        CHECK(!MeasureDetailRgb8(nullptr, W, H, 0, 0, 0.2, 200).valid);
    }

    if (fails) { std::printf("detail_meter: %d failure(s)\n", fails); return 1; }
    std::printf("detail_meter: all passed\n");
    return 0;
}
