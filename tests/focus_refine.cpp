// tests/focus_refine.cpp -- phase 198.0: focus and exposure as one feature
//
// The pure arithmetic of REFINE and the in-run keeper (core/FocusRefine.h),
// including the 2026-12-05/06 night's numbers:
//   - 23:36, RUNS' wide sweep: out-and-back means with one 98% point among
//     3.5-5.7%, the fit at 184075 against the HFD^2 cross-check at 180721,
//     and the planet's peak falling from ~165 to ~50 across the sweep.
//   - 04:25-04:28, the owner's hand focus: moves under 100 steps.
#include "core/FocusRefine.h"

#include <cmath>
#include <cstdio>
#include <random>
#include <string>
#include <vector>

using namespace raduk::core::refine;

static int g_fail = 0;
#define CHECK(cond, ...) do { if (!(cond)) { ++g_fail; std::printf("FAIL %s:%d: ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

// A planet's edge score against focus offset, in zones: a Lorentzian-ish
// peak that is close to a parabola within a zone or two.
static double TrueScore(double offsetSteps, double zone) {
    const double u = offsetSteps / (2.5 * zone);
    return 0.020 / (1.0 + u * u);
}

static std::vector<double> Frames(std::mt19937& rng, double mean, int n, double relNoise, int spikes = 0) {
    std::normal_distribution<double> g(0.0, relNoise * mean);
    std::vector<double> f;
    for (int i = 0; i < n; ++i) f.push_back((std::max)(1e-6, mean + g(rng)));
    for (int i = 0; i < spikes && i < n; ++i) f[i] = mean * 12.0;
    return f;
}

static void TestZone() {
    const Zone m = ResolveZone(10.0, 0, 0);
    CHECK(std::fabs(m.fullUm - 268.4) < 0.5, "f/10 full zone %.1f um", m.fullUm);
    CHECK(m.steps >= 60 && m.steps <= 70, "mechanical zone %d steps", m.steps);
    CHECK(m.source == "mechanical estimate", "source %s", m.source.c_str());
    CHECK(m.Half() == m.steps / 2, "half");
    const Zone r = ResolveZone(10.0, 0, 120);
    CHECK(r.steps == 120 && r.source == "rig.ini FocusZoneSteps", "rig %d %s", r.steps, r.source.c_str());
    const std::string ini =
        "[calibration 2026-11-20T05:00:00Z]\nok=1\ncritical_zone_steps=70\n\n"
        "[calibration 2026-11-21T05:00:00Z]\nok=0\ncritical_zone_steps=900\n\n"
        "[calibration 2026-11-22T05:00:00Z]\r\nok=1\r\ncritical_zone_steps=48\r\n\r\n"
        "[calibration 2026-11-23T05:00:00Z]\nok=1\nslack_steps=4000\n";
    CHECK(NewestCalibratedZone(ini) == 48, "newest ok zone %.0f", NewestCalibratedZone(ini));
    CHECK(NewestCalibratedZone("") == 0, "no file, no zone");
    const Zone c = ResolveZone(10.0, 48, 120);
    CHECK(c.steps == 48 && c.source == "calibration", "calibration first %d %s", c.steps, c.source.c_str());
}

static void TestScorePoint() {
    std::mt19937 rng(7);
    // Twenty frames, two of them spikes twelve times the rest.
    const auto f = Frames(rng, 0.010, 20, 0.05, 2);
    const PointScore p = ScorePoint(f);
    CHECK(p.ok, "scored");
    CHECK(p.dropped == 2, "two spikes dropped, got %d", p.dropped);
    CHECK(p.score > 0.010 && p.score < 0.0115, "best-quarter median %.5f (no spike in it)", p.score);
    CHECK(p.snr > 20, "snr %.1f", p.snr);
    // Too few frames.
    CHECK(!ScorePoint({0.01, 0.01}).ok, "two frames are not enough");
    // Identical frames: a zero MAD still gets a floor, and a 3x frame is a spike.
    const PointScore q = ScorePoint({0.01, 0.01, 0.01, 0.01, 0.05});
    CHECK(q.ok && q.dropped == 1 && q.spread > 0, "zero-MAD spike dropped=%d spread=%g", q.dropped, q.spread);
}

