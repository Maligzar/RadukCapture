// ============================================================
//  Phase 224.0 (architecture plan A0.3): the capture thread's budget
//
//  Contract CE-1 (docs/ARCHITECTURE-PLAN.md section 3): the capture thread
//  never waits. Every frame it calls the frame sink, and the sink runs
//  five consumers before the thread can ask the camera for the next one:
//  the recording, the frame counter, the retro ring, the satellite tap and
//  ROI following (src/main.cpp, capture.SetFrameSink). Nothing measured
//  what that costs on a full-sensor frame. This does, with every consumer
//  switched on, which is more than any night asks at once:
//
//    1. The sink here is the one in main.cpp: the test reads main.cpp and
//       fails when the lambda calls anything it does not, so a sixth
//       consumer cannot arrive without being measured here.
//    2. 3840x2160 RAW8 and RAW16 (the ASI678MC's full sensor), a recording
//       taking every frame into its write buffer: each frame's time
//       through the whole sink, and each consumer's, the worst recorded.
//    3. The same with no recording, over more frames: the others alone.
//    4. The gate: the 99th percentile under one frame interval at the
//       fastest rate the sensor gives in that format (RAW8 about 47 fps,
//       docs/Phase146-Plan-Real-Camera-Throughput.md; RAW16 half that, the
//       same bytes a second), and the worst under four intervals (the
//       camera's own buffer holds more than that). The worst is printed
//       either way: it is the figure the plan asked to record.
//
//  RetroRing::Commit, which copied the whole ring under the lock the
//  capture thread takes, is gone (A0.3); tests/retro_ring.cpp covers
//  Freeze, which hands a writer a view instead.
// ============================================================

#include "core/CaptureManager.h"
#include "core/FrameSlot.h"
#include "core/RetroRing.h"
#include "core/RoiFollower.h"
#include "core/SatImageLock.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>
#include <string>
#include <vector>

using namespace raduk::core;
using Clock = std::chrono::steady_clock;

static int g_fail = 0;
static void Check(bool ok, const std::string& what, const std::string& detail = "") {
    printf("  [%s] %-62s %s\n", ok ? "PASS" : "FAIL", what.c_str(), detail.c_str());
    if (!ok) g_fail++;
}

// ── 1. The sink, as main.cpp wires it ─────────────────────────

static std::string ReadMain() {
    for (const char* p : { "../src/main.cpp", "src/main.cpp", "../../src/main.cpp", "../../../src/main.cpp" }) {
        std::ifstream f(p, std::ios::binary);
        if (!f) continue;
        std::stringstream ss; ss << f.rdbuf();
        return ss.str();
    }
    return {};
}

// The names called inside the SetFrameSink lambda: an identifier
// directly followed by '('.
static std::set<std::string> CallsInSink(const std::string& src, std::string& body) {
    std::set<std::string> calls;
    const size_t at = src.find("capture.SetFrameSink(");
    if (at == std::string::npos) return calls;
    const size_t open = src.find('{', at);
    if (open == std::string::npos) return calls;
    int depth = 0;
    size_t end = open;
    for (; end < src.size(); ++end) {
        if (src[end] == '{') ++depth;
        else if (src[end] == '}' && --depth == 0) break;
    }
    body = src.substr(open, end - open + 1);
    for (size_t i = 0; i < body.size(); ++i) {
        if (body[i] != '(') continue;
        size_t j = i;
        while (j > 0 && (std::isalnum((unsigned char)body[j - 1]) || body[j - 1] == '_')) --j;
        if (j < i) calls.insert(body.substr(j, i - j));
    }
    return calls;
}

struct Consumers {
    CaptureManager        capturer;
    RetroRing             retro;
    std::atomic<bool>     retroOn{true};
    std::atomic<uint64_t> framesSeen{0};
    SatFrameTap           satTap;
    RoiFollowLink         roiFollow;
};

struct Times { std::vector<double> sink, rec, retro, sat, roi; };

static double Ms(Clock::time_point a, Clock::time_point b) {
    return std::chrono::duration<double, std::milli>(b - a).count();
}

