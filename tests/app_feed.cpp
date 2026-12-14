// ============================================================
//  Phase 153.0: the core's autofocus feeds, and its seams
//  (src/app/AutofocusFeed.h, Clock.h, UiSink.h)
//
//    1. The fine pass's edge region: the surface, or sized from the disc.
//    2. Fast scores: only while the routine wants them, only from raw
//       Bayer frames, at most every 33 ms on the core's clock; the region
//       chosen once a run, logged once, and forgotten when the run ends.
//    3. Sharpness: only fresh, valid, measured analyses, only while
//       autofocus runs.
//    4. The recording sink and the manual clock.
//    5. 2026-12-12, star focus: on a star the fine pass scores 1000/HFD
//       in an aperture fixed for the run; sharper scores higher; the
//       choice is held for the run; a frame-filling target stays on the
//       edge metric.
// ============================================================

#include "app/AutofocusFeed.h"

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

using namespace raduk::app;

static int g_fail = 0;
static void Check(bool ok, const std::string& what, const std::string& detail = "") {
    printf("  [%s] %-62s %s\n", ok ? "PASS" : "FAIL", what.c_str(), detail.c_str());
    if (!ok) g_fail++;
}

struct FakeRoutine {
    bool running = true, wantsFast = true, fineOnly = false;
    int fast = 0, sharp = 0;
    float lastSharp = 0; bool lastValid = false; int lastPeak = -1;
    bool IsRunning() const { return running; }
    bool WantsFastScores() const { return wantsFast; }
    bool FineOnly() const { return fineOnly; }
    float regionHfd = 0.0f;
    float FineRegionHfdPx() const { return regionHfd; }   // phase 161.5b
    float lastFast = 0.0f;
    void SubmitFastScore(float s, uint64_t t = 0, int = -1) { ++fast; lastFast = s; lastFastTime = t; }
    uint64_t lastFastTime = 0, lastSharpTime = 0;
    void SubmitSharpness(float s, bool v, int p, uint64_t t = 0) { ++sharp; lastSharp = s; lastValid = v; lastPeak = p; lastSharpTime = t; }
};

// A bright disc with soft edges on a dark sky, 8-bit, so the edge metric
// has something to measure.
static std::vector<uint8_t> Disc(int w, int h, float cx, float cy, float r) {
    std::vector<uint8_t> b((size_t)w * h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const float d = std::sqrt((x - cx) * (x - cx) + (y - cy) * (y - cy));
            const float v = d < r - 3 ? 200.0f : d > r + 3 ? 10.0f : 10.0f + 190.0f * (r + 3 - d) / 6.0f;
            b[(size_t)y * w + x] = (uint8_t)(v + ((x * 7 + y * 13) % 5));
        }
    return b;
}

// A Gaussian star of width sigma on a sky of 10, 8-bit.
static std::vector<uint8_t> Star(int w, int h, float cx, float cy, float sigma, float peak) {
    std::vector<uint8_t> b((size_t)w * h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const float d2 = (x - cx) * (x - cx) + (y - cy) * (y - cy);
            const float v = 10.0f + peak * std::exp(-d2 / (2.0f * sigma * sigma)) + (float)((x * 7 + y * 13) % 3);
            b[(size_t)y * w + x] = (uint8_t)(v > 255.0f ? 255.0f : v);
        }
    return b;
}

