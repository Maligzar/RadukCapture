// Phase 183.0: a recording through the live stacker (core/StackReplay.h).
//
// A synthetic Jupiter: a banded disc that wanders by seeing-sized jumps,
// with noise on every frame and a blur that changes from frame to frame,
// written as an 8-bit RGGB SER and a 16-bit one.
#include "core/StackReplay.h"
#include "core/ToolRunner.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <random>
#include <string>
#include <vector>

using namespace raduk::core;
static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { std::printf("  FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)

template <class T> static void Put(std::vector<uint8_t>& b, size_t at, T v) { memcpy(b.data() + at, &v, sizeof(T)); }

// Sharpness 0..1 per frame: 1 is crisp, 0 is smeared bands.
static double Sharp(int i) { return 0.5 + 0.5 * std::sin(i * 0.37) * std::sin(i * 0.11 + 1.0); }

static void WriteSer(const std::string& path, int frames, int depth, int colorId,
                     int w = 256, int h = 192, bool wander = true) {
    std::vector<uint8_t> b(178, 0);
    memcpy(b.data(), "LUCAM-RECORDER", 14);
    Put<int32_t>(b, 18, colorId);
    Put<int32_t>(b, 22, 0);          // little-endian samples
    Put<int32_t>(b, 26, w);
    Put<int32_t>(b, 30, h);
    Put<int32_t>(b, 34, depth);
    Put<int32_t>(b, 38, frames);
    std::mt19937 rng(7);
    std::normal_distribution<double> noise(0.0, 6.0), jit(0.0, 3.0);
    const int bps = depth > 8 ? 2 : 1;
    for (int i = 0; i < frames; ++i) {
        const double cx = w / 2.0 + (wander ? jit(rng) : 0.0) + i * 0.02;
        const double cy = h / 2.0 + (wander ? jit(rng) : 0.0);
        const double s = Sharp(i);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                const double dx = x - cx, dy = y - cy, r = std::sqrt(dx * dx + dy * dy);
                double v = 12.0;
                if (r < 50.0) {
                    // Bands whose contrast is the frame's sharpness.
                    v = 150.0 + 60.0 * s * std::sin(dy * 0.45) + 25.0 * s * std::sin(dx * 0.8 + dy * 0.2);
                    if (r > 46.0) v *= (50.0 - r) / 4.0;   // soft limb
                }
                v = std::clamp(v + noise(rng), 0.0, 255.0);
                const size_t at = b.size();
                if (bps == 1) b.push_back((uint8_t)v);
                else {
                    const uint16_t v16 = (uint16_t)(v * 256.0);   // left-aligned 16-bit
                    b.resize(at + 2); memcpy(b.data() + at, &v16, 2);
                }
            }
    }
    FILE* f = fopen(path.c_str(), "wb");
    fwrite(b.data(), 1, b.size(), f);
    fclose(f);
}

int main() {
    std::printf("\n=== 183.0 stack replay ===\n");

    // The shifted copy follows the preview's rule: dst(x,y) = src(x-dx, y-dy).
    {
        const int w = 8, h = 6;
        std::vector<uint8_t> src((size_t)w * h * 3), dst(src.size());
        for (size_t i = 0; i < src.size(); ++i) src[i] = (uint8_t)(i % 251 + 1);
        stackreplay::ShiftCopy(dst.data(), src.data(), w, h, 2, -2);
        CHECK(dst[((size_t)0 * w + 0) * 3] == 0);                         // shifted-in margin
        CHECK(dst[((size_t)1 * w + 3) * 3] == src[((size_t)3 * w + 1) * 3]);
        CHECK(dst[((size_t)(h - 1) * w + 4) * 3] == 0);                   // bottom rows came from below the frame
    }

    // The debayer reads the pattern from the header: a GRBG frame whose red
    // sites are 200 and everything else 20 comes out red.
    {
        ser::Info in; in.colorId = ser::BAYER_GRBG; in.width = 4; in.height = 2; in.depth = 8;
        std::vector<uint8_t> raw = {20, 200, 20, 200,  20, 20, 20, 20};
        std::vector<uint8_t> rgb;
        stackreplay::ToPreviewRgb(raw.data(), in, rgb);
        CHECK(rgb[0] == 200 && rgb[1] == 20 && rgb[2] == 20);
        CHECK(rgb[(1 * 4 + 1) * 3] == 200);                               // all four pixels of the block
    }

    // A recording: the live replay admits about the top 15% once it has
    // learned, the stacks beat a typical frame, and the global stack,
    // which ranks the whole run, is not worse than the live one.
    const std::string ser8 = "stack_replay_test8.ser";
    WriteSer(ser8, 300, 8, ser::BAYER_RGGB);
    stackreplay::Options opt;
    const auto r = stackreplay::Run(ser8, opt);
    std::printf("%s", stackreplay::Report(r, ser8, opt).c_str());
    CHECK(r.ok);
    CHECK(r.frames == 300 && r.scored == 300);
    CHECK(r.rows.size() == 300);
    const double rate = (double)r.admitted / (double)r.scored;
    CHECK(rate > 0.10 && rate < 0.35);                                    // 32 cold-start frames, then ~15%
    CHECK(r.bestSingle > r.medianSingle);
    CHECK(r.livePeak > r.medianSingle);
    CHECK(r.global > r.medianSingle);
    CHECK(r.globalCount == 45);                                           // 15% of 300
    CHECK(r.thrFirstHalf > 0.0f && r.thrSecondHalf > 0.0f);
    // The best frame is one the synthetic made crisp.
    CHECK(Sharp((int)r.bestIndex) > 0.8);

    // Registration matters: the same frames stacked without shifts score
    // lower than the registered global stack.
    {
        ser::Reader rd; rd.Open(ser8);
        const auto& in = rd.GetInfo();
        std::vector<const stackreplay::FrameRow*> c;
        for (const auto& x : r.rows) c.push_back(&x);
        std::sort(c.begin(), c.end(), [](auto a, auto b) { return a->score > b->score; });
        const size_t n3 = (size_t)in.width * in.height * 3;
        std::vector<uint32_t> acc(n3, 0);
        std::vector<uint8_t> raw, rgb, plain(n3);
        for (int k = 0; k < 45; ++k) {
            rd.ReadFrame(c[(size_t)k]->index, raw);
            stackreplay::ToPreviewRgb(raw.data(), in, rgb);
            for (size_t q = 0; q < n3; ++q) acc[q] += rgb[q];
        }
        for (size_t q = 0; q < n3; ++q) plain[q] = (uint8_t)(acc[q] / 45);
        const auto& best = r.rows[(size_t)r.bestIndex];
        const float unaligned = QuickLookStacker::ScoreWindow(plain.data(), in.width, in.height,
                                                              (int)best.cx, (int)best.cy);
        std::printf("  registered %.4f against unregistered %.4f\n", r.global, unaligned);
        CHECK(r.global > unaligned);
    }

    // 16-bit left-aligned samples give the same answer as 8-bit.
    {
        const std::string ser16 = "stack_replay_test16.ser";
        WriteSer(ser16, 120, 16, ser::BAYER_RGGB);
        const auto r16 = stackreplay::Run(ser16, opt);
        WriteSer(ser8, 120, 8, ser::BAYER_RGGB);
        const auto r8 = stackreplay::Run(ser8, opt);
        CHECK(r16.ok && r8.ok);
        CHECK(r16.bestIndex == r8.bestIndex);
        CHECK(std::fabs(r16.bestSingle - r8.bestSingle) < 0.02f * r8.bestSingle + 1e-4f);
        std::remove(ser16.c_str());
    }

    // --frames stops early; a missing file says why.
    {
        stackreplay::Options o2; o2.maxFrames = 50;
        const auto r50 = stackreplay::Run(ser8, o2);
        CHECK(r50.ok && r50.frames == 50 && r50.rows.size() == 50);
        const auto bad = stackreplay::Run("no_such_file.ser");
        CHECK(!bad.ok && !bad.error.empty());
    }

    // Through the TOOLS runner: usage, a bad option, a run with no files.
    {
        tools::ToolOut o;
        CHECK(tools::RunStackReplay({}, o) == 2 && o.text.find("usage") != std::string::npos);
        tools::ToolOut o2;
        CHECK(tools::RunStackReplay({ser8, "--depth"}, o2) == 2);
        tools::ToolOut o3;
        CHECK(tools::RunStackReplay({ser8, "--bogus"}, o3) == 2);
        tools::ToolOut o4;
        CHECK(tools::RunStackReplay({ser8, "--no-files", "--depth", "5"}, o4) == 0);
        CHECK(o4.text.find("global best") != std::string::npos);
        tools::ToolOut o5;
        CHECK(tools::RunStackReplay({ser8, "--frames", "40"}, o5) == 0);
        FILE* f = fopen("stack_replay_test8.replay.csv", "rb");
        CHECK(f != nullptr);
        if (f) fclose(f);
        for (const char* p : {"stack_replay_test8.replay.csv", "stack_replay_test8.replay-best-frame.ppm",
                              "stack_replay_test8.replay-live-stack.ppm", "stack_replay_test8.replay-global-stack.ppm"})
            std::remove(p);
    }
    std::remove(ser8.c_str());

    std::printf(g_fail ? "\n%d FAILED\n" : "\nall passed\n", g_fail);
    return g_fail ? 1 : 0;
}
