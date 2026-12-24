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
#include <cstdlib>
#include <functional>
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
    // Phase 198.6: the curve's half width in zones (2.5: the edge score
    // near focus; wider: a curve whose wings still slope thousands of steps
    // out), tonight's baseline as an offset from the start (none unless
    // set), the walk's limit, and how long to wait.
    double widthZones = 2.5;
    double floor = 0.0;      // a score every frame reads however far from focus (noise, background)
    bool   haveBaseline = false;
    int    baselineOffset = 0;
    double baselineSigma = 400.0;
    int    walkSteps = 8000;
    int    waitSec = 60;
    bool   fineTune = false;   // 2026-12-23: the button's fine-tune, not REFINE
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
    p.refineWalkSteps = c.walkSteps;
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
            const double d = (op - focus) / (c.widthZones * kZone);
            const bool cloud = c.cloudAt && c.cloudAt(op - home);
            const int peak = (int)std::lround((cloud ? 0.45 : 1.0) * (150.0 + 50.0 / (1.0 + d * d)));
            af.SubmitSharpness((float)(50.0 / (1.0 + d * d)), true, peak);
            if (af.WantsFastScores()) {
                double v = (c.floor + 0.020 / (1.0 + d * d)) * std::max(0.2, seeing(rng));
                if (cloud) v *= 0.7;   // a dimmer, noisier frame scores lower too
                if (c.spikeEvery > 0 && u(rng) < 1.0 / c.spikeEvery) v *= 15.0;
                af.SubmitFastScore((float)v, 0, peak);
            }
            Ms(2);
        }
    });
    int startPos = 0;
    f.TryGetPosition(startPos);
    if (c.haveBaseline) {
        AutofocusRoutine::RefineBaseline b;
        b.ok = true; b.pos = startPos + c.baselineOffset; b.sigma = c.baselineSigma; b.source = "hand search";
        b.why = "test baseline";
        af.SetRefineBaseline(b);
    }
    if (!(c.fineTune ? af.StartFineTune(startPos) : af.StartRefine(startPos))) { feed.store(false); feeder.join(); f.Close(); return out; }
    for (int i = 0; i < c.waitSec * 100 && !done.load(); ++i) Ms(10);
    out.done = done.load();
    feed.store(false);
    feeder.join();
    out.end = f.GetOpticalPosition() - home;
    f.Close();
    return out;
}

// ── Phase 198.2: the keeper over a sequence ─────────────────────
// One focuser and one routine across several looks, as RUNS calls it
// between runs. The world: true focus (steps from the mirror as found),
// the light (1.0 normal), the focuser's temperature.
struct World { std::atomic<int> focus{0}; std::atomic<double> light{1.0}; };
struct Keeper {
    EAFFocuser f; AutofocusRoutine af; World w; int home = 0, baselinePos = 0;
    std::atomic<bool> feed{true}, done{false}; AFResult res; std::thread feeder;
    std::vector<std::string> log; std::mutex lm;
    explicit Keeper(const refine::KeeperConfig& kc) {
        f.Open(0); f.SetMaxTravel(0); f.SetApproachBacklash(1500); f.SetApproachDirection(+1);
        const int at = f.GetPosition();
        f.MoveToDirect(at - 2000); for (int i = 0; i < 4000 && f.IsMoving(); ++i) Ms(2);
        f.MoveToDirect(at);        for (int i = 0; i < 4000 && f.IsMoving(); ++i) Ms(2);
        home = f.GetOpticalPosition();
        f.TryGetPosition(baselinePos);
        af.SetFocuser(&f);
        AutofocusParams p; p.settleMs = 15; p.backlash = 200; p.overshoot = 1500; p.finalDir = 1;
        p.fineFrames = 20; p.refineZoneSteps = kZone; p.refineZoneSource = "test"; p.refineCap = 100; p.keeper = kc;
        af.SetParams(p);
        af.SetLogger([this](const char* s) { std::lock_guard<std::mutex> lk(lm); log.push_back(s); });
        af.SetOnComplete([this](AFResult r) { res = r; done.store(true); });
        feeder = std::thread([this] {
            std::mt19937 rng(99);
            std::normal_distribution<double> seeing(1.0, 0.04);
            while (feed.load()) {
                const double d = (f.GetOpticalPosition() - home - w.focus.load()) / (2.5 * kZone);
                const double L = w.light.load();
                const int peak = (int)std::lround(L * (150.0 + 50.0 / (1.0 + d * d)));
                af.SubmitSharpness((float)(50.0 / (1.0 + d * d)), true, peak);
                if (af.WantsFastScores())
                    af.SubmitFastScore((float)((0.020 / (1.0 + d * d)) * std::max(0.2, seeing(rng)) * (L < 0.8 ? 0.7 : 1.0)), 0, peak);
                Ms(2);
            }
        });
    }
    ~Keeper() { feed.store(false); feeder.join(); f.Close(); }
    std::string Look() {
        done.store(false);
        size_t from; { std::lock_guard<std::mutex> lk(lm); from = log.size(); }
        int pos = 0; f.TryGetPosition(pos);
        if (!af.StartKeep(pos, baselinePos)) return "not started";
        for (int i = 0; i < 6000 && !done.load(); ++i) Ms(10);
        std::lock_guard<std::mutex> lk(lm);
        std::string kind;
        for (size_t i = from; i < log.size(); ++i) if (log[i].rfind("[KEEP] ", 0) == 0 && log[i].find(": ") != std::string::npos) kind = log[i];
        return kind;
    }
    int Mirror() { return f.GetOpticalPosition() - home; }
};