// main.cpp's lambda, line for line, with a clock between the consumers.
static void RunSink(Consumers& c, const FrameSlot* slot, Times& t) {
    const auto t0 = Clock::now();
    c.capturer.SubmitFromCaptureThread(slot);
    const auto t1 = Clock::now();
    c.framesSeen.fetch_add(1, std::memory_order_relaxed);
    if (c.retroOn.load(std::memory_order_relaxed))
        c.retro.Push(slot->data, slot->dataSize, slot->timestamp * 1e-6);
    const auto t2 = Clock::now();
    c.satTap.OnFrame(slot->data, (int)slot->width, (int)slot->height, (int)slot->bitDepth);
    const auto t3 = Clock::now();
    c.roiFollow.OnFrame(slot->data, (int)slot->width, (int)slot->height, (int)slot->bitDepth);
    const auto t4 = Clock::now();
    t.sink.push_back(Ms(t0, t4));
    t.rec.push_back(Ms(t0, t1));
    t.retro.push_back(Ms(t1, t2));
    t.sat.push_back(Ms(t2, t3));
    t.roi.push_back(Ms(t3, t4));
}

static double Pct(std::vector<double> v, double p) {
    if (v.empty()) return 0.0;
    std::sort(v.begin(), v.end());
    const size_t i = (size_t)std::min<double>((double)v.size() - 1, p * (v.size() - 1) + 0.5);
    return v[i];
}
static double Worst(const std::vector<double>& v) { return v.empty() ? 0.0 : *std::max_element(v.begin(), v.end()); }

// A planet on a dark sky: a disc a fifth of the height across, with a
// little texture so nothing is uniform.
static void FillFrame(std::vector<uint8_t>& px, int w, int h, int bits, int shift) {
    const int cx = w / 2 + shift, cy = h / 2, r = h / 10;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const int dx = x - cx, dy = y - cy;
            const bool disc = dx * dx + dy * dy <= r * r;
            const int v8 = disc ? 180 + ((x ^ y) & 15) : 8 + ((x * 7 + y) & 3);
            if (bits == 8) px[(size_t)y * w + x] = (uint8_t)v8;
            else {
                const uint16_t v16 = (uint16_t)(v8 << 8);
                std::memcpy(&px[((size_t)y * w + x) * 2], &v16, 2);
            }
        }
}

static const int W = 3840, H = 2160;

struct Result { double p99 = 0, worst = 0, median = 0; };

static Result Measure(int bits, bool recording, int frames, const std::string& dir, double intervalMs) {
    const size_t bytes = (size_t)W * H * (bits / 8);
    std::vector<uint8_t> a(bytes), b(bytes);
    FillFrame(a, W, H, bits, 0);
    FillFrame(b, W, H, bits, 12);   // the planet a little to one side, for ROI following

    Consumers c;
    c.roiFollow.SetMover([](int, int) { return true; });
    // At the ASI678MC's own full sensor the window cannot move and ROI
    // following stays off; it is armed here against a larger sensor so its
    // centroid is in the measured time.
    c.roiFollow.Arm(400, 300, W, H, W + 800, H + 600);
    c.satTap.Arm(true);
    const size_t ringFrames = 16;   // full, and overwriting, for most of the run
    if (!c.retro.Configure(ringFrames, bytes)) {
        Check(false, "the retro ring could not be allocated", std::to_string(ringFrames * bytes / 1048576) + " MB");
        return {};
    }
    if (recording) {
        CaptureConfig cfg;
        cfg.outputDir = dir;
        cfg.filePrefix = bits == 8 ? "sink_raw8" : "sink_raw16";
        cfg.limitType = LimitType::Frames;
        cfg.limitFrames = (uint32_t)frames + 1;
        cfg.writeBufferCap = frames + 2;   // every frame fits: the copy is timed, not a drop
        c.capturer.SetConfig(cfg);
        if (!c.capturer.StartRecording(W, H, bits)) {
            Check(false, std::string("a ") + (bits == 8 ? "RAW8" : "RAW16") + " recording starts");
            return {};
        }
    }

    FrameSlot slot{};
    slot.width = W; slot.height = H; slot.bitDepth = (uint8_t)bits;
    slot.dataSize = bytes; slot.bufferCapacity = bytes;
    Times t;
    const auto start = Clock::now();
    for (int i = 0; i < frames; ++i) {
        slot.data = (i & 1) ? b.data() : a.data();
        slot.timestamp = (uint64_t)(i * intervalMs * 1000.0);
        slot.frameNumber = (uint64_t)i;
        RunSink(c, &slot, t);
        // The satellite tap looks ten times a second; let its period pass
        // now and then, so the measured frames include the ones it reads.
        if (i % 8 == 7) while (Ms(start, Clock::now()) < (i + 1) * intervalMs) {}
    }
    uint32_t dropped = 0;
    if (recording) {
        dropped = c.capturer.FramesDropped();
        c.capturer.StopRecording();
        c.capturer.WaitForFlush();
    }

    Result r{ Pct(t.sink, 0.99), Worst(t.sink), Pct(t.sink, 0.5) };
    printf("    %s, %s, %d frames: sink median %.2f ms, p99 %.2f, worst %.2f\n",
           bits == 8 ? "RAW8" : "RAW16", recording ? "recording" : "not recording", frames, r.median, r.p99, r.worst);
    printf("      worst of each: recording %.2f ms, retro ring %.2f, satellite tap %.2f, ROI follow %.2f\n",
           Worst(t.rec), Worst(t.retro), Worst(t.sat), Worst(t.roi));
    if (recording) Check(dropped == 0, std::string(bits == 8 ? "RAW8" : "RAW16") + ": every frame went into the write buffer",
                         std::to_string(dropped) + " dropped");
    Check(c.framesSeen.load() == (uint64_t)frames, "the frame counter counted every frame");
    Check(c.roiFollow.Armed() || c.roiFollow.GaveUp(), "ROI following ran on the frames", c.roiFollow.Armed() ? "armed" : "gave up");
    Check(c.retro.Count() == std::min<size_t>(ringFrames, (size_t)frames), "the retro ring took every frame",
          std::to_string(c.retro.Count()) + " held, " + std::to_string(c.retro.SizeResets()) + " size resets");
    return r;
}

