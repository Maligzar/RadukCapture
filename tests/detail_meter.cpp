// detail_meter: phase 185.0. The finest period above the noise, in pixels
// and arcseconds, falls as blur rises, and noise alone is not detail.
// Phase 185.1b: on the 16-bit superpixel stack (section 7), a run's best
// (section 8) and the meter's own stack, fed frames as the preview gets
// them, with no STACK mode on (section 9).
#include "core/DetailMeter.h"
#include "core/DetailRunStack.h"
#include <algorithm>
#include <cstdint>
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

    // 7. Phase 185.1b: the measure on a 16-bit stack's superpixel mean.
    //    The same texture, sharper reads finer; the scale doubles (a
    //    superpixel is two sensor pixels); flat background is nothing.
    {
        const int SW = 320, SH = 240;
        auto superOf = [&](double sigma) {
            const auto tex = Scene(128, sigma, 0.3, 31);
            std::vector<float> rgb((size_t)SW * SH * 3, 2000.0f);
            for (int y = 0; y < 128; ++y) for (int x = 0; x < 128; ++x) {
                const float g = 300.0f * tex[(size_t)y * 128 + x];   // ~30000 ADU
                float* p = &rgb[((size_t)(y + 60) * SW + (x + 150)) * 3];
                p[0] = g; p[1] = g; p[2] = g;
            }
            return rgb;
        };
        const auto sharp = superOf(0.8), soft = superOf(2.5);
        const auto a = MeasureDetailSuper(sharp.data(), SW, SH, 214, 124, 0.203, 203.2);
        const auto b = MeasureDetailSuper(soft.data(), SW, SH, 214, 124, 0.203, 203.2);
        std::printf("  super: sharp %.2f\" (%.1f superpx), soft %.2f\"\n",
                    a.finestPeriodArcsec, a.finestPeriodPx, b.finestPeriodArcsec);
        CHECK(a.valid && b.valid && a.windowPx == 128);
        CHECK(b.finestPeriodArcsec > a.finestPeriodArcsec);
        CHECK(std::fabs(a.finestPeriodArcsec - a.finestPeriodPx * 0.406) < 1e-9);
        CHECK(!MeasureDetailSuper(sharp.data(), SW, SH, 40, 200, 0.203, 203.2, 64).valid);
        CHECK(MeasureDetailSuper(sharp.data(), SW, SH, 214, 124, 0.0, 203.2).finestPeriodArcsec == 0.0);
    }

    // 8. A run's best: the finest reading, with its own fraction; invalid
    //    readings are not counted; Begin forgets the last run.
    {
        DetailRunBest b;
        CHECK(!b.Has());
        DetailResult r; r.valid = true; r.finestPeriodArcsec = 0.9; r.fractionOfLimit = 0.62; r.opticalLimitArcsec = 0.558;
        CHECK(b.Offer(r) && b.Has() && b.finestArcsec == 0.9 && b.fraction == 0.62);
        r.finestPeriodArcsec = 1.1; r.fractionOfLimit = 0.51;
        CHECK(!b.Offer(r) && b.finestArcsec == 0.9 && b.fraction == 0.62 && b.measured == 2);
        r.finestPeriodArcsec = 0.7; r.fractionOfLimit = 0.80;
        CHECK(b.Offer(r) && b.finestArcsec == 0.7 && b.fraction == 0.80);
        DetailResult bad; bad.valid = false; bad.finestPeriodArcsec = 0.1;
        CHECK(!b.Offer(bad) && b.measured == 3 && b.finestArcsec == 0.7);
        b.Begin();
        CHECK(!b.Has() && b.measured == 0);
    }

    // 9. Phase 185.1b: the meter's own stack, with no STACK mode on. A
    //    textured disc on an 800x600 RGGB sensor, jittered by seeing and
    //    noisy, offered as the preview would. As the defocus blur rises
    //    (the emulator's 94.4a, stood in for here) the run's best period
    //    rises step by step: the plan's 185.1 acceptance, on the bench.
    //    The steps start at 1 px: finer than that, the superpixel grid
    //    (a 0.81" Nyquist period at 0.203"/px) cannot tell them apart.
    {
        const int W = 800, H = 600, R = 120, CX = 430, CY = 280;
        // The surface: fine texture inside a soft-limbed disc.
        const auto tex = Scene(512, 0.7, 0.0, 41);
        std::vector<float> base((size_t)W * H, 0.0f);
        for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
            const double d = std::hypot(x - CX, y - CY);
            const double limb = std::clamp((R - d) / 6.0, 0.0, 1.0);
            if (limb <= 0) continue;
            const float t = tex[(size_t)((y + 512 - CY % 512) % 512) * 512 + (size_t)((x + 512 - CX % 512) % 512)];
            base[(size_t)y * W + x] = (float)(limb * (t - 60.0));   // ~0..80
        }
        auto blur = [&](const std::vector<float>& in, double sigma) {
            const int Rk = (int)std::ceil(3 * sigma);
            std::vector<double> k(2 * Rk + 1); double ks = 0;
            for (int i = -Rk; i <= Rk; ++i) ks += (k[i + Rk] = std::exp(-i * i / (2 * sigma * sigma)));
            for (auto& v : k) v /= ks;
            std::vector<float> tmp(in.size()), out(in.size());
            for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
                double s = 0; for (int i = -Rk; i <= Rk; ++i) s += k[i + Rk] * in[(size_t)y * W + std::clamp(x + i, 0, W - 1)];
                tmp[(size_t)y * W + x] = (float)s; }
            for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
                double s = 0; for (int i = -Rk; i <= Rk; ++i) s += k[i + Rk] * tmp[(size_t)std::clamp(y + i, 0, H - 1) * W + x];
                out[(size_t)y * W + x] = (float)s; }
            return out;
        };
        auto runBest = [&](double sigma, int bitDepth, int* readings) {
            const auto img = blur(base, sigma);
            std::mt19937 rng(99);
            std::normal_distribution<double> noise(0.0, 1.5);
            std::uniform_int_distribution<int> jit(-5, 5);
            std::vector<uint8_t> raw((size_t)W * H * (bitDepth == 16 ? 2 : 1));
            std::vector<uint8_t> rgb((size_t)W * H * 3);
            DetailRunStack st; st.Reset();
            DetailRunBest best;
            double t = 0.0;
            for (int f = 0; f < 180; ++f, t += 0.06) {
                const int jx = jit(rng), jy = jit(rng);
                for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
                    const int sx = std::clamp(x - jx, 0, W - 1), sy = std::clamp(y - jy, 0, H - 1);
                    const double v = 4.0 + img[(size_t)sy * W + sx] + noise(rng);   // 0..~90 of 255
                    const int v16 = std::clamp((int)std::lround(v * 256.0), 0, 65535);
                    if (bitDepth == 16) { raw[((size_t)y * W + x) * 2] = (uint8_t)(v16 & 0xFF); raw[((size_t)y * W + x) * 2 + 1] = (uint8_t)(v16 >> 8); }
                    else raw[(size_t)y * W + x] = (uint8_t)(v16 >> 8);
                }
                // The preview's debayer: each 2x2 block one colour (grey here).
                for (int y = 0; y < H; y += 2) for (int x = 0; x < W; x += 2) {
                    int s = 0;
                    for (int dy = 0; dy < 2; ++dy) for (int dx = 0; dx < 2; ++dx) {
                        const size_t i = (size_t)(y + dy) * W + x + dx;
                        s += bitDepth == 16 ? ((raw[2 * i] | (raw[2 * i + 1] << 8)) >> 8) : raw[i];
                    }
                    const uint8_t g = (uint8_t)(s / 4);
                    for (int dy = 0; dy < 2; ++dy) for (int dx = 0; dx < 2; ++dx) {
                        uint8_t* p = &rgb[((size_t)(y + dy) * W + x + dx) * 3]; p[0] = p[1] = p[2] = g; }
                }
                if (st.Offer(rgb.data(), raw.data(), W, H, bitDepth, t, 0.203, 203.2)) best.Offer(st.Last());
                // A second offer in the same 50 ms is not taken.
                CHECK(!st.Offer(rgb.data(), raw.data(), W, H, bitDepth, t + 0.01, 0.203, 203.2));
            }
            if (readings) *readings = st.Readings();
            return best;
        };
        double prev = 0.0;
        for (double sigma : {1.0, 3.0, 5.0, 7.0}) {
            int n = 0;
            const DetailRunBest b = runBest(sigma, 16, &n);
            std::printf("  run stack, defocus %.1f px: best %.2f\" (%.0f%% of %.2f\") from %d readings\n",
                        sigma, b.finestArcsec, 100 * b.fraction, b.limitArcsec, n);
            CHECK(b.Has());
            CHECK(n >= 3);   // 10.8 s of frames, a reading every 2 s once the stack is full
            CHECK(b.finestArcsec > prev);
            CHECK(b.fraction > 0.0 && b.fraction <= 1.0);
            prev = b.finestArcsec;
        }
        // An 8-bit camera feeds the same stack.
        {
            const DetailRunBest b = runBest(1.5, 8, nullptr);
            CHECK(b.Has());
        }
        // Nothing before Reset, no frame, too small a frame.
        {
            DetailRunStack st; st.Reset();
            CHECK(st.Readings() == 0 && !st.Last().valid);
            std::vector<uint8_t> small(32 * 32 * 3, 0);
            CHECK(!st.Offer(small.data(), small.data(), 32, 32, 8, 0.0, 0.2, 200));
            CHECK(!st.Offer(nullptr, small.data(), 640, 480, 8, 1.0, 0.2, 200));
        }
    }

    if (fails) { std::printf("detail_meter: %d failure(s)\n", fails); return 1; }
    std::printf("detail_meter: all passed\n");
    return 0;
}
