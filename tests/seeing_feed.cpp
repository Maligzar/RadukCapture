// seeing_feed: phase 188.1. Two split star images are found in a raw
// frame; the feed works out a figure from live samples in both modes,
// starts again after a gap, and waits between figures.
#include "core/SeeingFeed.h"
#include <cmath>
#include <cstdio>
#include <random>

using namespace raduk::core;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

static std::vector<uint8_t> Frame(int w, int h, double x1, double y1, double x2, double y2, double amp2) {
    std::vector<uint8_t> f((size_t)w * h, 12);
    auto spot = [&](double cx, double cy, double a) {
        for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
            const double d2 = (x + 0.5 - cx) * (x + 0.5 - cx) + (y + 0.5 - cy) * (y + 0.5 - cy);
            const double v = f[(size_t)y * w + x] + a * std::exp(-d2 / (2 * 2.5 * 2.5));
            f[(size_t)y * w + x] = (uint8_t)std::min(255.0, v);
        }
    };
    spot(x1, y1, 200);
    spot(x2, y2, amp2);
    return f;
}

int main() {
    // 1. Two images found, to a fraction of a pixel, in either order.
    {
        auto f = Frame(160, 120, 100.3, 60.7, 60.2, 50.1, 180);
        auto s = FindTwoSpots(f.data(), 160, 120, 8);
        std::printf("spots: (%.2f, %.2f) (%.2f, %.2f)\n", s.x1, s.y1, s.x2, s.y2);
        CHECK(s.ok);
        CHECK(std::fabs(s.x1 - 60.2) < 0.3 && std::fabs(s.y1 - 50.1) < 0.3);
        CHECK(std::fabs(s.x2 - 100.3) < 0.3 && std::fabs(s.y2 - 60.7) < 0.3);
        auto one = Frame(160, 120, 100, 60, 100, 60, 0);
        CHECK(!FindTwoSpots(one.data(), 160, 120, 8).ok);
        auto faint = Frame(160, 120, 100, 60, 40, 40, 30);
        CHECK(!FindTwoSpots(faint.data(), 160, 120, 8).ok);
        std::vector<uint8_t> blank(160 * 120, 12);
        CHECK(!FindTwoSpots(blank.data(), 160, 120, 8).ok);
        // 16-bit, and 3 channels.
        std::vector<uint16_t> f16(f.begin(), f.end());
        CHECK(FindTwoSpots(f16.data(), 160, 120, 16).ok);
        std::vector<uint8_t> rgb; for (auto v : f) { rgb.push_back(v); rgb.push_back(v); rgb.push_back(v); }
        CHECK(FindTwoSpots(rgb.data(), 160, 120, 8, 3).ok);
    }
    // 2. Planet mode from live samples: a figure every 5 s, not before.
    {
        SeeingFeed feed;
        SeeingFeed::Config c; c.arcsecPerPx = 0.203; c.apertureMm = 203; c.starTarget = true; c.exposureMs = 3;
        feed.Configure(c);
        std::mt19937 rng(1); std::normal_distribution<double> g(0, 0.42 / 0.203);   // r0 ~10 cm jitter
        double t = 0;
        CHECK(feed.Tick(t));   // first tick evaluates (too few frames)
        CHECK(!feed.Ok());
        int figures = 0;
        for (int i = 0; i < 1500; ++i) {
            t = i / 100.0;
            feed.Push(t, 300 + g(rng), 200 + g(rng));
            if (feed.Tick(t)) ++figures;
        }
        std::printf("planet: %s (%d figures)\n", feed.Text().c_str(), figures);
        CHECK(feed.Ok() && std::fabs(feed.Arcsec() - 1.1) < 0.15 && !feed.Rough());
        CHECK(figures == 2);   // at 5 s and 10 s
        // A gap starts again.
        feed.Push(t + 3.0, 300, 200);
        CHECK(feed.Samples() == 1);
        // Pairs are ignored in planet mode.
        TwoSpots s; s.ok = true;
        feed.PushPair(t + 3.01, s);
        CHECK(feed.Samples() == 1);
    }
    // 3. DIMM mode: pairs with a common shake; centroids ignored.
    {
        SeeingFeed feed;
        SeeingFeed::Config c; c.mode = SeeingMode::DimmMask; c.arcsecPerPx = 0.203; c.holeMm = 50; c.separationMm = 140;
        feed.Configure(c);
        const double lam = 550e-9, r0 = 0.10, Ds = 0.05, d = 0.14;
        const double sl = std::sqrt(2 * lam * lam * (0.179 * std::pow(Ds, -1.0 / 3) - 0.0968 * std::pow(d, -1.0 / 3)) * std::pow(r0, -5.0 / 3)) * 206264.806 / 0.203;
        const double st = std::sqrt(2 * lam * lam * (0.179 * std::pow(Ds, -1.0 / 3) - 0.145 * std::pow(d, -1.0 / 3)) * std::pow(r0, -5.0 / 3)) * 206264.806 / 0.203;
        std::mt19937 rng(2); std::normal_distribution<double> g(0, 1);
        double t = 0;
        for (int i = 0; i < 1100; ++i) {
            t = i / 100.0;
            const double sh = 6 * std::sin(6.283185307179586 * 4 * t);
            TwoSpots s; s.ok = true;
            s.x1 = 100 + sh; s.y1 = 100 + sh;
            s.x2 = 140 + sh + sl * g(rng); s.y2 = 100 + sh + st * g(rng);   // baseline along x
            feed.PushPair(t, s);
            feed.Push(t, 0, 0);
            feed.Tick(t);
        }
        std::printf("dimm: %s\n", feed.Text().c_str());
        CHECK(feed.Ok() && std::fabs(feed.Arcsec() - 1.11) < 0.12);
        // Switching mode starts again.
        c.mode = SeeingMode::PlanetOnly; feed.Configure(c);
        CHECK(feed.Samples() == 0);
    }
    // 4. Phase 188.1b: the exposure passed in marks a figure rough, in
    // either mode, and Due says when a figure is next worked out.
    {
        SeeingFeed feed;
        SeeingFeed::Config c; c.arcsecPerPx = 0.203; c.apertureMm = 203; c.starTarget = true;
        feed.Configure(c);
        std::mt19937 rng(3); std::normal_distribution<double> g(0, 0.42 / 0.203);
        double t = 0;
        CHECK(feed.Due(0.0));
        feed.Tick(0.0);
        CHECK(!feed.Due(4.9) && feed.Due(5.0));
        feed.SetExposureMs(25);   // a long exposure
        for (int i = 0; i < 600; ++i) { t = i / 100.0; feed.Push(t, 300 + g(rng), 200 + g(rng)); feed.Tick(t); }
        std::printf("planet, 25 ms: %s\n", feed.Text().c_str());
        CHECK(feed.Ok() && feed.Rough() && feed.R0Cm() > 0);
        CHECK(feed.Text().find("over 10 ms") != std::string::npos);
        feed.SetExposureMs(-1);   // nonsense is unknown, not negative
        CHECK(feed.Cfg().exposureMs == 0.0);

        SeeingFeed dimm;
        SeeingFeed::Config d; d.mode = SeeingMode::DimmMask; d.arcsecPerPx = 0.203; d.holeMm = 50; d.separationMm = 140;
        dimm.Configure(d);
        dimm.SetExposureMs(20);
        std::normal_distribution<double> u(0, 3.0);
        for (int i = 0; i < 600; ++i) {
            t = i / 100.0;
            TwoSpots s; s.ok = true; s.x1 = 100; s.y1 = 100; s.x2 = 140 + u(rng); s.y2 = 100 + u(rng);
            dimm.PushPair(t, s); dimm.Tick(t);
        }
        std::printf("dimm, 20 ms: %s\n", dimm.Text().c_str());
        CHECK(dimm.Ok() && dimm.Rough() && dimm.ShakeHz() == 0.0);
        dimm.SetExposureMs(4);
        TwoSpots s; s.ok = true; s.x1 = 100; s.y1 = 100; s.x2 = 140; s.y2 = 100;
        dimm.PushPair(100.0, s);   // a gap: the run starts again
        dimm.Tick(100.0);          // too few frames, so no figure and nothing rough
        CHECK(!dimm.Ok() && !dimm.Rough() && dimm.Samples() == 1);
    }
    if (fails) { std::printf("seeing_feed: %d failure(s)\n", fails); return 1; }
    std::printf("seeing_feed: all passed\n");
    return 0;
}