int main() {
    printf("The capture thread's budget (phase 224.0, plan A0.3)\n");

    // 1.
    {
        const std::string src = ReadMain();
        Check(!src.empty(), "src/main.cpp found");
        std::string body;
        const auto calls = CallsInSink(src, body);
        const std::set<std::string> known = { "SubmitFromCaptureThread", "fetch_add", "load", "Push", "OnFrame" };
        std::string extra;
        for (const auto& c : calls) if (!known.count(c)) extra += c + " ";
        Check(!body.empty() && extra.empty(), "main.cpp's sink calls nothing this test does not run",
              extra.empty() ? "" : "update this test for: " + extra);
        bool all = true;
        for (const char* need : { "capturer.SubmitFromCaptureThread", "g_rigFramesSeen.fetch_add", "g_retro.Push",
                                  "satTap.OnFrame", "roiFollow.OnFrame" })
            all = all && body.find(need) != std::string::npos;
        Check(all, "and runs all five consumers measured here");
    }

    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() / "raduk_frame_sink_budget";
    std::error_code ec;
    fs::create_directories(dir, ec);

    // 2 and 3. RAW8 at about 47 fps; RAW16 at half that.
    const double i8 = 1000.0 / 47.0, i16 = 2000.0 / 47.0;
    const Result r8 = Measure(8, true, 32, dir.string(), i8);
    const Result r16 = Measure(16, true, 24, dir.string(), i16);
    const Result n8 = Measure(8, false, 96, dir.string(), i8);
    const Result n16 = Measure(16, false, 64, dir.string(), i16);

    // 4.
    char b[160];
    std::snprintf(b, sizeof(b), "p99 %.2f ms, worst %.2f ms, interval %.1f ms", r8.p99, r8.worst, i8);
    Check(r8.p99 < i8 && r8.worst < 4 * i8, "RAW8 recording: inside one frame at 47 fps", b);
    std::snprintf(b, sizeof(b), "p99 %.2f ms, worst %.2f ms, interval %.1f ms", r16.p99, r16.worst, i16);
    Check(r16.p99 < i16 && r16.worst < 4 * i16, "RAW16 recording: inside one frame at 23.5 fps", b);
    std::snprintf(b, sizeof(b), "p99 %.2f ms, worst %.2f ms", n8.p99, n8.worst);
    Check(n8.p99 < i8 && n8.worst < 4 * i8, "RAW8 not recording: inside one frame", b);
    std::snprintf(b, sizeof(b), "p99 %.2f ms, worst %.2f ms", n16.p99, n16.worst);
    Check(n16.p99 < i16 && n16.worst < 4 * i16, "RAW16 not recording: inside one frame", b);

    fs::remove_all(dir, ec);   // only this test's own folder and SERs

    if (g_fail) { printf("frame_sink_budget: %d FAILED\n", g_fail); return 1; }
    printf("frame_sink_budget: all passed\n");
    return 0;
}
