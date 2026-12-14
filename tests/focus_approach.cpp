// tests/focus_approach.cpp -- phase 198.5: focusing a disc from far out (pure)
//
// The planner in core/FocusApproach.h, driven with no threads against a
// simulated rig: a disc whose half-flux diameter goes as
// sqrt(h0^2 + (k d)^2) with defocus d, whose peak falls as 1/HFD^2 (its
// surface brightness at one exposure), frame-to-frame seeing noise, and a
// focuser knob whose slack sits between the step number and the mirror.
//
// What it must show, from the plan (docs/Phase198-Plan-Focus-And-Exposure.md,
// MVP2): it walks toward focus on HFD from thousands of steps out, either
// side; it turns round when it starts the wrong way; it stops a side where
// the disc fades or the focuser's travel ends; and it hands over only a
// position that REFINE can finish from (REFINE moves at most 100 steps and
// not at all inside half a zone, so within 133 steps on a 66-step zone),
// or refuses in words.
// Never a confident handover far from focus: that was 2026-12-05 23:36,
// when a sweep moved focus 1,299 steps the wrong way.
#include "core/FocusApproach.h"
#include <cmath>
#include <cstdio>
#include <random>
#include <string>
using namespace raduk::core;

static int g_fail = 0;
static void Check(bool ok, const char* what, const std::string& detail = "") {
    std::printf("  [%s] %-70s %s\n", ok ? "PASS" : "FAIL", what, detail.c_str());
    if (!ok) ++g_fail;
}
static std::string N(double v, int dp = 0) { char b[48]; std::snprintf(b, sizeof b, "%.*f", dp, v); return b; }

constexpr int kZone = 66;

struct Rig {
    int    focus = 0;          // the mirror's focus, in optical steps
    double h0 = 150.0;         // HFD in focus, px (Jupiter on this rig is about 160 px across)
    double k = 0.15;           // HFD growth, px a step far out (blur 0.2 px a step, annulus factor)
    double kAbove = 1.0;       // the growth above focus over the growth below (an SCT's intra and extra differ)
    double peak0 = 180.0;      // the peak in focus at the standard exposure
    double noise = 0.02;       // frame-to-frame HFD scatter, relative
    int    slack = 0;          // the knob's slack, steps
    int    takeup = 400;       // the routine's take-up
    int    frames = 8;
    double wildEvery = 0;      // one frame in N reads a wild HFD (a cloud wisp, a lost centroid)
    bool   noDisc = false;     // nothing in the frame at all
    int    lo = -100000, hi = 100000;   // the focuser's travel
    unsigned seed = 1;
};

struct Sim {
    Rig r;
    std::mt19937 rng;
    double optic = 0;   // where the mirror is (steps)
    int    pos = 0;     // the step number
    int    travelled = 0;
    explicit Sim(const Rig& rig, int start, int foundFrom) : r(rig), rng(rig.seed) {
        pos = start;
        // The owner's last move came from foundFrom's side: slack taken up that way.
        optic = start - foundFrom * (r.slack / 2.0);
    }
    void MoveTo(int to) {
        travelled += std::abs(to - pos);
        const double half = r.slack / 2.0;
        if (to > pos) { if (to > optic + half) optic = to - half; }
        else if (to < pos) { if (to < optic - half) optic = to + half; }
        pos = to;
    }
    double Hfd(double o) const {
        const double d = o - r.focus;
        const double k = d > 0 ? r.k * r.kAbove : r.k;
        return std::sqrt(r.h0 * r.h0 + k * k * d * d);
    }
    approach::Point Look(int dir) {
        std::normal_distribution<double> g(0.0, 1.0);
        std::uniform_real_distribution<double> u(0.0, 1.0);
        std::vector<double> h;
        std::vector<int> pk;
        for (int i = 0; i < r.frames; ++i) {
            if (r.noDisc) { h.push_back(0.0); pk.push_back(3); continue; }
            double v = Hfd(optic) * (1.0 + r.noise * g(rng));
            if (r.wildEvery > 0 && u(rng) < 1.0 / r.wildEvery) v *= 0.3 + 2.5 * u(rng);
            const double p = (std::min)(255.0, r.peak0 * std::pow(r.h0 / Hfd(optic), 2.0) * (1.0 + 0.05 * g(rng)));
            h.push_back(v);
            pk.push_back((int)std::lround(p));
        }
        return approach::MeasurePoint(pos, dir, h, pk, 12);
    }
};

struct Outcome {
    approach::Kind kind = approach::Kind::Refuse;
    std::string why;
    int handover = 0;
    double err = 0;          // the mirror's error from focus once reached the final way, steps
    int points = 0, passes = 0, fine = 0, travelled = 0;
};

