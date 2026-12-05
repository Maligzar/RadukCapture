// Phase 183.2a: QUICK STACK's engine (core/QuickStack.h).
//
// Synthetic recordings with known, sub-pixel positions: a banded disc
// (Jupiter-like) on an RGGB sensor, and a full-frame textured surface
// (Moon-like) on a mono one. Each frame has its own sharpness and noise.
#include "core/QuickStack.h"
#include "core/ToolRunner.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <random>
#include <string>
#include <thread>
#include <vector>

using namespace raduk::core;
namespace fs = std::filesystem;
static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { std::printf("  FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)

template <class T> static void Put(std::vector<uint8_t>& b, size_t at, T v) { memcpy(b.data() + at, &v, sizeof(T)); }
static double Sharp(int i) { return 0.35 + 0.65 * std::fabs(std::sin(i * 0.37 + 0.3)); }

struct Truth { std::vector<double> cx, cy, s; };

// Scene value at (x, y) relative to the target centre; s = sharpness.
static double Disc(double dx, double dy, double s) {
    const double r = std::sqrt(dx * dx + dy * dy);
    if (r > 50.0) return 14.0;
    double v = 140.0 + 55.0 * s * std::sin(dy * 0.42) + 30.0 * s * std::sin(dx * 0.31 + dy * 0.17)
             + 40.0 * s * std::exp(-((dx - 12) * (dx - 12) + (dy + 9) * (dy + 9)) / 30.0);   // a spot
    if (r > 46.0) v = 14.0 + (v - 14.0) * (50.0 - r) / 4.0;
    return v;
}
static double Surface(double x, double y, double s) {
    return 120.0 + s * (35.0 * std::sin(x * 0.21) * std::cos(y * 0.17) + 25.0 * std::sin(x * 0.07 + y * 0.11)
                        + 18.0 * std::cos(x * 0.43 - y * 0.29)) + 20.0 * std::sin(x * 0.013 + y * 0.009);
}

static Truth WriteSer(const std::string& path, int frames, bool surface, int colorId, int w, int h,
                      const std::vector<uint16_t>* hot = nullptr) {
    Truth t;
    std::vector<uint8_t> b(178, 0);
    memcpy(b.data(), "LUCAM-RECORDER", 14);
    Put<int32_t>(b, 18, colorId);
    Put<int32_t>(b, 22, 0);
    Put<int32_t>(b, 26, w);
    Put<int32_t>(b, 30, h);
    Put<int32_t>(b, 34, 16);
    Put<int32_t>(b, 38, frames);
    std::mt19937 rng(5);
    std::normal_distribution<double> noise(0.0, 6.0), jit(0.0, 3.0);
    for (int i = 0; i < frames; ++i) {
        const double cx = w / 2.0 + jit(rng), cy = h / 2.0 + jit(rng), s = Sharp(i);
        t.cx.push_back(cx); t.cy.push_back(cy); t.s.push_back(s);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                double v = surface ? Surface(x - cx, y - cy, s) : Disc(x - cx, y - cy, s);
                v = std::clamp(v + noise(rng), 0.0, 255.0);
                uint32_t v16 = (uint32_t)(v * 256.0);
                if (hot) v16 = (std::min)(65535u, v16 + (*hot)[(size_t)y * w + x]);
                const size_t at = b.size();
                b.resize(at + 2);
                const uint16_t o = (uint16_t)v16;
                memcpy(b.data() + at, &o, 2);
            }
    }
    FILE* f = fopen(path.c_str(), "wb");
    fwrite(b.data(), 1, b.size(), f);
    fclose(f);
    return t;
}

// Gradient energy and sky noise of a grey plane from the stack (green).
static double Detail(const std::vector<float>& rgb, int sw, int sh) {
    double e = 0; int n = 0;
    for (int y = sh / 2 - 15; y < sh / 2 + 15; ++y)
        for (int x = sw / 2 - 15; x < sw / 2 + 15; ++x) {
            const double gx = rgb[((size_t)y * sw + x + 1) * 3 + 1] - rgb[((size_t)y * sw + x - 1) * 3 + 1];
            e += gx * gx; ++n;
        }
    return e / n;
}
static double SkyNoise(const std::vector<float>& rgb, int sw, int sh) {
    double s = 0, ss = 0; int n = 0;
    // Away from the disc and from the edges frames wander off.
    for (int y = 12; y < 24; ++y)
        for (int x = 12; x < 24; ++x) { const double v = rgb[((size_t)y * sw + x) * 3 + 1]; s += v; ss += v * v; ++n; }
    (void)sh;
    const double m = s / n;
    return std::sqrt((std::max)(0.0, ss / n - m * m));
}

static int Body();
int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    try { return Body(); }
    catch (const std::exception& e) { std::printf("  FAIL exception: %s\n", e.what()); return 1; }
}
static int Body() {
    std::printf("\n=== 183.2a quick stack ===\n");
    const fs::path dir = fs::temp_directory_path() / "rc_quickstack";
    fs::remove_all(dir);
    fs::create_directories(dir);

    // The disc: RGGB, 256x192, 160 frames.
    {
        const std::string p = (dir / "jupiter.ser").string();
        const Truth t = WriteSer(p, 160, false, 8, 256, 192);
        quickstack::Options o; o.percent = 25;
        int lastPass = 0; int64_t lastDone = 0;
        o.progress = [&](int pass, int64_t done, int64_t) { lastPass = pass; lastDone = done; };
        const auto r = quickstack::Run(p, o);
        CHECK(r.ok);
        CHECK(!r.surface);
        CHECK(r.sw == 128 && r.sh == 96);
        CHECK(r.used >= 36 && r.used <= 40);
        CHECK(lastPass == 2 && lastDone > 0);
        // Ranking: the frames used are the sharp ones.
        double sUsed = 0, sAll = 0; int nUsed = 0;
        for (size_t i = 0; i < t.s.size(); ++i) { sAll += t.s[i]; if (r.rows[i].used) { sUsed += t.s[i]; ++nUsed; } }
        CHECK(nUsed > 0 && sUsed / nUsed > sAll / t.s.size() + 0.15);
        CHECK(t.s[(size_t)r.bestIndex] > 0.9);
        // Registration: each used frame's shift against the truth, in
        // superpixels (half a sensor pixel).
        double worst = 0, rms = 0; int n = 0;
        const double bx = t.cx[(size_t)r.bestIndex], by = t.cy[(size_t)r.bestIndex];
        for (size_t i = 0; i < r.rows.size(); ++i) {
            if (!r.rows[i].used) continue;
            const double ex = (bx - t.cx[i]) / 2.0, ey = (by - t.cy[i]) / 2.0;
            const double d = std::hypot(r.rows[i].dx - ex, r.rows[i].dy - ey);
            worst = (std::max)(worst, d); rms += d * d; ++n;
        }
        rms = std::sqrt(rms / (std::max)(1, n));
        std::printf("  disc: %d stacked, registration rms %.3f, worst %.3f superpixels\n", r.used, rms, worst);
        CHECK(rms < 0.05 && worst < 0.1);

        // The stack against the best single frame: far less sky noise, and
        // detail kept (a misregistered stack would lose it).
        ser::Reader rd; rd.Open(p);
        std::vector<uint8_t> raw; rd.ReadFrame(r.bestIndex, raw);
        std::vector<uint16_t> p16; std::vector<float> rgb, lum; int sw = 0, sh = 0;
        quickstack::detail::ToGrid(raw.data(), rd.GetInfo(), p16, rgb, lum, sw, sh);
        const double nBest = SkyNoise(rgb, sw, sh), nStack = SkyNoise(r.stack, r.sw, r.sh);
        std::printf("  sky noise: best frame %.0f, stack %.0f\n", nBest, nStack);
        CHECK(nStack < nBest * 0.3);
        // The edges are averaged only over frames that reach them: the
        // corner is sky, not dragged toward zero by the wandering.
        // Pixels no frame reached are 0 by design (coverage says so), so
        // only covered ones count.
        auto patch = [&](int x0, int y0) {
            double m = 0; int n = 0;
            for (int y = y0; y < y0 + 6; ++y)
                for (int x = x0; x < x0 + 6; ++x) {
                    const size_t q = (size_t)y * r.sw + x;
                    if (r.coverage[q] == 0) { CHECK(r.stack[q * 3 + 1] == 0.0f); continue; }
                    m += r.stack[q * 3 + 1]; ++n;
                }
            return n ? (float)(m / n) : 0.0f;
        };
        CHECK(r.coverage.size() == (size_t)r.sw * r.sh && r.coverage[(size_t)48 * r.sw + 64] == r.used);
        const float corner = patch(0, 0), inner = patch(15, 15);
        std::printf("  sky level: corner %.0f, inside %.0f\n", corner, inner);
        CHECK(std::fabs(corner - inner) < 0.15f * inner);
        // Detail on a noise-free copy of the best frame's sharpness, as a ceiling.
        const double dStack = Detail(r.stack, r.sw, r.sh), dBest = Detail(rgb, sw, sh);
        std::printf("  detail (incl. noise): best %.0f, stack %.0f\n", dBest, dStack);
        CHECK(dStack > 0.4 * dBest);

        // Output: FITS, CSV, report.
        const auto fits = quickstack::Fits(r, 25);
        const std::string head(fits.begin(), fits.begin() + 2880);
        CHECK(fits.size() % 2880 == 0 && head.find("quick-stack best-25%") != std::string::npos);
        CHECK(head.find("NAXIS1  =                  128") != std::string::npos);
        const std::string csv = quickstack::Csv(r);
        CHECK(std::count(csv.begin(), csv.end(), '\n') == 161);
        CHECK(quickstack::Report(r, p, 25).find("disc") != std::string::npos);
        CHECK(quickstack::Preview8(r).size() == r.stack.size());
    }

    // The surface: mono, full frame of texture, correlation only.
    {
        const std::string p = (dir / "moon.ser").string();
        const Truth t = WriteSer(p, 80, true, 0, 192, 144);
        quickstack::Options o; o.percent = 30;
        const auto r = quickstack::Run(p, o);
        CHECK(r.ok && r.surface);
        CHECK(r.sw == 192 && r.sh == 144);
        double rms = 0; int n = 0;
        const double bx = t.cx[(size_t)r.bestIndex], by = t.cy[(size_t)r.bestIndex];
        for (size_t i = 0; i < r.rows.size(); ++i) {
            if (!r.rows[i].used) continue;
            const double d = std::hypot(r.rows[i].dx - (bx - t.cx[i]), r.rows[i].dy - (by - t.cy[i]));
            rms += d * d; ++n;
        }
        rms = std::sqrt(rms / (std::max)(1, n));
        std::printf("  surface: %d stacked, registration rms %.3f px\n", r.used, rms);
        CHECK(n >= 20 && rms < 0.08);
    }

    // The dark hook: a fixed hot-pixel pattern is removed when the caller
    // subtracts it, and the report says so.
    {
        const int w = 256, h = 192;
        std::vector<uint16_t> hot((size_t)w * h, 0);
        std::mt19937 rng(9);
        for (int k = 0; k < 300; ++k) hot[(size_t)(rng() % (w * h))] = 40000;
        const std::string p = (dir / "hot.ser").string();
        WriteSer(p, 60, false, 8, w, h, &hot);
        quickstack::Options o;
        const auto plain = quickstack::Run(p, o);
        o.calibrate = [&](const uint8_t* raw, uint8_t* out, const ser::Info& in) {
            const uint16_t* s = reinterpret_cast<const uint16_t*>(raw);
            uint16_t* d = reinterpret_cast<uint16_t*>(out);
            for (size_t i = 0; i < (size_t)in.width * in.height; ++i) d[i] = (uint16_t)(s[i] > hot[i] ? s[i] - hot[i] : 0);
            return true;
        };
        const auto dark = quickstack::Run(p, o);
        CHECK(plain.ok && dark.ok && dark.calibrated && !plain.calibrated);
        // The brightest sky value (outside the disc, which itself saturates).
        auto skyMax = [](const quickstack::Result& r) {
            float m = 0;
            for (int y = 0; y < r.sh; ++y)
                for (int x = 0; x < r.sw; ++x)
                    if (std::hypot(x - r.sw / 2.0, y - r.sh / 2.0) > 35.0)
                        for (int c = 0; c < 3; ++c) m = (std::max)(m, r.stack[((size_t)y * r.sw + x) * 3 + c]);
            return m;
        };
        const float mPlain = skyMax(plain), mDark = skyMax(dark);
        std::printf("  hot pixels: brightest sky value %.0f without the dark, %.0f with\n", mPlain, mDark);
        CHECK(mDark < mPlain * 0.5f);
        CHECK(quickstack::Report(dark, p, 25).find("dark applied") != std::string::npos);
    }

    // Stop, and an unreadable file.
    {
        quickstack::Options o; int calls = 0;
        o.stop = [&] { return ++calls > 10; };
        const auto r = quickstack::Run((dir / "jupiter.ser").string(), o);
        CHECK(!r.ok && r.error == "stopped");
        CHECK(!quickstack::Run((dir / "missing.ser").string()).ok);
    }

    // The background job: progress rises, the result and the saved FITS
    // come back once, and a stop ends it early.
    {
        quickstack::Job job;
        quickstack::Options o; o.percent = 30;
        job.Start((dir / "jupiter.ser").string(), o);
        int maxPct = 0;
        quickstack::Result res; std::string saved;
        bool got = false;
        for (int i = 0; i < 600 && !got; ++i) {
            maxPct = (std::max)(maxPct, job.Percent());
            got = job.TakeFinished(res, saved);
            if (!got) std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        CHECK(got && res.ok && res.used >= 40);
        CHECK(saved.find("jupiter_quickstack30.fits") != std::string::npos && fs::exists(saved));
        CHECK(maxPct > 0 && !job.Running());
        CHECK(!job.TakeFinished(res, saved));   // once only
        job.Start((dir / "jupiter.ser").string(), o);
        job.Stop();
        quickstack::Result r2; std::string s2;
        if (job.TakeFinished(r2, s2)) CHECK(!r2.ok || r2.used > 0);   // stopped, or done first
        CHECK(!job.Running());
    }

    // The tool writes the FITS, the CSV and a preview beside the file.
    {
        tools::ToolOut out;
        CHECK(tools::RunQuickStack({(dir / "jupiter.ser").string(), "--percent", "20"}, out) == 0);
        CHECK(fs::exists(dir / "jupiter_quickstack20.fits") && fs::exists(dir / "jupiter_quickstack20.csv"));
        CHECK(fs::exists(dir / "jupiter_quickstack20.ppm"));
        CHECK(out.text.find("frames stacked") != std::string::npos);
        tools::ToolOut bad;
        CHECK(tools::RunQuickStack({}, bad) == 2);
    }

    fs::remove_all(dir);
    std::printf(g_fail ? "\n%d FAILED\n" : "\nall passed\n", g_fail);
    return g_fail ? 1 : 0;
}