static void KeeperTests() {
    std::printf("\n7. The in-run keeper (phase 198.2)\n");
    {
        refine::KeeperConfig kc;   // no confident temperature model
        Keeper k(kc);
        std::string r = k.Look();
        Check(r.find("[KEEP] baseline") == 0, "the first look of a sequence records the picture to keep", r.substr(0, 90));
        r = k.Look();
        Check(r.find("[KEEP] none") == 0 && std::abs(k.Mirror()) <= 1, "nothing changed: no move", r.substr(0, 90));
        k.w.focus.store(70);   // the tube cooled: focus walked 70 steps out
        r = k.Look();
        Check(std::abs(k.Mirror() - 70) <= kZone / 2, "focus walked 70 steps: a micro-REFINE follows it inside half a zone",
              "mirror " + std::to_string(k.Mirror()) + ": " + r.substr(0, 90));
        Check(k.af.LastKeep().applied <= 100, "within 100 steps of the baseline", std::to_string((int)k.af.LastKeep().applied));
        k.w.light.store(0.5);  // cloud
        const int before = k.Mirror();
        r = k.Look();
        Check(k.Mirror() == before && r.find("light") != std::string::npos, "cloud: the light changed, not focus; no move", r.substr(0, 110));
    }
    {
        refine::KeeperConfig kc; kc.slopeConfident = true; kc.slopeStepsPerC = -20; kc.slopeSigma = 2;
        Keeper k(kc);
        k.f.SetSimulatedTemperature(12.0f);
        k.Look();   // baseline at 12 C
        k.f.SetSimulatedTemperature(9.0f);   // cooled 3 C: the model predicts +60
        k.w.focus.store(60);
        const std::string r = k.Look();
        Check(r.find("[KEEP] micro") == 0, "a confident temperature model: a micro move, no probing", r.substr(0, 100));
        Check(k.Mirror() > 0 && k.Mirror() <= 30, "at most 30 steps, in the predicted direction", std::to_string(k.Mirror()));
    }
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

    std::printf("\n8. Phase 198.6: tonight's 01:37 REFINE, replayed: a steady slope, focus 5,110 steps in\n");
    {
        // A curve whose wing still slopes 5,000 steps out (half width 1,500
        // steps), as tonight's probes did: 0.349 to 0.300 across 264 steps.
        // A Lorentzian can fall at most about 10% across 264 steps from
        // 5,110 out, where tonight's probes fell 16%; 3% seeing noise
        // stands in for tonight's signal over the noise.
        Case c; c.focusOffset = -5110; c.widthZones = 1500.0 / kZone; c.seed = 61; c.waitSec = 400; c.noise = 0.03;
        const Run r = Refine(c);
        Check(r.done && r.Saw("slope: a steady slope toward lower positions"), "the five probes read as a steady slope inward",
              r.res.message.substr(0, 120));
        Check(r.Saw("[REFINE] walking inward"), "REFINE walks inward instead of refusing");
        Check(r.done && r.res.success && std::abs(r.end - c.focusOffset) <= 200,
              "it ends within 200 steps of focus, 5,110 steps in (before 198.6 it stayed put)",
              "mirror ended " + std::to_string(r.end) + ": " + r.res.message.substr(0, 140));
        Check(r.lo >= -8000 - 1600, "it never went past its 8,000-step limit (plus the take-up)", std::to_string(r.lo));
    }
    {
        Case c; c.focusOffset = -5110; c.widthZones = 1500.0 / kZone; c.seed = 61; c.walkSteps = 0; c.noise = 0.03;
        const Run r = Refine(c);
        Check(r.done && !r.res.success && std::abs(r.end) <= 1 && !r.Saw("walking"),
              "AutofocusWalkSteps=0: it refuses and stays put, as before", r.res.message.substr(0, 120));
    }
    {
        // A limit shorter than the gap: it walks to the limit, still rising,
        // keeps the better position and says focus lies further.
        Case c; c.focusOffset = -5110; c.widthZones = 1500.0 / kZone; c.seed = 61; c.walkSteps = 2000; c.waitSec = 300;
        c.noise = 0.02;   // calm seeing: this case tests the limit, not whether a slope is read
        const Run r = Refine(c);
        Check(r.done && r.res.success && r.end < -1000 && r.end >= -2000 && r.res.message.find("focus lies further") != std::string::npos,
              "a 2,000-step limit: it stops at the limit, better than the start, and says focus lies further",
              "mirror ended " + std::to_string(r.end) + ": " + r.res.message.substr(0, 160));
    }

    std::printf("\n9. Phase 198.6: the 5,110-step gap with tonight's baseline (the owner's fix)\n");
    {
        // The edge score's own width, over a floor (noise and background):
        // 5,110 steps out every probe reads the floor, flat.
        Case c; c.focusOffset = -5110; c.seed = 71; c.floor = 0.004;
        const Run r = Refine(c);
        Check(r.done && !r.res.success && std::abs(r.end) <= 1, "no baseline and flat probes: it refuses and stays put, as before",
              r.res.message.substr(0, 120));
    }
    {
        // Tonight's hand fix as the baseline, 40 steps off true focus, believed to 400.
        Case c; c.focusOffset = -5110; c.seed = 72; c.floor = 0.004; c.haveBaseline = true; c.baselineOffset = -5110 + 40;
        c.waitSec = 400;
        const Run r = Refine(c);
        Check(r.Saw("far, so the search will widen"), "the start is 5,110 steps from tonight's baseline: far");
        Check(r.Saw("toward tonight's baseline"), "with no slope, it goes toward the baseline");
        Check(r.done && r.res.success && std::abs(r.end - c.focusOffset) <= kZone,
              "and ends within a zone of focus", "mirror ended " + std::to_string(r.end) + ": " + r.res.message.substr(0, 160));
    }
    {
        // A baseline far off in the wrong place: nothing better is found
        // there, so it goes back to where it began.
        Case c; c.focusOffset = 0; c.seed = 73; c.haveBaseline = true; c.baselineOffset = +4000; c.baselineSigma = 100;
        c.waitSec = 300;
        const Run r = Refine(c);
        Check(r.done && std::abs(r.end) <= kZone / 2, "in focus already, a far baseline is not followed: the probes find the peak",
              "mirror ended " + std::to_string(r.end) + ": " + r.res.message.substr(0, 140));
        Check(r.Saw("the picture wins"), "and the log says the picture won over the baseline");
    }
    {
        Case c; c.focusOffset = -2000; c.seed = 74; c.floor = 0.004; c.haveBaseline = true; c.baselineOffset = +3000;
        c.baselineSigma = 100; c.waitSec = 300;
        const Run r = Refine(c);
        Check(r.done && !r.res.success && std::abs(r.end) <= 1,
              "a wrong baseline with flat probes: nothing there beats the start, so it goes back", 
              "mirror ended " + std::to_string(r.end) + ": " + r.res.message.substr(0, 160));
    }

    {
        // Without a floor the Lorentzian's own tail still slopes 2,000 steps
        // out, readably: the picture wins over a baseline the other way.
        Case c; c.focusOffset = -2000; c.seed = 75; c.haveBaseline = true; c.baselineOffset = +3000; c.baselineSigma = 100;
        c.waitSec = 300;
        const Run r = Refine(c);
        Check(r.done && r.res.success && std::abs(r.end - c.focusOffset) <= kZone && r.Saw("lies the other way"),
              "a readable slope away from a wrong baseline: it follows the picture to focus",
              "mirror ended " + std::to_string(r.end) + ": " + r.res.message.substr(0, 120));
    }

    KeeperTests();

    // 2026-12-23 (the owner, Dec 21: on a Good or Excellent focus the
    // button "makes large adjustments and ruins focus"; it should
    // "fine-tune an already focused image").
    std::printf("\n10. The button's fine-tune: one zone each side, at most a zone's correction, no walk\n");
    auto probeOffsets = [](const Run& r, int& worst, int& count) {
        worst = 0; count = 0;
        for (const auto& l : r.log) {
            const size_t k = l.find("[REFINE] probe pos=");
            if (k == std::string::npos) continue;
            const size_t o = l.find("offset=");
            if (o == std::string::npos) continue;
            worst = std::max(worst, std::abs(std::atoi(l.c_str() + o + 7)));
            ++count;
        }
    };
    {
        int kept = 0, worstProbe = 0, probes = 0;
        for (unsigned s = 1; s <= 5; ++s) {
            Case c; c.focusOffset = 10; c.seed = s; c.fineTune = true;
            const Run r = Refine(c);
            if (r.done && r.res.success && std::abs(r.end) <= 1) ++kept;
            int w = 0, n = 0; probeOffsets(r, w, n);
            worstProbe = std::max(worstProbe, w); probes = std::max(probes, n);
            if (s == 1) Check(r.Saw("[AF] fine-tune from pos="), "the log says it is a fine-tune");
        }
        Check(kept >= 4, "already in focus (10 steps off): no move, in 4 of 5 seeds or more", std::to_string(kept) + " of 5");
        Check(worstProbe <= kZone, "every probe within one zone of the start (REFINE's reach two)",
              "worst " + std::to_string(worstProbe) + ", up to " + std::to_string(probes) + " probes");
    }
    for (int off : {+60, -90}) {
        Case c; c.focusOffset = off; c.seed = 17 + (unsigned)(off + 100); c.fineTune = true;
        const Run r = Refine(c);
        Check(r.done && std::abs(r.end) <= kZone, ("focus " + std::to_string(off) + " steps away: the correction is at most a zone").c_str(),
              "ended " + std::to_string(r.end) + ": " + r.res.message.substr(0, 120));
        Check(std::abs(r.end - off) < std::abs(off), "and it is toward focus", "ended " + std::to_string(r.end));
    }
    {
        // Far out on a sloping wing: REFINE would walk 5,000 steps; the
        // fine-tune never does, and leaves the mirror where it was.
        Case c; c.focusOffset = -5110; c.widthZones = 1500.0 / kZone; c.seed = 61; c.noise = 0.03; c.fineTune = true;
        c.haveBaseline = true; c.baselineOffset = -5000; c.baselineSigma = 100;
        const Run r = Refine(c);
        Check(r.done && !r.Saw("walking") && !r.Saw("tonight's baseline:") && std::abs(r.end) <= kZone,
              "far from focus: no walk, no widening toward tonight's baseline, the mirror stays",
              "ended " + std::to_string(r.end) + ": " + r.res.message.substr(0, 120));
    }

    if (g_fail) { std::printf("\nfocus_refine_routine: %d FAILED\n", g_fail); return 1; }
    std::printf("\nfocus_refine_routine: all passed\n");
    return 0;
}