static void TestBand() {
    std::string why;
    CHECK(PeakInBand(200, 205), "same light");
    CHECK(!PeakInBand(50, 165, &why), "23:36: the sweep's dim end is out of band");
    CHECK(why.find("light changed") != std::string::npos, "why: %s", why.c_str());
    CHECK(!PeakInBand(240, 160), "brighter by half: out");
    CHECK(!PeakInBand(0, 160), "no peak");
}

static void TestFit() {
    std::mt19937 rng(11);
    const Zone z = ResolveZone(10.0, 0, 0);
    const int truth = 183600;
    // Trials: start up to 2 zones off, five probes one zone apart, 20
    // frames a point at 6% frame noise, one point in five carrying spikes.
    int ok = 0, within = 0, trials = 200;
    double worst = 0;
    for (int t = 0; t < trials; ++t) {
        std::uniform_int_distribution<int> off(-2 * z.steps, 2 * z.steps);
        const int start = truth + off(rng);
        std::vector<double> xs, ys, ws;
        for (int pos : RefineProbes(start, z.steps, +1)) {
            const auto fr = Frames(rng, TrueScore(pos - truth, z.steps), 20, 0.06, (rng() % 5 == 0) ? 2 : 0);
            const PointScore p = ScorePoint(fr);
            xs.push_back(pos); ys.push_back(p.score); ws.push_back(p.ok ? p.weight : 0.0);
        }
        const PeakFit f = FitPeakRobust(xs, ys, ws);
        if (!f.ok) continue;
        ++ok;
        const double e = std::fabs(f.vertex - truth);
        worst = (std::max)(worst, e);
        if (e < z.Half()) ++within;
    }
    // A start two zones off puts the peak at the probes' edge, where some
    // fits are rightly refused; most must fit, and those that fit must
    // land inside half a zone.
    CHECK(ok >= trials * 3 / 4, "fits %d of %d", ok, trials);
    CHECK(within >= ok * 95 / 100, "inside half a zone %d of %d (worst %.0f steps)", within, ok, worst);
    std::printf("fit: %d of %d fitted, %d inside half a zone (%d steps), worst %.0f steps\n", ok, trials, within, z.Half(), worst);

    // One wild point (a whole position spiked, as 23:36's 98%) does not carry
    // the fit: Huber weights it down.
    {
        std::vector<double> xs = {-130, -65, 0, 65, 130}, ys, ws(5, 1e6);
        for (double x : xs) ys.push_back(TrueScore(x - 20, 65));
        ys[4] = 0.2;   // ten times the peak, at the edge
        const PeakFit f = FitPeakRobust(xs, ys, ws);
        CHECK(!f.ok || std::fabs(f.vertex - 20) < 40, "outlier pulled the fit to %.0f (%s)", f.vertex, f.why.c_str());
    }
    // A monotone curve (focus beyond the probes) is refused.
    {
        std::vector<double> xs = {0, 65, 130, 195, 260}, ys = {1, 2, 3, 4, 5}, ws(5, 1.0);
        const PeakFit f = FitPeakRobust(xs, ys, ws);
        CHECK(!f.ok, "monotone refused");
    }
    // A peak beyond the span is refused.
    {
        std::vector<double> xs = {0, 65, 130}, ys, ws(3, 1e6);
        for (double x : xs) ys.push_back(TrueScore(x - 400, 65));
        const PeakFit f = FitPeakRobust(xs, ys, ws);
        CHECK(!f.ok, "peak outside refused: %s", f.why.c_str());
    }
}

static void TestMoveGate() {
    const Zone z = ResolveZone(10.0, 0, 0);   // ~66 steps
    PeakFit f; f.ok = true; f.sigma = 8;
    f.vertex = 1000 + 20;
    MoveDecision d = DecideMove(1000, f, z, 100, 0, 1 << 30);
    CHECK(!d.move, "20 steps is inside half a zone: %s", d.why.c_str());
    f.vertex = 1000 + 50;
    d = DecideMove(1000, f, z, 100, 0, 1 << 30);
    CHECK(d.move && d.target == 1050, "50 steps moves: %s", d.why.c_str());
    f.vertex = 1000 - 400;
    d = DecideMove(1000, f, z, 100, 0, 1 << 30);
    CHECK(d.move && d.capped && d.target == 900, "capped at 100: %d %s", d.target, d.why.c_str());
    f.vertex = 1000 + 50; f.sigma = 200;
    d = DecideMove(1000, f, z, 100, 0, 1 << 30);
    CHECK(!d.move, "uncertain fit refused: %s", d.why.c_str());
    PeakFit bad; bad.why = "no trusted point on one side of the peak";
    d = DecideMove(1000, bad, z, 100, 0, 1 << 30);
    CHECK(!d.move && d.why.find("one side") != std::string::npos, "refused fit: %s", d.why.c_str());
}