static approach::Config Cfg(const Rig& r, int start) {
    approach::Config c;
    c.zone = kZone;
    c.finalDir = +1;
    c.minBound = (std::max)(r.lo, start - 12000);
    c.maxBound = (std::min)(r.hi, start + 12000);
    return c;
}

static Outcome Run(const Rig& r, int start, int foundFrom = +1, approach::Config* cfgOut = nullptr) {
    Sim s(r, start, foundFrom);
    approach::Config c = Cfg(r, start);
    if (cfgOut) c = *cfgOut;
    approach::Planner pl(c, start);
    for (int guard = 0; guard < 200 && !pl.Finished(); ++guard) {
        const approach::Action a = pl.Next();
        if (a.newPass) s.MoveTo((std::max)(c.minBound, (std::min)(c.maxBound, a.pos - a.dir * r.takeup)));
        s.MoveTo(a.pos);
        pl.Report(s.Look(a.dir));
    }
    Outcome o;
    o.kind = pl.Next().kind;
    o.why = pl.Next().why;
    o.points = (int)pl.Points().size();
    o.passes = pl.Passes();
    o.fine = pl.FinePasses();
    if (o.kind == approach::Kind::Done) {
        o.handover = pl.Next().pos;
        // The routine reaches it the final way, after a take-up.
        s.MoveTo(o.handover - r.takeup);
        s.MoveTo(o.handover);
        o.err = s.optic - r.focus;
    }
    o.travelled = s.travelled;
    return o;
}

static std::string Say(const Outcome& o) {
    return std::string(approach::KindName(o.kind)) + ", err " + N(o.err) + " steps, " + std::to_string(o.points) +
           " points, " + std::to_string(o.passes) + " passes (" + std::to_string(o.fine) + " fine): " + o.why;
}