int main() {
    printf("The core's autofocus feeds (phase 153.0)\n");

    Check(AutofocusFeed::EdgeRegionHalf(true, 50.0f) == 128, "a filled frame: the surface, 128 px");
    Check(AutofocusFeed::EdgeRegionHalf(false, 0.0f) == 48, "a tiny disc: at least 48 px");
    Check(AutofocusFeed::EdgeRegionHalf(false, 1000.0f) == 200, "a huge disc: at most 200 px");
    Check(AutofocusFeed::EdgeRegionHalf(false, 60.0f) == (int)(60.0f / 1.41421356f * 1.3f) + 24,
          "in between: 1.3 x the radius, plus 24");

    const int W = 400, H = 300;
    auto img = Disc(W, H, 200, 150, 60);
    FrameView f; f.data = img.data(); f.width = W; f.height = H; f.bitDepth = 8; f.bayerRaw = true;
    AnalysisView a; a.valid = true; a.centroidValid = true; a.centroidX = 200; a.centroidY = 150;
    a.focusHfdPx = 85.0f; a.centroidBgDN = 10.0f;

    {
        FakeRoutine af; AutofocusFeed feed; ManualClock clk; RecordingUiSink ui;
        feed.FastScore(af, f, a, clk, &ui);
        Check(af.fast == 1, "the first frame of a fine pass is scored");
        feed.FastScore(af, f, a, clk, &ui);
        clk.Advance(0.020);
        feed.FastScore(af, f, a, clk, &ui);
        Check(af.fast == 1, "not again within 33 ms of the core's clock");
        clk.Advance(0.020);
        feed.FastScore(af, f, a, clk, &ui);
        Check(af.fast == 2, "again once 33 ms have passed");
        Check(ui.Count() == 1 && ui.Saw("fine pass region"), "the region is logged once a run",
              std::to_string(ui.Count()) + " lines");
        const int half = feed.EdgeHalf();
        a.focusHfdPx = 10.0f;
        clk.Advance(0.05); feed.FastScore(af, f, a, clk, &ui);
        Check(feed.EdgeHalf() == half, "the region stays fixed for the run");
        af.running = false;
        feed.FastScore(af, f, a, clk, &ui);
        Check(feed.EdgeHalf() == -1, "and is forgotten when the run ends");
        a.focusHfdPx = 85.0f;
    }
    {
        // 2026-12-14: a camera slower than the 33 ms tick (20 fps full
        // frame): the newest frame is scored once, not again on the next tick.
        FakeRoutine af; AutofocusFeed feed; ManualClock clk;
        FrameView slow = f; slow.timeUs = 1000000;
        feed.FastScore(af, slow, a, clk, nullptr);
        clk.Advance(0.034); feed.FastScore(af, slow, a, clk, nullptr);
        Check(af.fast == 1, "a frame already scored is not scored again on the next tick");
        slow.timeUs += 50000;
        feed.FastScore(af, slow, a, clk, nullptr);
        Check(af.fast == 2 && af.lastFastTime == 1050000, "the next frame is, as soon as it comes");
        clk.Advance(0.010); slow.timeUs += 50000; feed.FastScore(af, slow, a, clk, nullptr);
        Check(af.fast == 2, "and the 33 ms tick still holds between new frames");
    }
    {
        FakeRoutine af; AutofocusFeed feed; ManualClock clk;
        af.wantsFast = false; feed.FastScore(af, f, a, clk, nullptr);
        Check(af.fast == 0, "nothing while the routine does not want fast scores");
        af.wantsFast = true; FrameView rgb = f; rgb.bayerRaw = false;
        clk.Advance(1); feed.FastScore(af, rgb, a, clk, nullptr);
        Check(af.fast == 0, "nothing from a frame that is not raw Bayer");
        FrameView none = f; none.data = nullptr;
        clk.Advance(1); feed.FastScore(af, none, a, clk, nullptr);
        Check(af.fast == 0, "nothing without a frame");
        af.fineOnly = true; clk.Advance(1); feed.FastScore(af, f, a, clk, nullptr);
        Check(feed.EdgeHalf() == 128, "the Moon path scores the surface");
    }
    {
        FakeRoutine af;
        AnalysisView s = a; s.focusValid = true; s.focusScore = 12.5f; s.centroidPeak = 180;
        AutofocusFeed::Sharpness(af, s, false);
        Check(af.sharp == 0, "a stale analysis is not fed");
        AutofocusFeed::Sharpness(af, s, true);
        Check(af.sharp == 1 && af.lastSharp == 12.5f && af.lastValid && af.lastPeak == 180,
              "a fresh, measured one is fed with its centroid and peak");
        s.focusValid = false; AutofocusFeed::Sharpness(af, s, true);
        Check(af.sharp == 1, "not when the HFD was not measured");
        s.focusValid = true; af.running = false; AutofocusFeed::Sharpness(af, s, true);
        Check(af.sharp == 1, "not when autofocus is not running");
    }
    {
        ManualClock c(5.0); c.Advance(2.5);
        Check(c.Now() == 7.5, "the manual clock moves only when told");
        SteadyClock s; const double t0 = s.Now();
        Check(s.Now() >= t0, "the steady clock does not go back");
        RecordingUiSink ui; ui.Status("autofocus", "Sweeping"); ui.Toast(ToastLevel::Warn, "fade");
        const auto e = ui.Entries();
        Check(e.size() == 2 && e[0].kind == "status" && e[0].area == "autofocus" && e[1].area == "warn",
              "the recording sink keeps what would have been shown");
    }

    // Phase 161.5b: the fine pass's region is sized from the target in
    // focus, and never falls to its floor for want of a size.
    {
        FakeRoutine af; AutofocusFeed feed; ManualClock clk; RecordingUiSink ui;
        AnalysisView blurred = a; blurred.focusHfdPx = 140.0f;   // the live frame: out of focus
        af.regionHfd = 85.0f;                                    // the coarse sweep's best point
        feed.FastScore(af, f, blurred, clk, &ui);
        Check(feed.EdgeHalf() == AutofocusFeed::EdgeRegionHalf(false, 85.0f) && af.fast == 1,
              "the region comes from the routine's in-focus size, not the live frame's",
              std::to_string(feed.EdgeHalf()) + " px");
    }
    {
        FakeRoutine af; AutofocusFeed feed; ManualClock clk; RecordingUiSink ui;
        AnalysisView none = a; none.focusHfdPx = 0.0f;           // nothing measured
        feed.FastScore(af, f, none, clk, &ui);
        clk.Advance(0.05); feed.FastScore(af, f, none, clk, &ui);
        Check(af.fast == 0 && feed.EdgeHalf() == -1, "no size known: no score is sent and no region is fixed");
        Check(ui.Count() == 1 && ui.Saw("waiting for the target's size"), "and it says so, once",
              std::to_string(ui.Count()) + " lines");
        clk.Advance(0.05); feed.FastScore(af, f, a, clk, &ui);
        Check(af.fast == 1 && feed.EdgeHalf() == AutofocusFeed::EdgeRegionHalf(false, 85.0f),
              "when a size arrives the region is fixed from it and scoring begins");
        AnalysisView invalid = a; invalid.valid = false;
        FakeRoutine af2; AutofocusFeed feed2;
        feed2.FastScore(af2, f, invalid, clk, nullptr);
        Check(af2.fast == 0, "an analysis that is not valid gives no size either");
        af2.fineOnly = true; clk.Advance(0.05);
        feed2.FastScore(af2, f, invalid, clk, nullptr);
        Check(af2.fast == 1 && feed2.EdgeHalf() == 128, "a target that fills the frame needs none: the surface");
    }
    {
        FakeRoutine af; AutofocusFeed feed; ManualClock clk; RecordingUiSink ui;
        Check(feed.Channel() == raduk::core::EdgeChannel::Luminance, "the channel is luminance unless set");
        feed.SetChannel(raduk::core::EdgeChannel::GreenOffDiagonal);
        feed.FastScore(af, f, a, clk, &ui);
        Check(af.fast == 1 && ui.Saw("green sites only"), "set to green, the region's log line says so");
    }

    {
        // 5. Star focus.
        Check(AutofocusFeed::StarApertureRadius(3.0f, 640, 480) == 32, "a tight star: the aperture is at least 32 px");
        Check(AutofocusFeed::StarApertureRadius(10.0f, 640, 480) == 60, "six in-focus diameters");
        Check(AutofocusFeed::StarApertureRadius(100.0f, 640, 480) == 200, "at most 200 px");
        Check(AutofocusFeed::StarApertureRadius(100.0f, 200, 160) == 72, "and at most 45% of the shorter side");

        const int SW = 320, SH = 240;
        auto sharp = Star(SW, SH, 160, 120, 2.0f, 180.0f);
        auto soft  = Star(SW, SH, 160, 120, 5.0f, 60.0f);
        FrameView fs; fs.data = sharp.data(); fs.width = SW; fs.height = SH; fs.bitDepth = 8; fs.bayerRaw = true;
        FrameView fb = fs; fb.data = soft.data();
        AnalysisView sa; sa.valid = true; sa.centroidValid = true; sa.centroidX = 160; sa.centroidY = 120;
        sa.focusHfdPx = 6.0f; sa.centroidBgDN = 10.0f;

        FakeRoutine af; af.regionHfd = 6.0f; AutofocusFeed feed; ManualClock clk; RecordingUiSink ui;
        feed.SetStarTarget(true);
        feed.FastScore(af, fs, sa, clk, &ui);
        Check(af.fast == 1 && feed.StarRun(), "a star target: the fine pass scores the star");
        Check(feed.EdgeHalf() == AutofocusFeed::StarApertureRadius(6.0f, SW, SH),
              "in an aperture sized from the focus HFD", std::to_string(feed.EdgeHalf()) + " px");
        Check(ui.Saw("fine pass on a star"), "and the log says so");
        const float sharpScore = af.lastFast;
        // 1000 / HFD: a Gaussian's HFD is 2.3548 sigma, so sigma 2 is about 4.7 px.
        Check(sharpScore > 1000.0f / 6.0f && sharpScore < 1000.0f / 3.5f, "the score is 1000 / HFD",
              std::to_string(sharpScore));
        clk.Advance(0.05); feed.FastScore(af, fb, sa, clk, &ui);
        Check(af.fast == 2 && af.lastFast < sharpScore * 0.6f, "a blurred star scores well below a sharp one",
              std::to_string(af.lastFast) + " vs " + std::to_string(sharpScore));
        feed.SetStarTarget(false);
        clk.Advance(0.05); feed.FastScore(af, fs, sa, clk, &ui);
        Check(feed.StarRun() && std::fabs(af.lastFast - sharpScore) < 1e-3f,
              "the choice holds for the run though the target changes mid-run");
        af.running = false; feed.FastScore(af, fs, sa, clk, &ui);
        af.running = true; clk.Advance(0.05); feed.FastScore(af, fs, sa, clk, &ui);
        Check(!feed.StarRun(), "the next run, not a star: back on the edge metric");

        FakeRoutine af2; af2.fineOnly = true; AutofocusFeed feed2; feed2.SetStarTarget(true);
        feed2.FastScore(af2, f, a, clk, nullptr);
        Check(!feed2.StarRun() && feed2.EdgeHalf() == 128, "a star profile on a frame-filling target: the edge metric");

        FakeRoutine af3; AutofocusFeed feed3; feed3.SetStarTarget(true);
        AnalysisView nosize = sa; nosize.focusHfdPx = 0.0f;
        feed3.FastScore(af3, fs, nosize, clk, nullptr);
        Check(af3.fast == 0 && feed3.EdgeHalf() == -1, "a star with no size known: it waits, as for a planet");
    }

    if (g_fail) { printf("app_feed: %d FAILED\n", g_fail); return 1; }
    printf("app_feed: all passed\n");
    return 0;
}