static void TestProbes() {
    const auto up = RefineProbes(1000, 65, +1);
    CHECK(up.size() == 5 && up.front() == 870 && up.back() == 1130, "ascending");
    const auto down = RefineProbes(1000, 65, -1);
    CHECK(down.front() == 1130 && down.back() == 870, "descending for an inward final");
    const auto edge = RefineProbes(50, 65, +1, 2, 0, 1 << 30);
    CHECK(edge.size() == 3 && edge.front() == 50, "bounded at 0: %zu", edge.size());
}

static void TestReproduce() {
    PointScore a; a.ok = true; a.score = 0.0200; a.spread = 0.0012; a.used = 5;
    PointScore b = a; b.score = 0.0203;
    CHECK(ReproducesBaseline(a, b), "same picture");
    // 04:25-04:28: the same step read 41% one way and 22% the other.
    b.score = 0.0200 * 22.0 / 41.0;
    std::string why;
    CHECK(!ReproducesBaseline(a, b, &why), "slack larger than the take-up is caught");
    CHECK(why.find("slack") != std::string::npos, "why: %s", why.c_str());
}

static void TestOldSweepGuards() {
    // 2026-12-05 23:37:38, "Out-and-back means".
    const std::vector<double> m = {5.64, 5.59, 5.66, 5.57, 5.23, 4.62, 3.85, 50.88, 3.63, 3.50, 3.67};
    const auto keep = DropSpikePoints(m);
    for (size_t i = 0; i < m.size(); ++i)
        CHECK(keep[i] == (i != 7), "point %zu (%.2f) keep=%d", i, m[i], (int)keep[i]);
    // A real peak with shoulders is not a spike.
    const std::vector<double> real = {3, 5, 9, 14, 9, 5, 3};
    for (bool k : DropSpikePoints(real)) CHECK(k, "a real peak kept");
    std::string why;
    CHECK(!CoarseAgree(184075, 180721, 600, &why), "23:37: fit and cross-check disagree by 3354");
    CHECK(why.find("disagree") != std::string::npos, "why: %s", why.c_str());
    CHECK(CoarseAgree(184075, 183500, 600), "within 1800 agrees");
    CHECK(CoarseAgree(167600, 168848, 600), "the emulator's good sweep (2.1 spacings) agrees");
    CHECK(CoarseAgree(184075, NAN, 600), "no cross-check: nothing to disagree with");
}

static void TestKeeperRules() {
    const Zone z = ResolveZone(10.0, 0, 0);
    KeeperConfig c;
    KeeperState s;
    KeeperStart(s, 10.0, 0);
    KeeperObs o; o.valid = true; o.scoreRatio = 0.97; o.scoreNoise = 0.02; o.peakRatio = 1.0;
    KeeperAction a = KeeperDecide(s, o, z, c);
    CHECK(a.kind == KeeperKind::None, "sharpness holds: %s", a.why.c_str());
    // Softened, no confident slope: micro-refine.
    o.scoreRatio = 0.80;
    a = KeeperDecide(s, o, z, c);
    CHECK(a.kind == KeeperKind::Refine, "no slope -> refine: %s", a.why.c_str());
    // Softened, but the light dropped too: cloud, not focus.
    o.peakRatio = 0.6;
    a = KeeperDecide(s, o, z, c);
    CHECK(a.kind == KeeperKind::None && a.why.find("light") != std::string::npos, "cloud: %s", a.why.c_str());
    o.peakRatio = 1.0;
    // Confident slope: -20 steps per C, cooled 3 C: predicts +60.
    c.slopeConfident = true; c.slopeStepsPerC = -20; c.slopeSigma = 3;
    KeeperPredict(s, c, 7.0, 1800);
    CHECK(std::fabs(s.x - 60) < 1e-6, "predicted %.1f", s.x);
    a = KeeperDecide(s, o, z, c);
    CHECK(a.kind == KeeperKind::Micro && a.steps == 30, "micro capped at 30: %d %s", a.steps, a.why.c_str());
    KeeperAfterMove(s, a.steps, 0.80, 0.90, 0.02);
    CHECK(!s.stopped && s.applied == 30 && s.dirLock == 1, "booked");
    // Prediction now points the other way: never reverse.
    s.x = -40;
    a = KeeperDecide(s, o, z, c);
    CHECK(a.kind == KeeperKind::None && a.why.find("reverses") != std::string::npos, "no reversal: %s", a.why.c_str());
    // Temperature predicts a move, sharpness holds: trust the picture.
    s.x = 130; o.scoreRatio = 0.98;
    a = KeeperDecide(s, o, z, c);
    CHECK(a.kind == KeeperKind::None && a.why.find("holds") != std::string::npos, "picture wins: %s", a.why.c_str());
    // The 100-step limit.
    s.applied = 100; o.scoreRatio = 0.7;
    a = KeeperDecide(s, o, z, c);
    CHECK(a.kind == KeeperKind::Stop, "limit: %s", a.why.c_str());
    // A move that made it worse stops the keeper.
    KeeperState w; KeeperStart(w, 10, 0);
    KeeperAfterMove(w, 20, 0.85, 0.70, 0.02);
    CHECK(w.stopped && w.stopWhy.find("not reversed") != std::string::npos, "stopped: %s", w.stopWhy.c_str());
    a = KeeperDecide(w, o, z, c);
    CHECK(a.kind == KeeperKind::None, "stays stopped");
    // Kalman: an observation pulls the state toward it by P/(P+R).
    KeeperState k; k.x = 0; k.P = 100;
    KeeperObserve(k, 50, 100);
    CHECK(std::fabs(k.x - 25) < 1e-9 && std::fabs(k.P - 50) < 1e-9, "kalman x=%.1f P=%.1f", k.x, k.P);
}

