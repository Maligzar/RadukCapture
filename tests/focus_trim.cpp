// focus_trim: RUNS' refocus is a trim, never a sweep (2026-12-06).
//
// The owner: "During Runs auto focus should be tiny minor adjustments
// always. It should never do anything big." On 2026-12-05 the sweep RUNS
// ran before run 4 moved focus 1299 steps on one bad frame, and an earlier
// sweep's first 3000-step jump broke PLANET LOCK.
//
// 1. Where the trim looks (PlanTrim) and how far a probe goes in (TrimTakeup).
// 2. When it moves (DecideTrim): only for a side clearly better than the
//    frames' noise and at least 3% better; never on a V upside down.
// 3. The real routine on the emulated EAF: it moves to a clearly better
//    side, stays put on a flat or noisy curve and through spikes, never
//    goes further than the take-up plus one step from where it began, and
//    never ends further than the limit from the baseline.
#define RADUK_EMULATOR 1
#include "core/AutofocusRoutine.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <random>
#include <string>
#include <thread>

using namespace raduk::core;

static int g_fail = 0;
static void Check(bool ok, const char* what, const std::string& detail = "") {
    std::printf("  [%s] %-70s %s\n", ok ? "PASS" : "FAIL", what, detail.c_str());
    if (!ok) ++g_fail;
}
static std::string N(double v, int dp = 0) { char b[40]; std::snprintf(b, 40, "%.*f", dp, v); return b; }
static void Ms(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }

// One trim on the emulated EAF. The edge score is a peak of half-width
// `width` steps at `focus`, with seeing noise, and now and then a spike
// (one frame many times too bright, as at 23:36 on 2026-12-05).
struct Run { bool done = false; AFResult res; int start = 0, end = 0, lo = 0, hi = 0; };
static Run Trim(int startOffset, int baselineOffset, int focusOffset, double width, double noise,
                double spikeEvery, unsigned seed) {
    EAFFocuser f; f.Open(0);
    f.SetMaxTravel(0);
    const int home = f.GetPosition();
    // The owner's rig: one-sided moves on, a 1500-step overshoot, finish outward.
    f.SetApproachBacklash(1500);
    f.SetApproachDirection(+1);
    if (startOffset != 0) {
        f.MoveToDirect(home + startOffset);
        for (int i = 0; i < 4000 && f.IsMoving(); ++i) Ms(2);
    }
    AutofocusRoutine af;
    af.SetFocuser(&f);
    AutofocusParams p;
    p.settleMs = 20;
    p.backlash = 200;
    p.overshoot = 1500;
    p.finalDir = 1;
    p.fineFrames = 20;
    af.SetParams(p);
    af.SetLogger([](const char*) {});
    Run out;
    out.start = f.GetOpticalPosition();
    out.lo = out.hi = out.start;
    const int focus = home + focusOffset;
    std::atomic<bool> done{false}, feed{true};
    af.SetOnComplete([&](AFResult r) { out.res = r; done.store(true); });
    std::mt19937 rng(seed);
    std::thread feeder([&] {
        std::normal_distribution<double> seeing(1.0, noise);
        std::uniform_real_distribution<double> u(0.0, 1.0);
        while (feed.load()) {
            const int op = f.GetOpticalPosition();
            out.lo = std::min(out.lo, op); out.hi = std::max(out.hi, op);
            const double d = (op - focus) / width;
            af.SubmitSharpness((float)(50.0 / (1.0 + d * d)), true, 120);
            if (af.WantsFastScores()) {
                double v = (0.5 + 60.0 * std::exp(-0.5 * d * d)) * seeing(rng);
                if (spikeEvery > 0 && u(rng) < 1.0 / spikeEvery) v *= 15.0;
                af.SubmitFastScore((float)std::max(0.01, v));
            }
            Ms(3);
        }
    });
    if (!af.StartTrim(f.GetPosition(), home + baselineOffset)) { feed.store(false); feeder.join(); f.Close(); return out; }
    for (int i = 0; i < 6000 && !done.load(); ++i) Ms(10);
    out.done = done.load();
    feed.store(false);
    feeder.join();
    out.end = f.GetOpticalPosition();
    // Report against home, so the cases read in steps from the baseline.
    out.start -= home; out.end -= home; out.lo -= home; out.hi -= home;
    f.Close();
    return out;
}

