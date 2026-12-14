// tests/focus_approach_routine.cpp -- phase 198.5: focus from far on the emulated EAF
//
// The approach (core/FocusApproach.h) driven by AutofocusRoutine on the
// emulated focuser: it walks on the disc's half-flux diameter from
// thousands of steps out, reaches the minimum the final way and hands
// over to REFINE, which finishes on the edge metric.
//
// The emulated planet: HFD^2 = h0^2 + (k * defocus)^2 (a Jupiter-sized
// disc, 150 px, growing 0.15 px a step), seeing noise on each frame, the
// frame's peak falling as the light spreads (peak0 * (h0/HFD)^2), and
// REFINE's edge score a Lorentzian 2.5 zones to half height, as in
// tests/focus_refine_routine.cpp.
#define RADUK_EMULATOR 1
#include "core/AutofocusRoutine.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <mutex>
#include <random>
#include <string>
#include <thread>
using namespace raduk::core;

static int g_fail = 0;
static void Check(bool ok, const char* what, const std::string& detail = "") {
    std::printf("  [%s] %-70s %s\n", ok ? "PASS" : "FAIL", what, detail.c_str());
    if (!ok) ++g_fail;
}
static void Ms(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }

constexpr int kZone = 66;
// Where REFINE may leave the focuser. It does not move when its estimate of
// focus is inside half a zone, and on the emulator that estimate has been off
// by up to 4 steps (40 runs, 2026-12-14), so a correct run can end a few
// steps past half a zone: master's check failed at 34 against 33. The bound
// is half a zone plus twice that error.
constexpr int kLanded = kZone / 2 + 8;

struct Case {
    int focusOffset = 2500;     // true focus, steps from the start
    double noise = 0.02;        // frame-to-frame seeing on the HFD, relative
    int slack = 0;              // the emulated knob's slack
    int overshoot = 400;        // the routine's take-up (at least two zones)
    bool disc = true;           // false: nothing in the frame
    double peak0 = 180.0;       // the disc's peak in focus (0-255)
    unsigned seed = 1;
};
struct Run {
    bool done = false; AFResult res; int end = 0;
    AutofocusRoutine::ApproachRec ap;
    AutofocusRoutine::RefineRec rf;
    std::string kind;
    std::vector<std::string> log;
    bool Saw(const char* s) const { for (auto& l : log) if (l.find(s) != std::string::npos) return true; return false; }
};

static Run Approach(const Case& c) {
    EAFFocuser f; f.Open(0);
    f.SetMaxTravel(0);
    f.SetApproachBacklash(c.overshoot);
    f.SetApproachDirection(+1);
    f.SetSimulatedSlack(c.slack);
    {
        // The owner's last move into position came from below.
        const int at = f.GetPosition();
        f.MoveToDirect(at - 2000);
        for (int i = 0; i < 4000 && f.IsMoving(); ++i) Ms(2);
        f.MoveToDirect(at);
        for (int i = 0; i < 4000 && f.IsMoving(); ++i) Ms(2);
    }
    const int home = f.GetOpticalPosition();
    AutofocusRoutine af;
    af.SetFocuser(&f);
    AutofocusParams p;
    p.settleMs = 15;
    p.backlash = 200;
    p.overshoot = c.overshoot;
    p.finalDir = 1;
    p.framesPerStep = 8;
    p.fineFrames = 20;
    p.refineZoneSteps = kZone;
    p.refineZoneSource = "test";
    p.refineCap = 100;
    af.SetParams(p);
    Run out;
    std::mutex lm;
    af.SetLogger([&](const char* s) { std::lock_guard<std::mutex> lk(lm); out.log.push_back(s); });
    const int focus = home + c.focusOffset;
    std::atomic<bool> done{false}, feed{true};
    af.SetOnComplete([&](AFResult r) {
        out.res = r;
        out.ap = af.LastApproach();
        out.rf = af.LastRefine();
        out.kind = af.Diagnostics().runKind;
        done.store(true);
    });
    std::mt19937 rng(c.seed);
    std::thread feeder([&] {
        std::normal_distribution<double> seeing(1.0, c.noise);
        std::normal_distribution<double> edgeSeeing(1.0, 0.05);
        while (feed.load()) {
            const int op = f.GetOpticalPosition();
            const double dx = op - focus;
            const double hfd = std::sqrt(150.0 * 150.0 + std::pow(0.15 * dx, 2));
            const int peak = (int)std::lround((std::min)(255.0, c.peak0 * std::pow(150.0 / hfd, 2)));
            if (c.disc) {
                const double h = hfd * (std::max)(0.5, seeing(rng));
                af.SubmitSharpness((float)(1000.0 / h), true, peak);
                if (af.WantsFastScores()) {
                    const double d = dx / (2.5 * kZone);
                    af.SubmitFastScore((float)((0.020 / (1.0 + d * d)) * (std::max)(0.2, edgeSeeing(rng))), 0, peak);
                }
            }
            Ms(2);
        }
    });
    int startPos = 0;
    f.TryGetPosition(startPos);
    if (!af.StartApproach(startPos)) { feed.store(false); feeder.join(); f.Close(); return out; }
    for (int i = 0; i < 18000 && !done.load(); ++i) Ms(10);
    out.done = done.load();
    feed.store(false);
    feeder.join();
    out.end = f.GetOpticalPosition() - home;
    f.Close();
    return out;
}