// A night: the tube cools 4 C over two hours, focus walks -18 steps per C
// (72 steps, more than a zone). Runs every 5 minutes; between runs the
// keeper looks. It must keep the picture near the baseline with micro
// moves only, never more than 100 steps net, never reversing.
static void TestKeeperNight() {
    std::mt19937 rng(3);
    const Zone z = ResolveZone(10.0, 0, 0);
    KeeperConfig c; c.slopeConfident = true; c.slopeStepsPerC = -18; c.slopeSigma = 3;
    KeeperState s; KeeperStart(s, 12.0, 0);
    int focuser = 0;          // relative to the baseline
    int moves = 0, maxMove = 0;
    double worstRatio = 1.0;
    std::normal_distribution<double> noise(0, 0.02);
    for (int min = 5; min <= 120; min += 5) {
        const double temp = 12.0 - 4.0 * min / 120.0;
        const double bestAt = -18.0 * (temp - 12.0);   // focus walks outward as it cools: +72 by the end
        KeeperPredict(s, c, temp, min * 60.0);
        KeeperObs o; o.valid = true; o.peakRatio = 1.0; o.scoreNoise = 0.02;
        o.scoreRatio = TrueScore(focuser - bestAt, z.steps) / TrueScore(0, z.steps) + noise(rng);
        worstRatio = (std::min)(worstRatio, o.scoreRatio);
        const KeeperAction a = KeeperDecide(s, o, z, c);
        if (a.kind == KeeperKind::Micro) {
            const double before = o.scoreRatio;
            focuser += a.steps;
            ++moves; maxMove = (std::max)(maxMove, std::abs(a.steps));
            const double after = TrueScore(focuser - bestAt, z.steps) / TrueScore(0, z.steps) + noise(rng);
            KeeperAfterMove(s, a.steps, before, after, 0.02);
        }
    }
    std::printf("keeper night: %d micro moves, largest %d, net %+d, worst picture %.0f%% of baseline, stopped=%d\n",
                moves, maxMove, s.applied, 100 * worstRatio, (int)s.stopped);
    CHECK(maxMove <= c.maxMove, "micro moves only");
    CHECK(std::abs(s.applied) <= c.maxFromBaseline, "net within 100");
    CHECK(s.applied > 0 && !s.stopped, "followed the drift outward: %+d", s.applied);
    CHECK(std::fabs(focuser - 72.0) <= z.steps, "ended within a zone of focus (%d vs 72)", focuser);
}

int main() {
    TestZone();
    TestScorePoint();
    TestBand();
    TestFit();
    TestMoveGate();
    TestProbes();
    TestReproduce();
    TestOldSweepGuards();
    TestKeeperRules();
    TestKeeperNight();
    if (g_fail) { std::printf("focus_refine: %d FAILED\n", g_fail); return 1; }
    std::printf("focus_refine: all passed\n");
    return 0;
}
