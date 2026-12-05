// Phase 183.1a: the live stack's arithmetic (core/LiveStack.h).
#include "core/LiveStack.h"
#include "core/QuickLookStacker.h"

#include <cmath>
#include <cstdio>
#include <random>
#include <vector>

using namespace raduk::core;
using namespace raduk::core::livestack;
static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { std::printf("  FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)

static float& Px(std::vector<float>& v, int sw, int x, int y, int c) { return v[((size_t)y * sw + x) * 3 + c]; }

// A banded disc on the superpixel grid, centred at (cx, cy), contrast s.
static std::vector<float> Disc(int sw, int sh, float cx, float cy, float s, std::mt19937* rng = nullptr,
                               float sigma = 0.0f) {
    std::vector<float> v((size_t)sw * sh * 3, 3000.0f);
    std::normal_distribution<float> nd(0.0f, sigma > 0 ? sigma : 1.0f);
    for (int y = 0; y < sh; ++y)
        for (int x = 0; x < sw; ++x) {
            const float dx = x - cx, dy = y - cy, r = std::sqrt(dx * dx + dy * dy);
            for (int c = 0; c < 3; ++c) {
                float val = 3000.0f;
                if (r < 30.0f) val = 38000.0f + s * 15000.0f * std::sin(dy * 0.9f) + s * 6000.0f * std::sin(dx * 1.3f);
                if (rng && sigma > 0) val += nd(*rng);
                Px(v, sw, x, y, c) = val;
            }
        }
    return v;
}

// Gradient energy over the disc, the shape of ScoreWindow's numerator.
static double Energy(const std::vector<float>& v, int sw, int sh) {
    double e = 0; int n = 0;
    for (int y = sh / 2 - 20; y < sh / 2 + 20; ++y)
        for (int x = sw / 2 - 20; x < sw / 2 + 20; ++x) {
            const double gx = v[((size_t)y * sw + x + 1) * 3 + 1] - v[((size_t)y * sw + x - 1) * 3 + 1];
            const double gy = v[((size_t)(y + 1) * sw + x) * 3 + 1] - v[((size_t)(y - 1) * sw + x) * 3 + 1];
            e += gx * gx + gy * gy; ++n;
        }
    return e / n;
}

int main() {
    std::printf("\n=== 183.1a live stack ===\n");
    const int sw = 96, sh = 80;

    // The superpixel debayer keeps 16 bits and finds red by pattern.
    {
        std::vector<uint16_t> p = {1000, 50000, 2000, 60000,   3000, 3000, 3000, 3000};   // GRBG: red at (1,0)
        std::vector<float> s;
        SuperFromBayer16(p.data(), 4, 2, 1, 0, s);
        CHECK(s.size() == 6);
        CHECK(s[0] == 50000.0f && s[1] == 2000.0f && s[2] == 3000.0f);
        CHECK(s[3] == 60000.0f);
    }

    // Shifts: a whole step moves exactly; a fractional one on a ramp lands
    // where the ramp says; the margin is zero.
    {
        std::vector<float> src((size_t)sw * sh * 3), dst(src.size()), tmp(src.size());
        for (int y = 0; y < sh; ++y) for (int x = 0; x < sw; ++x) for (int c = 0; c < 3; ++c) Px(src, sw, x, y, c) = (float)(x * 10 + y);
        ShiftCubic(src.data(), dst.data(), tmp.data(), sw, sh, 3.0f, -2.0f);
        CHECK(Px(dst, sw, 10, 10, 0) == Px(src, sw, 7, 12, 0));
        CHECK(Px(dst, sw, 1, 10, 0) == 0.0f);
        ShiftCubic(src.data(), dst.data(), tmp.data(), sw, sh, 0.5f, 0.0f);
        CHECK(std::fabs(Px(dst, sw, 20, 5, 1) - (Px(src, sw, 20, 5, 1) - 5.0f)) < 1e-2f);
        ShiftCubic(src.data(), dst.data(), tmp.data(), sw, sh, -1.25f, 0.75f);
        // dst(x,y) = src(x+1.25, y-0.75) on a linear ramp: 10*(x+1.25) + (y-0.75)
        CHECK(std::fabs(Px(dst, sw, 30, 30, 2) - (10.0f * 31.25f + 29.25f)) < 1e-2f);
    }

    // The ring is the mean of the last N, after many more than N.
    {
        LiveStack ls; ls.Configure(5, false); ls.Reset(sw, sh);
        for (int i = 1; i <= 40; ++i) ls.Add(std::vector<float>((size_t)sw * sh * 3, (float)(i * 100)), 0, 0);
        CHECK(ls.Filled() == 5);
        CHECK(std::fabs(ls.Mean()[1234] - 3800.0f) < 1e-2f);   // mean of 36..40 x 100
    }
    // Exponential weighting converges on a steady input and starts at the first frame.
    {
        LiveStack ls; ls.Configure(10, true, 0.2f); ls.Reset(sw, sh);
        ls.Add(std::vector<float>((size_t)sw * sh * 3, 1000.0f), 0, 0);
        CHECK(std::fabs(ls.Mean()[0] - 1000.0f) < 1e-3f);
        for (int i = 0; i < 60; ++i) ls.Add(std::vector<float>((size_t)sw * sh * 3, 5000.0f), 0, 0);
        CHECK(std::fabs(ls.Mean()[0] - 5000.0f) < 1.0f);
    }

    // Sub-pixel registration beats whole-step registration: the same
    // disc at fractional offsets, stacked both ways.
    {
        std::mt19937 rng(3);
        std::uniform_real_distribution<float> off(-2.0f, 2.0f);
        LiveStack sub, whole; sub.Configure(20, false); whole.Configure(20, false);
        sub.Reset(sw, sh); whole.Reset(sw, sh);
        for (int i = 0; i < 20; ++i) {
            const float ox = off(rng), oy = off(rng);
            const auto f = Disc(sw, sh, sw / 2.0f + ox, sh / 2.0f + oy, 1.0f);
            sub.Add(f, -ox, -oy);
            whole.Add(f, std::round(-ox), std::round(-oy));
        }
        const auto ref = Disc(sw, sh, sw / 2.0f, sh / 2.0f, 1.0f);
        auto rms = [&](const std::vector<float>& v) {
            double e = 0; int n = 0;
            for (int y = sh / 2 - 20; y < sh / 2 + 20; ++y)
                for (int x = sw / 2 - 20; x < sw / 2 + 20; ++x) { const double d = v[((size_t)y * sw + x) * 3 + 1] - ref[((size_t)y * sw + x) * 3 + 1]; e += d * d; ++n; }
            return std::sqrt(e / n);
        };
        const double eSub = rms(sub.Mean()), eWhole = rms(whole.Mean());
        std::printf("  registration error (RMS, 16-bit units): sub-pixel %.0f, whole-step %.0f\n", eSub, eWhole);
        CHECK(eSub < 0.5 * eWhole);
        CHECK(Energy(sub.Mean(), sw, sh) > 0.9 * Energy(ref, sw, sh));   // cubic keeps the fine bands
    }

    // Wavelets: neutral gains are the identity, exactly; boosting the fine
    // layers raises detail; a stack's lower noise lets it be sharpened past
    // a single frame without the noise coming back as much.
    {
        std::mt19937 rng(11);
        const auto f = Disc(sw, sh, sw / 2.0f, sh / 2.0f, 0.6f, &rng, 1500.0f);
        std::vector<float> out;
        Gains g = NeutralGains();
        Sharpen(f, out, sw, sh, g);
        double maxd = 0; for (size_t q = 0; q < f.size(); ++q) maxd = std::max(maxd, (double)std::fabs(out[q] - f[q]));
        CHECK(maxd < 1e-6);
        g[1] = 2.0f; g[2] = 1.5f; g[4] = 1.2f;            // exercises the early exit past the last changed layer too
        Sharpen(f, out, sw, sh, g);
        CHECK(Energy(out, sw, sh) > Energy(f, sw, sh));
        // The layers still sum to the input when an unchanged layer sits in the middle.
        Gains g2 = NeutralGains(); g2[3] = 1.0001f;
        Sharpen(f, out, sw, sh, g2);
        maxd = 0; for (size_t q = 0; q < f.size(); ++q) maxd = std::max(maxd, (double)std::fabs(out[q] - f[q]));
        CHECK(maxd < 5.0);

        // Noise on the sky, before and after: one frame against a stack of 16.
        LiveStack ls; ls.Configure(16, false); ls.Reset(sw, sh);
        for (int i = 0; i < 16; ++i) ls.Add(Disc(sw, sh, sw / 2.0f, sh / 2.0f, 0.6f, &rng, 1500.0f), 0, 0);
        Gains gs = NeutralGains(); gs[0] = 3.0f; gs[1] = 2.5f;
        std::vector<float> s1, s16;
        Sharpen(f, s1, sw, sh, gs);
        Sharpen(ls.Mean(), s16, sw, sh, gs);
        auto skyNoise = [&](const std::vector<float>& v) {
            double m = 0, m2 = 0; int n = 0;
            for (int y = 2; y < 12; ++y) for (int x = 2; x < 12; ++x) { const double a = v[((size_t)y * sw + x) * 3 + 1]; m += a; m2 += a * a; ++n; }
            m /= n; return std::sqrt(std::max(0.0, m2 / n - m * m));
        };
        std::printf("  sky noise after the same sharpening: single %.0f, stack of 16 %.0f\n", skyNoise(s1), skyNoise(s16));
        CHECK(skyNoise(s16) < 0.5 * skyNoise(s1));
    }

    // Back to the preview buffer: 2x2 blocks, clipped not wrapped; and 16-bit for SAVE.
    {
        std::vector<float> img = {70000.0f, -5.0f, 25600.0f};
        std::vector<uint8_t> rgb(2 * 2 * 3, 7);
        ToPreview8(img, 1, 1, rgb.data(), 2, 2);
        CHECK(rgb[0] == 255 && rgb[1] == 0 && rgb[2] == 100);
        CHECK(rgb[9] == 255 && rgb[11] == 100);
        std::vector<uint16_t> o16; To16(img, o16);
        CHECK(o16[0] == 65535 && o16[1] == 0 && o16[2] == 25600);
    }

    // The stacker's verdict now carries the unrounded shift beside the even one.
    {
        const int w = 256, h = 192;
        std::vector<uint8_t> rgb((size_t)w * h * 3, 10);
        auto draw = [&](float cx, float cy) {
            std::fill(rgb.begin(), rgb.end(), (uint8_t)10);
            for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
                const float dx = x - cx, dy = y - cy;
                if (dx * dx + dy * dy < 900.0f) for (int c = 0; c < 3; ++c) rgb[((size_t)y * w + x) * 3 + c] = (uint8_t)(150 + 40 * std::sin(dy * 0.4f));
            }
        };
        QuickLookStacker q;
        draw(128.0f, 96.0f); q.Offer(rgb.data(), w, h);
        draw(131.0f, 96.0f); const auto v = q.Offer(rgb.data(), w, h);
        CHECK(v.admit);
        CHECK(std::fabs(v.fdx + 3.0f) < 1.5f);                // about -3, wherever the centroid lands
        CHECK(v.dx == ((int)std::lround(v.fdx) & ~1));
    }

    // Presets and rig.ini gains.
    {
        CHECK(PresetGains(0) == NeutralGains());
        CHECK(PresetGains(3)[0] > PresetGains(2)[0] && PresetGains(2)[0] > PresetGains(1)[0]);
        CHECK(PresetGains(2)[5] == 1.0f);
        Gains g = NeutralGains();
        CHECK(ParseGains("2,1.5,1.2,1,1,1", g) && g[0] == 2.0f && g[2] == 1.2f);
        Gains keep = NeutralGains();
        CHECK(!ParseGains("2,1.5,1.2,1,1", keep) && keep == NeutralGains());     // five
        CHECK(!ParseGains("2,1.5,1.2,1,1,1,1", keep));                           // seven
        CHECK(!ParseGains("2,x,1,1,1,1", keep) && !ParseGains("2,-1,1,1,1,1", keep) && !ParseGains("", keep));
    }

    // SAVE's FITS: three planes, BZERO 32768, big-endian, padded to 2880.
    {
        std::vector<uint16_t> img = {0, 32768, 65535,  1, 2, 3};   // two pixels
        const auto b = RgbFits16(img, 2, 1, 7, false);
        CHECK(b.size() % 2880 == 0);
        const std::string head(b.begin(), b.begin() + 2880);
        CHECK(head.find("NAXIS3  =                    3") != std::string::npos);
        CHECK(head.find("BZERO   =                32768") != std::string::npos);
        CHECK(head.find("STACKCNT=                    7") != std::string::npos);
        auto at = [&](size_t i) { return (int)(int16_t)((b[2880 + i * 2] << 8) | b[2880 + i * 2 + 1]); };
        CHECK(at(0) + 32768 == 0);       // red, pixel 0
        CHECK(at(1) + 32768 == 1);       // red, pixel 1
        CHECK(at(2) + 32768 == 32768);   // green, pixel 0
        CHECK(at(5) + 32768 == 3);       // blue, pixel 1
        CHECK(at(4) + 32768 == 65535);   // blue, pixel 0
    }

    std::printf(g_fail ? "\n%d FAILED\n" : "\nlive_stack: PASS (0 failures)\n", g_fail);
    return g_fail ? 1 : 0;
}