int main() {
    std::printf("RUNS' refocus is a trim (2026-12-06)\n");
    CoreLogHook() = [](const char*) {};

    std::printf("\n1. Where it looks\n");
    {
        TrimPlan p = PlanTrim(182876, 182876, 20, 60, 0, 600000);
        Check(p.ok && p.pos == std::vector<int>({182856, 182876, 182896}) && p.centre == 1,
              "at the baseline: one step each side");
        p = PlanTrim(182936, 182876, 20, 60, 0, 600000);
        Check(p.ok && p.pos == std::vector<int>({182916, 182936}) && p.centre == 1,
              "at the limit: it looks only back toward the baseline");
        p = PlanTrim(184175, 182876, 20, 60, 0, 600000);
        Check(p.ok && p.pos[(size_t)p.centre] == 182936 && p.pos.back() <= 182936,
              "moved 1299 away by hand: it can only come back to the band");
        Check(TrimTakeup(200, 20, 1500) == 200 && TrimTakeup(0, 20, 1500) == 40 && TrimTakeup(5000, 20, 1500) == 1500,
              "the take-up is the backlash figure, at least two steps, at most the overshoot");
    }

    std::printf("\n2. When it moves\n");
    {
        const std::vector<int> pos = {980, 1000, 1020};
        auto flat = [](float c, float s) { std::vector<float> v; for (int i = 0; i < 20; ++i) v.push_back(c + s * (float)((i % 5) - 2)); return v; };
        // Clearly better on the high side.
        TrimDecision d = DecideTrim(pos, {10.0f, 10.5f, 12.0f}, {flat(10, 0.1f), flat(10.5f, 0.1f), flat(12, 0.1f)}, 1);
        Check(d.moved && d.to == 1020, "a side 14% better, beyond the noise: moves one step", d.why);
        // The same means, but the frames scatter widely.
        d = DecideTrim(pos, {10.0f, 10.5f, 11.0f}, {flat(10, 3.0f), flat(10.5f, 3.0f), flat(11, 3.0f)}, 1);
        Check(!d.moved && d.to == 1000, "the same 5% inside a wide scatter: stays", d.why);
        // Beyond the noise but under 3%.
        d = DecideTrim(pos, {10.0f, 10.0f, 10.2f}, {flat(10, 0.01f), flat(10, 0.01f), flat(10.2f, 0.01f)}, 1);
        Check(!d.moved, "2% better, however steady: stays", d.why);
        // Both sides better than the middle.
        d = DecideTrim(pos, {12.0f, 10.0f, 12.5f}, {flat(12, 0.1f), flat(10, 0.1f), flat(12.5f, 0.1f)}, 1);
        Check(!d.moved, "both sides better than the middle: not a focus curve, stays", d.why);
        d = DecideTrim(pos, {9.0f, 10.0f, 9.5f}, {flat(9, 0.1f), flat(10, 0.1f), flat(9.5f, 0.1f)}, 1);
        Check(!d.moved, "the middle best: stays", d.why);
    }

    std::printf("\n3. The routine on the emulated EAF (1500-step overshoot set, 200 backlash)\n");
    {
        // Focus 20 steps out from where it is, on a curve sharp enough to see it.
        Run r = Trim(0, 0, +20, 30.0, 0.03, 0, 1);
        Check(r.done && r.res.success, "a trim finishes", r.res.message);
        Check(r.end == 20, "focus 20 out on a sharp curve: it moves +20", N(r.end));
        Check(r.lo >= -(200 + 20) && r.hi <= 20, "never further than the take-up plus a step",
              N(r.lo) + ".." + N(r.hi));
    }
    {
        // Already at focus, ordinary seeing.
        Run r = Trim(0, 0, 0, 30.0, 0.05, 0, 2);
        Check(r.done && r.res.success && r.end == 0, "at focus: it ends where it began", N(r.end) + "  " + r.res.message);
        Check(r.lo >= -(200 + 20) && r.hi <= 20, "and goes no further than the take-up plus a step", N(r.lo) + ".." + N(r.hi));
    }
    {
        // A wide curve (20 steps is nothing to it) and bad seeing: no reason to move.
        Run r = Trim(0, 0, +200, 2000.0, 0.25, 0, 3);
        Check(r.done && r.end == 0, "a flat curve in bad seeing: stays", N(r.end) + "  " + r.res.message);
    }
    {
        // Spikes: one frame in 15 many times too bright, as on 2026-12-05 at 23:36.
        int moved = 0;
        for (unsigned s = 10; s < 16; ++s) {
            Run r = Trim(0, 0, 0, 30.0, 0.05, 15.0, s);
            if (r.end != 0) ++moved;
        }
        Check(moved == 0, "spiked frames at focus, six nights: never moves", N(moved));
    }
    {
        // Focus far away (the 1299 of 23:36): it creeps at most one step,
        // and never beyond the limit from the baseline.
        Run r = Trim(0, 0, +1300, 30.0, 0.03, 0, 4);
        Check(r.done && std::abs(r.end) <= 20, "focus 1300 away: one step at most per trim", N(r.end));
        Run r2 = Trim(+50, 0, +1300, 30.0, 0.03, 0, 5);
        Check(r2.done && r2.end <= 60, "and never past the limit from the baseline", N(r2.end));
    }
    {
        // The focuser was moved by hand 500 steps since RUNS began.
        Run r = Trim(+500, 0, +500, 30.0, 0.03, 0, 6);
        Check(r.done && r.end <= 60 && r.end >= 40, "500 away by hand: brought back inside the limit", N(r.end));
    }

    if (g_fail) { std::printf("focus_trim: %d FAILED\n", g_fail); return 1; }
    std::printf("focus_trim: all passed\n");
    return 0;
}
