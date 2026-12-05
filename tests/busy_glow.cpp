// ============================================================
//  The busy glow's timing (core/BusyGlow.h)
//
//  The red edge glow while autofocus runs:
//    1. nothing at all while autofocus is idle;
//    2. fades in, not a snap, and breathes between the floor and peak;
//    3. never goes dark while autofocus is still running;
//    4. fades out after it ends, and is gone within the fade time.
// ============================================================

#include "core/BusyGlow.h"

#include <cstdio>
#include <string>

using raduk::core::BusyGlow;

static int g_fail = 0;
static void Check(bool ok, const char* what, const std::string& why = "") {
    printf("  %s %s%s%s\n", ok ? "ok  " : "FAIL", what, why.empty() ? "" : ": ", why.c_str());
    if (!ok) ++g_fail;
}

int main() {
    printf("busy glow\n");
    BusyGlow g;
    const double dt = 1.0 / 30.0;
    double t = 100.0, v = 0;

    bool idleDark = true;
    for (int i = 0; i < 60; ++i, t += dt) idleDark &= g.Level(false, t) == 0.0;
    Check(idleDark, "1. idle draws nothing");

    const double first = g.Level(true, t); t += dt;
    Check(first > 0.0 && first < 0.1, "2. starts faint, not at full strength", std::to_string(first));

    double lo = 1, hi = 0, minRun = 1;
    for (int i = 0; i < 30 * 10; ++i, t += dt) {
        v = g.Level(true, t);
        if (i > 30) { lo = (std::min)(lo, v); hi = (std::max)(hi, v); }
        minRun = (std::min)(minRun, v);
    }
    Check(hi > 0.97 && hi <= 1.0, "2. reaches the peak", std::to_string(hi));
    Check(lo > BusyGlow::kFloor - 0.02 && lo < BusyGlow::kFloor + 0.05, "2. dips to the floor",
          std::to_string(lo));
    Check(minRun > 0.0, "3. never dark while running", std::to_string(minRun));

    double prev = g.Level(false, t); t += dt;
    bool falling = true;
    for (int i = 0; i < 12; ++i, t += dt) { v = g.Level(false, t); falling &= v <= prev + 1e-9; prev = v; }
    Check(falling, "4. fades out after autofocus ends");
    for (int i = 0; i < 30; ++i, t += dt) v = g.Level(false, t);
    Check(v == 0.0, "4. gone within the fade time");

    Check(BusyGlow::Breath(0) == BusyGlow::kFloor, "breath starts at the floor");

    printf("\n%s\n", g_fail == 0 ? "ALL CHECKS PASSED" : "SOME CHECKS FAILED");
    return g_fail == 0 ? 0 : 1;
}
