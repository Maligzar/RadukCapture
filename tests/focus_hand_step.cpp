// focus_hand_step: a focuser button press moves exactly what it says.
//
// 2026-12-06, the owner: "The buttons do not represent the right steps all
// of the time. I need to be able to fine adjust so I started stopping it
// instead of watching the backlash fail." Every hand step went through the
// one-sided approach: an inward press went 1500 steps past and came back,
// and so did an OUTWARD press whenever the slack state had been forgotten
// (after STOP, after a press during a move, after a restart). A +10 press
// could travel 1490 steps the wrong way first; STOP during that leg left
// the focuser 1500 steps out of focus with the slack forgotten again.
//
// A hand step is the owner closing the loop by eye: it moves exactly the
// steps pressed, in the direction pressed, and never leaves that span.
// Automatic moves (GO TO, autofocus, RUNS' move back) keep the one-sided
// approach. Driven on the emulated EAF, as tests/focus_replace.cpp is.
#define RADUK_EMULATOR 1
#include "core/EAFEmulator.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <thread>

using namespace raduk::core;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

static int Pos(EAFFocuser& f) { int p = 0; f.TryGetPosition(p); return p; }

// Polls IsMoving (which also commands any second leg) until the focuser
// rests, and records the furthest it went each way.
struct Travel { int lo, hi, end; bool stopped; };
static Travel Watch(EAFFocuser& f, int limitMs = 20000) {
    Travel t{ Pos(f), Pos(f), 0, false };
    const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(limitMs);
    while (std::chrono::steady_clock::now() < until) {
        const int p = Pos(f);
        t.lo = std::min(t.lo, p); t.hi = std::max(t.hi, p);
        if (!f.IsMoving()) { t.stopped = true; break; }
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    t.end = Pos(f);
    t.lo = std::min(t.lo, t.end); t.hi = std::max(t.hi, t.end);
    return t;
}

// One press: it ends exactly `steps` away and never strays outside the
// span between where it started and where it ends.
static void Press(EAFFocuser& f, int steps, const char* what) {
    const int from = Pos(f);
    CHECK(f.MoveRelative(steps));
    const Travel t = Watch(f);
    const int lo = std::min(from, from + steps), hi = std::max(from, from + steps);
    const bool ok = t.stopped && t.end == from + steps && t.lo >= lo && t.hi <= hi;
    std::printf("  %-38s %+5d from %d: ended %d, went %d..%d %s\n",
                what, steps, from, t.end, t.lo, t.hi, ok ? "ok" : "WRONG");
    CHECK(t.stopped);
    CHECK(t.end == from + steps);
    CHECK(t.lo >= lo);
    CHECK(t.hi <= hi);
}

int main() {
    // 1. The owner's rig: one-sided moves on, 1500-step overshoot, finish outward.
    {
        EAFFocuser f; f.Open(0);
        f.SetMaxTravel(0);
        f.SetApproachBacklash(1500);
        f.SetApproachDirection(+1);
        std::printf("1. hand steps with a 1500-step overshoot set\n");
        Press(f, +10,  "first press after connect");
        Press(f, +10,  "same direction");
        Press(f, -10,  "reverse, inward");
        Press(f, +10,  "outward after an inward step");
        Press(f, -100, "a coarse inward step");
        Press(f, +30,  "fine outward");

        // 2. After STOP the slack is forgotten; an outward press still goes out only.
        CHECK(f.Stop());
        Press(f, +10,  "outward after STOP");
        Press(f, -20,  "inward after that");
    }

    // 3. STOP during an automatic move's first leg says where it left the
    //    focuser, and that the return leg will not come.
    {
        EAFFocuser f; f.Open(0);
        f.SetMaxTravel(0);
        f.SetApproachBacklash(1500);
        f.SetApproachDirection(+1);
        const int start = Pos(f);
        CHECK(f.MoveTo(start - 3000));          // inward: goes past by 1500 first
        CHECK(f.ApproachPending());
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        CHECK(f.Stop());
        CHECK(!f.ApproachPending());
        CHECK(f.LastStopNote().find("return leg") != std::string::npos);
        std::printf("3. STOP mid-approach: %s\n", f.LastStopNote().c_str());
    }

    // 4. Automatic moves are unchanged: GO TO inward still ends outward,
    //    reaching the target exactly once the second leg runs.
    {
        EAFFocuser f; f.Open(0);
        f.SetMaxTravel(0);
        f.SetApproachBacklash(1500);
        f.SetApproachDirection(+1);
        const int start = Pos(f);
        f.ResetExcursion();
        CHECK(f.MoveTo(start - 500));
        const Travel t = Watch(f);
        std::printf("4. GO TO -500: ended %d, lowest seen %d, furthest %d steps from the start\n",
                    t.end, t.lo, f.MaxExcursion());
        CHECK(t.end == start - 500);
        // It went past and came back. Measured by the emulator's own motor
        // thread, not by Watch: Watch samples between Windows sleeps (about
        // 15.6 ms, 10 steps a tick), and the second leg is commanded inside
        // IsMoving, so the lowest point can fall between two samples. On PR
        // 396's run the lowest sample was 164510 against a true 164500.
        CHECK(f.MaxExcursion() == 500 + 1500);
    }

    std::printf("focus_hand_step: %s (%d failures)\n", fails ? "FAIL" : "PASS", fails);
    return fails ? 1 : 0;
}