int main() {
    std::printf("focus_approach: focusing a disc from far out on HFD (phase 198.5)\n");
    // Where REFINE can finish from: it moves at most 100 steps once
    // (refineCap) and does not move inside half a zone, so a handover up
    // to 100 + 33 steps out ends inside half a zone of focus.
    const double reach = 100 + kZone / 2;

    // ── MeasurePoint ──────────────────────────────────────────────
    {
        const approach::Point p = approach::MeasurePoint(100, 1, {200, 202, 198, 201, 199, 0, 0, 200}, {90, 91, 92, 90}, 12);
        Check(p.ok && std::fabs(p.hfd - 200) < 1.5 && p.frames == 6, "a point: median HFD over the frames that measured one",
              N(p.hfd, 1) + " px from " + std::to_string(p.frames) + " frames");
        const approach::Point f = approach::MeasurePoint(100, 1, {600, 610, 590}, {8, 9, 8}, 12);
        Check(!f.ok && f.why.find("faded") != std::string::npos, "a peak under the floor is a faded disc", f.why);
        const approach::Point z = approach::MeasurePoint(100, 1, {0, 0, 300, 0}, {}, 12);
        Check(!z.ok && z.why.find("no disc") != std::string::npos, "fewer than three HFDs is no disc", z.why);
    }

    // ── The cases ────────────────────────────────────────────────
    {
        Rig r; r.focus = 2500; r.seed = 3;
        const Outcome o = Run(r, 0);
        Check(o.kind == approach::Kind::Done && std::fabs(o.err) <= reach,
              "Jupiter 2,500 steps below focus: hands over within REFINE's reach", Say(o));
        Check(o.passes <= 3, "  ... walking toward it, no turn needed", std::to_string(o.passes) + " passes");
    }
    {
        Rig r; r.focus = -2500; r.seed = 4;
        const Outcome o = Run(r, 0);
        Check(o.kind == approach::Kind::Done && std::fabs(o.err) <= reach,
              "Jupiter 2,500 steps above focus: turns round and hands over", Say(o));
    }
    {
        Rig r; r.focus = 30; r.seed = 5;
        const Outcome o = Run(r, 0);
        Check(o.kind == approach::Kind::Done && std::fabs(o.err) <= reach,
              "already near focus: a short look, then the same handover", Say(o));
    }
    {
        Rig r; r.focus = 2200; r.slack = 600; r.takeup = 900; r.seed = 6;
        const Outcome o = Run(r, 0, -1);
        Check(o.kind == approach::Kind::Done && std::fabs(o.err) <= reach,
              "600 steps of knob slack, found from above: still within reach", Say(o));
    }
    {
        Rig r; r.focus = -2200; r.slack = 600; r.takeup = 900; r.seed = 7;
        const Outcome o = Run(r, 0, +1);
        Check(o.kind == approach::Kind::Done && std::fabs(o.err) <= reach,
              "600 steps of slack, wrong way first: the fine pass travels the final way", Say(o));
    }
    {
        Rig r; r.noDisc = true;
        const Outcome o = Run(r, 0);
        Check(o.kind == approach::Kind::Refuse && o.points == 1 && o.why.find("LOCATE") != std::string::npos,
              "no disc where it starts: refuses at once and says LOCATE", o.why);
    }
    {
        Rig r; r.focus = 7000; r.seed = 8;   // HFD ~1,050 px there: peak 180 x (150/1050)^2 = 4
        const Outcome o = Run(r, 0);
        Check(o.kind == approach::Kind::Refuse && o.points == 1 && o.why.find("faded") != std::string::npos,
              "so far out the disc has faded below the floor: refuses at once", o.why);
    }
    {
        Rig r; r.focus = 3000; r.hi = 1500; r.seed = 9;   // focus beyond the focuser's end
        const Outcome o = Run(r, 0);
        Check(o.kind == approach::Kind::Refuse && o.why.find("still falling") != std::string::npos,
              "focus beyond the travel limit: refuses, never hands over the end", o.why);
    }
    {
        Rig r; r.focus = -3200; r.seed = 10;   // final way (+) walks away: it fades, then it turns
        const Outcome o = Run(r, 0);
        Check(o.kind == approach::Kind::Done && std::fabs(o.err) <= reach,
              "the first side fades or grows: turns, and still hands over", Say(o));
    }
    {
        Rig r; r.focus = 1500; r.wildEvery = 6; r.noise = 0.03; r.seed = 11;
        const Outcome o = Run(r, 0);
        Check(o.kind == approach::Kind::Done && std::fabs(o.err) <= reach,
              "one frame in six wild, 3% seeing: the medians hold", Say(o));
    }
    {
        // A star at its standard exposure (core at 20-40% in focus,
        // profiles/FocusPreset.h) spreads its light over (HFD/4)^2 times
        // the area: 600 steps out its peak is well under the floor. The
        // fixed exposure costs range on a point source, and it says so.
        Rig r; r.focus = 600; r.h0 = 4.0; r.k = 0.15; r.peak0 = 90; r.seed = 12;
        const Outcome o = Run(r, 0);
        Check(o.kind == approach::Kind::Refuse && o.why.find("faded") != std::string::npos,
              "a star at its standard exposure, 600 steps out: faded, refuses", o.why);
    }
    {
        // A star bright enough to clip hard in focus (unclipped peak 400x
        // full scale): its donut 1,200 steps out still reads about 50.
        Rig r; r.focus = 1200; r.h0 = 4.0; r.k = 0.15; r.peak0 = 255.0 * 400; r.seed = 12;
        const Outcome o = Run(r, 0);
        Check(o.kind == approach::Kind::Done && std::fabs(o.err) <= reach,
              "a very bright star (HFD 4 px in focus) 1,200 steps out", Say(o));
    }
    {
        Rig r; r.focus = 2500; r.seed = 13; r.frames = 8;
        approach::Config c = Cfg(r, 0);
        c.maxPoints = 6;
        const Outcome o = Run(r, 0, +1, &c);
        Check(o.points <= 6 && o.kind != approach::Kind::Measure, "the measurement limit ends it",
              std::to_string(o.points) + " points: " + o.why);
        Check(o.kind == approach::Kind::Refuse || std::fabs(o.err) <= reach, "  ... and never with a handover out of reach", Say(o));
    }

    // ── Monte Carlo: where it starts, the slack, the seeing ────────
    // Starts 0 to 3,500 steps from focus either side (the disc fades past
    // about 3,700 on this model), slack 0 to 800, seeing 1-4%.
    {
        std::mt19937 rng(2026);
        std::uniform_int_distribution<int> off(-3500, 3500), sl(0, 800), from(0, 1);
        std::uniform_real_distribution<double> ns(0.01, 0.04);
        int done = 0, inReach = 0, wrong = 0, n = 300, refused = 0;
        double worst = 0, sumAbs = 0, pts = 0;
        int maxPts = 0;
        for (int i = 0; i < n; ++i) {
            Rig r;
            r.focus = off(rng);
            r.slack = sl(rng);
            r.takeup = r.slack + 300;
            r.noise = ns(rng);
            r.seed = 100 + i;
            const Outcome o = Run(r, 0, from(rng) ? 1 : -1);
            pts += o.points;
            maxPts = (std::max)(maxPts, o.points);
            if (o.kind == approach::Kind::Done) {
                ++done;
                sumAbs += std::fabs(o.err);
                worst = (std::max)(worst, std::fabs(o.err));
                if (std::fabs(o.err) <= reach) ++inReach;
                else std::printf("    out of reach: focus %d slack %d noise %.3f -> %s\n", r.focus, r.slack, r.noise, Say(o).c_str());
                if (std::fabs(o.err) > 3 * kZone) {
                    ++wrong;
                    std::printf("    far handover: focus %d slack %d noise %.3f -> %s\n", r.focus, r.slack, r.noise, Say(o).c_str());
                }
            } else {
                ++refused;
                std::printf("    refused: focus %d slack %d noise %.3f -> %s\n", r.focus, r.slack, r.noise, o.why.c_str());
            }
        }
        std::printf("    %d runs: %d handed over (%d within %.0f steps, mean |error| %.0f, worst %.0f), %d refused; "
                    "%.1f points a run, %d at most\n",
                    n, done, inReach, reach, done ? sumAbs / done : 0.0, worst, refused, pts / n, maxPts);
        Check(done >= n * 95 / 100, "Monte Carlo: hands over on at least 95% of starts", std::to_string(done) + " of " + std::to_string(n));
        // 2,700 runs over nine seeds while tuning (2026-12-14): one handover
        // outside 133 steps (154), none outside 3 zones.
        Check(inReach >= done * 99 / 100, "Monte Carlo: at least 99% of handovers within REFINE's reach",
              std::to_string(inReach) + " of " + std::to_string(done));
        Check(wrong == 0, "Monte Carlo: no handover more than 3 zones off", std::to_string(wrong));
    }

    // ── Near focus: starts within 300 steps ─────────────────────────
    // The flat bottom of the HFD curve, where the fit's error is widest.
    // With the handover at one zone's 1-sigma, about 1 in 70 of these fell
    // outside REFINE's reach, and the emulated routine missed on master
    // (2026-12-14). Half a zone: about 1 in 600, a few more refusals.
    {
        std::mt19937 rng(2027);
        std::uniform_int_distribution<int> off(-300, 300), sl(0, 800), from(0, 1);
        std::uniform_real_distribution<double> ns(0.01, 0.04);
        int done = 0, inReach = 0, refused = 0, n = 600;
        double worst = 0;
        for (int i = 0; i < n; ++i) {
            Rig r;
            r.focus = off(rng);
            r.slack = sl(rng);
            r.takeup = r.slack + 300;
            r.noise = ns(rng);
            r.seed = 7000 + i;
            const Outcome o = Run(r, 0, from(rng) ? 1 : -1);
            if (o.kind == approach::Kind::Done) {
                ++done;
                worst = (std::max)(worst, std::fabs(o.err));
                if (std::fabs(o.err) <= reach) ++inReach;
                else std::printf("    near, out of reach: focus %d slack %d noise %.3f -> %s\n", r.focus, r.slack, r.noise, Say(o).c_str());
            } else {
                ++refused;
            }
        }
        std::printf("    near focus, %d runs: %d handed over (%d within %.0f steps, worst %.0f), %d refused\n",
                    n, done, inReach, reach, worst, refused);
        Check(refused <= n * 2 / 100, "near focus: refuses on at most 2% of starts", std::to_string(refused) + " of " + std::to_string(n));
        Check(inReach >= done * 995 / 1000, "near focus: at least 99.5% of handovers within REFINE's reach",
              std::to_string(inReach) + " of " + std::to_string(done));
    }

    // ── Lopsided: the defocused image grows faster on one side ─────
    // An SCT's inside and outside of focus are not mirror images
    // (spherical aberration). A 25% difference in slope bends the HFD^2
    // parabola; how far does that move the handover?
    {
        std::mt19937 rng(77);
        std::uniform_int_distribution<int> off(-3000, 3000);
        double worst = 0;
        int done = 0, inReach = 0, n = 100;
        for (int i = 0; i < n; ++i) {
            Rig r;
            r.focus = off(rng);
            r.kAbove = (i % 2) ? 1.25 : 0.8;
            r.seed = 500 + i;
            const Outcome o = Run(r, 0);
            if (o.kind != approach::Kind::Done) continue;
            ++done;
            worst = (std::max)(worst, std::fabs(o.err));
            if (std::fabs(o.err) <= reach) ++inReach;
            else std::printf("    lopsided out of reach: focus %d kAbove %.2f -> %s\n", r.focus, r.kAbove, Say(o).c_str());
        }
        std::printf("    lopsided by 25%%: %d of %d handed over, %d within reach, worst %.0f steps\n", done, n, inReach, worst);
        Check(done >= n * 90 / 100 && inReach == done, "slopes 25% different either side: still within REFINE's reach",
              std::to_string(inReach) + " of " + std::to_string(done) + ", worst " + N(worst));
    }

    std::printf("%s (%d failed)\n", g_fail ? "FAILED" : "all passed", g_fail);
    return g_fail ? 1 : 0;
}
