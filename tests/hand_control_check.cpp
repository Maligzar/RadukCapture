// Phase 176.3: tests for core/HandControlCheck.h.
#include "core/HandControlCheck.h"
#include <cstdio>
#include <cstring>

using namespace raduk::core;
static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { std::printf("  FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)

int main() {
    std::printf("\n=== Phase 176.3: hand control clock and site check ===\n");

    // 2026-11-28 20:30:00 local, UTC-7, no DST -> 2026-11-29 03:30:00 UTC.
    const long long want = DaysFromCivil(2026, 11, 29) * 86400LL + 3 * 3600 + 30 * 60;
    {
        unsigned char r[8] = {20, 30, 0, 11, 28, 26, (unsigned char)(signed char)-7, 0};
        long long u = 0;
        CHECK(DecodeNexStarClock(r, u));
        CHECK(u == want);
        // The same instant written with DST: local 21:30, standard -7, dst 1.
        unsigned char d[8] = {21, 30, 0, 11, 28, 26, (unsigned char)(signed char)-7, 1};
        CHECK(DecodeNexStarClock(d, u) && u == want);
        // Misframed replies are refused.
        unsigned char bad[8] = {25, 0, 0, 11, 28, 26, 0, 0};
        CHECK(!DecodeNexStarClock(bad, u));
        unsigned char bad2[8] = {1, 0, 0, 13, 28, 26, 0, 0};
        CHECK(!DecodeNexStarClock(bad2, u));
    }
    CHECK(DaysFromCivil(1970, 1, 1) == 0);
    CHECK(DaysFromCivil(2000, 3, 1) == 11017);

    auto base = [&]() {
        HandControlCheck c;
        c.haveClock = true; c.appUtc = want; c.mountUtc = want;
        c.haveSite = true; c.appSiteSet = true;
        c.appLat = 10.0; c.appLon = -20.0; c.mountLat = 10.0; c.mountLon = -20.0;
        return c;
    };
    { auto c = base(); c.mountUtc += 90; c.Evaluate();
      CHECK(!c.AnyBad()); CHECK(c.Warning().empty()); }
    { auto c = base(); c.mountUtc += 300; c.Evaluate();
      CHECK(c.clockBad && !c.dateBad); CHECK(c.Warning().find("+5 min") != std::string::npos); }
    { auto c = base(); c.mountUtc -= 86400; c.Evaluate();
      CHECK(c.dateBad && !c.clockBad); CHECK(c.Warning().find("-24.0 h") != std::string::npos); }
    { auto c = base(); c.mountLat += 0.15; c.Evaluate(); CHECK(c.siteBad); }
    { auto c = base(); c.mountLon += 0.05; c.Evaluate(); CHECK(!c.siteBad); }
    // Longitude wrap: 179.95 vs -179.95 is 0.1 deg apart, not 359.9.
    { auto c = base(); c.appLon = 179.98; c.mountLon = -179.98; c.Evaluate();
      CHECK(!c.siteBad); CHECK(c.lonDiffDeg < 0.05 && c.lonDiffDeg > 0.0); }
    // Nothing read: nothing claimed.
    { HandControlCheck c; c.Evaluate(); CHECK(!c.AnyBad());
      CHECK(c.LogLine().find("not read") != std::string::npos); }
    // The site is compared only when rig.ini has one.
    { auto c = base(); c.appSiteSet = false; c.mountLat += 5; c.Evaluate(); CHECK(!c.siteBad); }
    // The log line carries differences only, never the coordinates.
    { auto c = base(); c.mountLat += 0.2; c.Evaluate();
      std::string l = c.LogLine();
      CHECK(l.find("10.0") == std::string::npos && l.find("DIFFERS") != std::string::npos); }
    // Everything wrong at once is said in one message.
    { auto c = base(); c.mountUtc += 600; c.mountLon += 1.0; c.Evaluate();
      std::string w = c.Warning();
      CHECK(w.find("clock") != std::string::npos && w.find("site") != std::string::npos
            && w.find("re-align") != std::string::npos); }

    std::printf("hand_control_check: %s (%d failures)\n", g_fail ? "FAIL" : "PASS", g_fail);
    return g_fail ? 1 : 0;
}
