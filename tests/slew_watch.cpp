// ============================================================
//  Phase 157.0b: a GoTo that never arrives (src/core/SlewWatch.h)
//    1. Arriving inside the limit is arrival, however long it took.
//    2. Still slewing past the limit is a timeout, once.
//    3. Idle until started; a cancel returns it to idle.
//  Debt M4: cord-wrap travel across a GoTo (src/core/CordWrap.h)
//    4. A jump across a stalled poll is charged when a GoTo was noted
//       or the mount was moving, the way it was seen going, so a
//       long-way slew counts the long way; a bare jump is still dropped.
// ============================================================

#include "core/SlewWatch.h"
#include "core/CordWrap.h"

#include <cmath>
#include <cstdio>
#include <string>

using raduk::core::SlewWatch;

static int g_fail = 0;
static void Check(bool ok, const std::string& what) {
    printf("  [%s] %s\n", ok ? "PASS" : "FAIL", what.c_str());
    if (!ok) g_fail++;
}

int main() {
    printf("Slew watch (phase 157.0b)\n");
    const double T = SlewWatch::kTimeoutSec;
    {
        SlewWatch w;
        Check(w.Update(5, true) == SlewWatch::State::Idle, "idle until a GoTo starts it");
        w.Start(100);
        Check(w.Update(101, true) == SlewWatch::State::Slewing, "slewing");
        Check(w.Update(100 + T - 1, true) == SlewWatch::State::Slewing, "still slewing just inside the limit");
        Check(w.Update(100 + T - 0.5, false) == SlewWatch::State::Arrived, "arriving inside it is arrival");
        Check(w.Update(100 + T + 50, true) == SlewWatch::State::Arrived, "and stays arrival");
    }
    {
        SlewWatch w; w.Start(0);
        Check(w.Update(T + 0.1, true) == SlewWatch::State::TimedOut, "past the limit, still slewing: timed out");
        Check(w.Update(T + 1, false) == SlewWatch::State::TimedOut, "once timed out, it stays so");
        Check(w.Elapsed(T + 1) > T, "and knows how long it waited");
        w.Cancel();
        Check(w.Current() == SlewWatch::State::Idle, "a cancel returns it to idle");
    }
    Check(T >= 120.0, "the limit is longer than the satellite path's 120 s");
    printf("Cord wrap across a GoTo (debt M4)\n");
    using raduk::core::CordWrapTracker;
    auto closeTo = [](double a, double b) { return std::fabs(a - b) < 0.01; };
    {
        // Continuous samples were always right; keep them right.
        CordWrapTracker t; t.Sample(10);
        for (int i = 1; i <= 40; ++i) t.Sample(10 + i * 5.0);   // 200 deg clockwise
        Check(closeTo(t.CumulativeDeg(), 200), "continuous polls add up the travel");
        Check(t.SkippedJumps() == 0 && t.ChargedJumps() == 0, "and see no gaps");
    }
    {
        // A bare jump with no GoTo and no motion: a reconnect. Dropped.
        CordWrapTracker t; t.Sample(10); t.Sample(10.1); t.Sample(10.1);
        t.Sample(10.1); t.Sample(170);
        Check(closeTo(t.CumulativeDeg(), 0.1), "a jump with nothing behind it is still dropped");
        Check(t.SkippedJumps() == 1, "and counted as ignored");
    }
    {
        // A noted GoTo seen across one gap, the short way: charged.
        CordWrapTracker t; t.Sample(10);
        t.NoteSlewTo(160);
        t.Sample(160);
        Check(closeTo(t.CumulativeDeg(), 150), "a noted GoTo across a gap is charged, not dropped");
        Check(t.ChargedJumps() == 1, "and counted as charged");
        Check(!t.SlewPending(), "arriving at the target ends it");
    }
    {
        // The long way: the mount sets off anticlockwise toward a target
        // 100 deg clockwise, then the poll stalls. 260 deg anticlockwise.
        CordWrapTracker t; t.Sample(10);
        t.NoteSlewTo(110);
        t.Sample(5);                         // seen moving the other way
        t.Sample(110);                       // the gap: +105 short, -255 long
        Check(closeTo(t.CumulativeDeg(), -260), "a long-way GoTo is charged the long way");
    }
    {
        // Same long way with every poll seen: steps are small, so this
        // was always counted right; the tracker must not double count.
        CordWrapTracker t; t.Sample(10);
        t.NoteSlewTo(110);
        double az = 10;
        for (int i = 0; i < 52; ++i) { az -= 5; if (az < 0) az += 360; t.Sample(az); }
        Check(closeTo(t.CumulativeDeg(), -260), "a long-way GoTo polled throughout counts -260");
        Check(t.ChargedJumps() == 0, "with no gap charged");
    }
    {
        // A fast jog then a stalled poll: charged the jog's way.
        CordWrapTracker t; t.Sample(100); t.Sample(92); t.Sample(84);
        t.Sample(304);                       // short way -140, jog is anticlockwise
        Check(closeTo(t.CumulativeDeg(), -156), "a jump right after a jog is charged the jog's way");
        // ...and the jog's way can be the long way too.
        CordWrapTracker u; u.Sample(100); u.Sample(108); u.Sample(116);
        u.Sample(10);                        // short way -106, jog is clockwise: +254
        Check(closeTo(u.CumulativeDeg(), 270), "even when that is the long way round");
    }
    {
        // A noted GoTo the mount never took stops colouring later jumps.
        CordWrapTracker t; t.Sample(10);
        t.NoteSlewTo(160);
        for (int i = 0; i < CordWrapTracker::SLEW_NO_MOTION_SAMPLES; ++i) t.Sample(10);
        Check(!t.SlewPending(), "a GoTo that never moved lapses");
        t.Sample(170);
        Check(closeTo(t.CumulativeDeg(), 0) && t.SkippedJumps() == 1, "so a later bare jump is dropped");
    }
    {
        // Cables dressed clears a pending GoTo as well as the count.
        CordWrapTracker t; t.Sample(10); t.NoteSlewTo(160);
        t.CablesDressed();
        Check(!t.SlewPending() && closeTo(t.CumulativeDeg(), 0), "CABLES OK clears the count and the noted GoTo");
    }
    {
        // The forecast reports the long way beside the short one.
        CordWrapTracker t; t.SetLimit(360);
        t.Sample(0);
        for (int i = 1; i <= 60; ++i) t.Sample(i * 5.0);    // +300, now at 300
        auto f = t.ForecastSlewTo(200);                      // short way -100
        Check(closeTo(f.turnDeg, -100) && closeTo(f.predictedDeg, 200) && !f.wouldExceed,
              "short way unwinds: no warning");
        Check(closeTo(f.longTurnDeg, 260) && closeTo(f.longPredictedDeg, 560) && f.longWouldExceed,
              "the long way is reported, and would pass the limit");
    }

    if (g_fail) { printf("slew_watch: %d FAILED\n", g_fail); return 1; }
    printf("slew_watch: all passed\n");
    return 0;
}
