// tests/focus_refine_routine.cpp -- phase 198.1: REFINE on the emulated EAF
//
// REFINE is autofocus for a planet already in focus (the owner's MVP1,
// 2026-12-06): a baseline where the focuser is, five probes one critical
// zone apart each reached the final way, a weighted robust fit of
// 1/score, no move inside half a zone, one capped correction outside it,
// and a check that the new position is no worse.
//
// The emulated planet: an edge score that is a Lorentzian in defocus
// (an edge's gradient energy goes as 1/blur^2), 2.5 zones to half height,
// frame-to-frame seeing noise, optional spike frames, and the planet's
// peak brightness, which a "cloud" can drop on chosen probes.
#define RADUK_EMULATOR 1
#include "core/AutofocusRoutine.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <functional>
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

constexpr int kZone = 66;

struct Case {
    int focusOffset = 0;        // true focus, steps from the start
    double noise = 0.05;        // frame-to-frame seeing, relative
    double spikeEvery = 0;      // one frame in N is a 15x spike
    int slack = 0;              // the emulated knob's slack
    int overshoot = 1500;       // the routine's take-up
    int foundFrom = +1;         // the owner's last move came from below (+1) or above (-1)
    std::function<bool(int)> cloudAt;   // optical offset -> light dimmed there
    unsigned seed = 1;
};
struct Run {
    bool done = false; AFResult res; int end = 0, lo = 0, hi = 0;
    std::vector<std::string> log;
    bool Saw(const char* s) const { for (auto& l : log) if (l.find(s) != std::string::npos) return true; return false; }
};

static Run Refine(const Case& c) {
    EAFFocuser f; f.Open(0);
    f.SetMaxTravel(0);
    f.SetApproachBacklash(c.overshoot);
    f.SetApproachDirection(+1);
    f.SetSimulatedSlack(c.slack);
    {
        // The owner's last move into position, from below or above: a real
        // knob always rests with its slack taken up one way.
        const int at = f.GetPosition();
        f.MoveToDirect(at - c.foundFrom * 2000);
        for (int i = 0; i < 4000 && f.IsMoving(); ++i) Ms(2);
        f.MoveToDirect(at);
        for (int i = 0; i < 4000 && f.IsMoving(); ++i) Ms(2);
    }
    const int home = f.GetOpticalPosition();   // the mirror as found
    AutofocusRoutine af;
    af.SetFocuser(&f);
    AutofocusParams p;
    p.settleMs = 15;
    p.backlash = 200;
    p.overshoot = c.overshoot;
    p.finalDir = 1;
    p.fineFrames = 20;
    p.refineZoneSteps = kZone;
    p.refineZoneSource = "test";
    p.refineCap = 100;
    af.SetParams(p);
    Run out;
    std::mutex lm;
    af.SetLogger([&](const char* s) { std::lock_guard<std::mutex> lk(lm); out.log.push_back(s); });
    out.lo = out.hi = 0;
    const int focus = home + c.focusOffset;
    std::atomic<bool> done{false}, feed{true};
    af.SetOnComplete([&](AFResult r) { out.res = r; done.store(true); });
    std::mt19937 rng(c.seed);
    std::thread feeder([&] {
        std::normal_distribution<double> seeing(1.0, c.noise);
        std::uniform_real_distribution<double> u(0.0, 1.0);
        while (feed.load()) {
            const int op = f.GetOpticalPosition();
            out.lo = std::min(out.lo, op - home); out.hi = std::max(out.hi, op - home);
            const double d = (op - focus) / (2.5 * kZone);
            const bool cloud = c.cloudAt && c.cloudAt(op - home);
            const int peak = (int)std::lround((cloud ? 0.45 : 1.0) * (150.0 + 50.0 / (1.0 + d * d)));
            af.SubmitSharpness((float)(50.0 / (1.0 + d * d)), true, peak);
            if (af.WantsFastScores()) {
                double v = (0.020 / (1.0 + d * d)) * std::max(0.2, seeing(rng));
                if (cloud) v *= 0.7;   // a dimmer, noisier frame scores lower too
                if (c.spikeEvery > 0 && u(rng) < 1.0 / c.spikeEvery) v *= 15.0;
                af.SubmitFastScore((float)v, 0, peak);
            }
            Ms(2);
        }
    });
    int startPos = 0;
    f.TryGetPosition(startPos);
    if (!af.StartRefine(startPos)) { feed.store(false); feeder.join(); f.Close(); return out; }
    for (int i = 0; i < 6000 && !done.load(); ++i) Ms(10);
    out.done = done.load();
    feed.store(false);
    feeder.join();
    out.end = f.GetOpticalPosition() - home;
    f.Close();
    return out;
}