static std::string Say(const Run& r) {
    return std::string(r.res.success ? "ok" : "failed") + ", ended " + std::to_string(r.end) + ", " +
           std::to_string(r.ap.points.size()) + " points, " + r.res.message.substr(0, 150);
}

int main() {
    std::printf("focus_approach_routine: focus from far on the emulated EAF (phase 198.5)\n");
    {
        Case c; c.focusOffset = 2500; c.seed = 1;
        const Run r = Approach(c);
        Check(r.done && r.res.success && std::abs(r.end - c.focusOffset) <= kLanded,
              "focus 2,500 steps above the start (the final way): ends on focus (half a zone and REFINE's error)", Say(r));
        Check(r.ap.ran && r.ap.decision == "handed over" && r.rf.ran && r.rf.start == r.ap.handover,
              "the approach hands over and REFINE starts where it handed over",
              r.ap.decision + ", handover " + std::to_string(r.ap.handover) + ", refine from " + std::to_string(r.rf.start));
        Check(r.res.startPosition == r.ap.start, "the result's start is where the approach began",
              std::to_string(r.res.startPosition) + " / " + std::to_string(r.ap.start));
        Check(r.kind == "approach", "the run is recorded as an approach", r.kind);
        Check(r.Saw("[APPROACH] handing over") && r.Saw("[REFINE] start"), "the log shows the handover and REFINE");
        Check(std::isfinite(r.ap.measuredHfd) && std::isfinite(r.ap.predictedHfd) &&
              std::fabs(r.ap.measuredHfd - r.ap.predictedHfd) < 10.0,
              "the HFD measured at the handover matches the fit",
              std::to_string(r.ap.measuredHfd) + " / " + std::to_string(r.ap.predictedHfd));
    }
    {
        Case c; c.focusOffset = -2500; c.slack = 300; c.seed = 2;
        const Run r = Approach(c);
        Check(r.done && r.res.success && std::abs(r.end - c.focusOffset) <= kLanded,
              "focus 2,500 steps below, 300 steps of slack: turns round, ends on focus (half a zone and REFINE's error)", Say(r));
    }
    {
        Case c; c.focusOffset = 60; c.seed = 3;
        const Run r = Approach(c);
        Check(r.done && r.res.success && std::abs(r.end - c.focusOffset) <= kLanded,
              "already near focus: a short look, then REFINE", Say(r));
    }
    {
        Case c; c.disc = false; c.seed = 4;
        const Run r = Approach(c);
        Check(r.done && !r.res.success && r.ap.decision == "refused" && std::abs(r.end) <= 1,
              "nothing in the frame: refuses at once, focuser back where it began", Say(r));
        Check(r.res.message.find("LOCATE") != std::string::npos, "and says to put the planet in the frame first",
              r.res.message.substr(0, 120));
        Check(!r.rf.ran, "no REFINE without a handover");
    }
    {
        // A dim disc 7,000 steps out: faded below the floor at the start.
        Case c; c.focusOffset = 7000; c.peak0 = 60; c.seed = 5;
        const Run r = Approach(c);
        Check(r.done && !r.res.success && std::abs(r.end) <= 1 && r.res.message.find("faded") != std::string::npos,
              "a faded disc at the start: refuses, focuser back where it began", Say(r));
    }
    std::printf("%s (%d failed)\n", g_fail ? "FAILED" : "all passed", g_fail);
    return g_fail ? 1 : 0;
}
