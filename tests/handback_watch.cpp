// handback_watch: phase 175.1, a mount that does not hold after a hand-back
// is said so (2026-11-24: Dec walked 6.4' while the panel said TRACKING).
#include "core/HandBackWatch.h"
#include <cstdio>

using namespace raduk::core;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

int main() {
    // The separation: 6.4' of Dec is 384".
    CHECK(std::fabs(HandBackWatch::SkyArcsec(0.5, 0.5, 0.5, 0.5 - 6.4 / 60.0) - 384.0) < 0.5);
    // One second of RA at Dec 0 is 15".
    CHECK(std::fabs(HandBackWatch::SkyArcsec(0.0, 0.0, 1.0 / 3600.0, 0.0) - 15.0) < 0.01);
    // RA wraps at 24h.
    CHECK(std::fabs(HandBackWatch::SkyArcsec(23.9999, 0.0, 0.0001, 0.0) - 10.8) < 0.1);   // 0.0002 h, across 0h

    HandBackWatch w;
    CHECK(w.Tick(0.5, 0.5, 0.0) == HandBackWatch::Result::Idle);
    // A tracking mount: a few arcseconds of jitter, held after 20 s.
    w.Start(0.5141, 0.5075, 100.0);
    auto r = HandBackWatch::Result::Watching;
    for (double t = 100.0; t < 161.0 && r == HandBackWatch::Result::Watching; t += 2.0)
        r = w.Tick(0.5141, 0.5075 + 2.0 / 3600.0, t);
    CHECK(r == HandBackWatch::Result::Held && !w.Watching());
    // The night: Dec walking at 1.6 "/s, said within about 40 s, once.
    w.Start(0.5141, 0.5075, 200.0);
    r = HandBackWatch::Result::Watching;
    double at = 0;
    for (double t = 200.0; t < 260.0 && r == HandBackWatch::Result::Watching; t += 2.0) {
        r = w.Tick(0.5141, 0.5075 - 1.6 * (t - 200.0) / 3600.0, t);
        at = t;
    }
    std::printf("  1.6 \"/s walk: %s at %.0f s\n", r == HandBackWatch::Result::Moving ? "MOVING" : "held", at - 200.0);
    CHECK(r == HandBackWatch::Result::Moving && at - 200.0 <= 20.0);
    w.Start(0.5141, 0.5075, 300.0);
    r = HandBackWatch::Result::Watching;
    for (double t = 300.0; t < 330.0 && r == HandBackWatch::Result::Watching; t += 2.0)
        r = w.Tick(0.5141, 0.5075 - 5.0 * (t - 300.0) / 3600.0, t);
    CHECK(r == HandBackWatch::Result::Moving);
    CHECK(w.Tick(0.5, 0.0, 400.0) == HandBackWatch::Result::Idle);   // said once
    std::printf("handback_watch: %s (%d failures)\n", fails ? "FAIL" : "PASS", fails);
    return fails ? 1 : 0;
}