int main() {
    std::printf("REFINE on the emulated EAF (phase 198.1), zone %d steps\n", kZone);
    CoreLogHook() = [](const char*) {};

    std::printf("\n1. Already in focus: it stays\n");
    {
        int kept = 0, worst = 0;
        for (unsigned s = 1; s <= 5; ++s) {
            Case c; c.focusOffset = 10; c.seed = s;
            const Run r = Refine(c);
            if (r.done && r.res.success && std::abs(r.end) <= 1) ++kept;
            worst = std::max(worst, std::abs(r.end - c.focusOffset));
        }
        Check(kept >= 4, "focus 10 steps off (inside half a zone): no move, in 4 of 5 seeds or more",
              std::to_string(kept) + " of 5 kept, worst " + std::to_string(worst) + " from focus");
    }

    std::printf("\n2. Off by about a zone: one correction\n");
    for (int off : {+60, -60, +90}) {
        Case c; c.focusOffset = off; c.seed = 7 + (unsigned)off;
        const Run r = Refine(c);
        Check(r.done && r.res.success && std::abs(r.end - off) <= kZone / 2,
              ("focus " + std::to_string(off) + " steps away: corrected inside half a zone").c_str(),
              "ended " + std::to_string(r.end) + ": " + r.res.message);
        Check(std::abs(r.end) <= 100, "the correction is capped at 100 steps", std::to_string(r.end));
    }

    std::printf("\n3. Spike frames do not move it\n");
    {
        Case c; c.focusOffset = 0; c.spikeEvery = 12; c.seed = 21;
        const Run r = Refine(c);
        Check(r.done && std::abs(r.end) <= kZone / 2, "one frame in 12 spiked 15x: stays near focus",
              "ended " + std::to_string(r.end) + ": " + r.res.message);
    }

    std::printf("\n4. The light changes at a probe: that probe does not count\n");
    {
        Case c; c.focusOffset = 0; c.seed = 31;
        c.cloudAt = [](int off) { return off > 100 && off < 160; };   // the +2 zone probe
        const Run r = Refine(c);
        Check(r.done && r.Saw("left out: the light changed"), "the dimmed probe is left out and the log says why",
              r.res.message);
        Check(std::abs(r.end) <= kZone / 2, "and focus stays put", std::to_string(r.end));
    }

    std::printf("\n5. Slack bigger than the take-up: the fit refuses, nothing moved on it\n");
    {
        Case c; c.focusOffset = 0; c.seed = 41; c.slack = 3000; c.overshoot = 400;
        const Run r = Refine(c);
        Check(r.done && !r.res.success, "the low probes share one mirror position: REFINE refuses", r.res.message);
        Check(std::abs(r.end) <= kZone, "and leaves the mirror near where it was found", "mirror at " + std::to_string(r.end));
    }

    std::printf("\n6. Found from above with 800 steps of slack: it probes from that side\n");
    {
        Case c; c.focusOffset = 60; c.seed = 51; c.slack = 800; c.overshoot = 1500; c.foundFrom = -1;
        const Run r = Refine(c);
        Check(r.done && r.res.success && std::abs(r.end - 60) <= kZone / 2,
              "800 steps of slack, 1500 of take-up: the mirror ends at focus", "mirror ended " + std::to_string(r.end) + ": " + r.res.message);
        Check(r.Saw("probing again from the other side"),
              "the start reached outward was not the picture as found: it probed again from the other side");
    }

    if (g_fail) { std::printf("\nfocus_refine_routine: %d FAILED\n", g_fail); return 1; }
    std::printf("\nfocus_refine_routine: all passed\n");
    return 0;
}
