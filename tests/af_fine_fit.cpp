// ============================================================
//  The fine pass's statistics, 2026-12-13 (core/FocusFineFit.h)
//
//  1. Batches: a point's standard error from the scatter of its batches,
//     never below the independent-frames figure.
//  2. The asymmetric Lorentzian with a floor: finds the peak of a
//     lopsided curve that a symmetric fit misses, with an error bar that
//     holds the truth about as often as a 1-sigma bar should.
//  3. The confidence gates, the fallback to the 161.4 fit, the zone cap.
//  4. The error in three parts, in words.
//  5. REFINE's points scored from batches (FocusRefine.h).
//  6. The routine: batches, the zone cap and AutofocusVerifyAlways, on a
//     synthetic focuser and feed.
// ============================================================

#define RADUK_EMULATOR 1
#include "core/AutofocusRoutine.h"

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <string>
#include <thread>

using namespace raduk::core;

static int g_fail = 0;
static void Check(bool ok, const char* what, const std::string& detail = "") {
    std::printf("  [%s] %s%s%s\n", ok ? "PASS" : "FAIL", what, detail.empty() ? "" : "  -- ", detail.c_str());
    if (!ok) ++g_fail;
}
static std::string N(double v, int dp = 0) { char b[40]; std::snprintf(b, 40, "%.*f", dp, v); return b; }
static void Ms(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }

// The edge metric's curve: a floor plus a Lorentzian, its half width hw
// below the peak and hw*(1+asym)/(1-asym) above.
static double Edge(double x, double x0, double hw, double asym, double floor0) {
    const double d = x - x0, w = d < 0 ? hw * (1.0 - asym) : hw * (1.0 + asym);
    return floor0 + (1.0 - floor0) / (1.0 + (d / w) * (d / w));
}

static constexpr int kFocus = 167300;
struct Out { bool done = false; AFResult res; int end = 0; std::vector<std::string> log; };
static Out Focus(int batches, int zoneSteps, bool verifyAlways, unsigned seed) {
    EAFFocuser f; f.Open(0);
    AutofocusRoutine af;
    af.SetFocuser(&f);
    AutofocusParams p;
    p.settleMs = 30;
    p.backlash = 0;
    p.fineStage = true;
    p.fineBatches = batches;
    p.fineBatchGapMs = 20;
    p.refineZoneSteps = zoneSteps;
    p.verifyAlways = verifyAlways;
    af.SetParams(p);
    Out out;
    std::mutex lm;
    af.SetLogger([&](const char* s) { std::lock_guard<std::mutex> lk(lm); out.log.push_back(s); });
    std::atomic<bool> done{false}, feed{true};
    af.SetOnComplete([&](AFResult r) { out.res = r; done.store(true); });
    std::mt19937 rng(seed);
    std::thread feeder([&] {
        std::normal_distribution<double> seeing(1.0, 0.05);
        while (feed.load()) {
            const double d = (f.GetOpticalPosition() - kFocus) / 1800.0;
            af.SubmitSharpness((float)((6.0 + 235.0 / (1.0 + d * d)) * (1.0 + 0.02 * (seeing(rng) - 1.0) / 0.05)), true, 120);
            for (int k = 0; k < 3; ++k) {
                if (af.WantsFastScores())
                    af.SubmitFastScore((float)(60.0 * Edge(f.GetOpticalPosition(), kFocus, 90.0, 0.2, 0.05) * seeing(rng)));
                Ms(5);
            }
        }
    });
    af.Start(f.GetPosition());
    for (int i = 0; i < 40000 && !done.load(); ++i) Ms(10);   // a wait, not a tolerance
    out.done = done.load();
    feed.store(false);
    feeder.join();
    out.end = f.GetOpticalPosition();
    f.Close();
    return out;
}
static bool Logged(const Out& o, const char* what) {
    for (const auto& s : o.log) if (s.find(what) != std::string::npos) return true;
    return false;
}

int main() {
    std::printf("The fine pass's statistics (2026-12-13)\n");
    CoreLogHook() = [](const char*) {};
    std::mt19937 rng(7);
    std::normal_distribution<double> g(0.0, 1.0);

    std::printf("\n1. Batches\n");
    {
        // Independent frames: the batch figure and the independent figure agree roughly.
        std::vector<float> fr; std::vector<int> b;
        for (int k = 0; k < 20; ++k) { fr.push_back((float)(1.0 + 0.03 * g(rng))); b.push_back(k / 5); }
        const BatchedPoint p = ScoreBatched(fr, b, 0.75f);
        Check(p.ok && p.frames == 20 && p.batches == 4, "20 frames in 4 batches", N(p.batches));
        Check(p.se >= p.seIid, "the error is never below the independent-frames figure");
        // Correlated: each batch shares one seeing offset.
        std::vector<float> cf;
        for (int bb = 0; bb < 4; ++bb) { const double off = 0.08 * g(rng); for (int k = 0; k < 5; ++k) cf.push_back((float)(1.0 + off + 0.005 * g(rng))); }
        const BatchedPoint c = ScoreBatched(cf, b, 0.75f);
        Check(c.se > 2.0 * c.seIid, "frames that share their seeing: the batches see the error the frames hide",
              N(c.se, 4) + " against " + N(c.seIid, 4));
        const BatchedPoint one = ScoreBatched(fr, {}, 0.75f);
        Check(one.ok && one.batches == 4, "one burst: cut into four blocks");
        Check(std::fabs(one.median - ScorePercentile(fr, 0.5f)) < 1e-6, "and the median is kept beside the score");
        Check(!ScoreBatched({1.0f, 2.0f}, {}, 0.75f).ok, "two frames: no score");
    }

    std::printf("\n2. The asymmetric Lorentzian\n");
    {
        // Noiseless, lopsided, with a floor: the peak found to within a step.
        std::vector<double> x, y, w;
        for (int k = 0; k < 7; ++k) { x.push_back(-264 + 88 * k); y.push_back(Edge(x.back(), 23.0, 70.0, 0.3, 0.08)); w.push_back(1e6); }
        const AsymFit a = FitAsymLorentz(x, y, w, 26, 700);
        Check(a.ok && std::fabs(a.vertex - 23.0) <= 2.0, "a 30% lopsided curve with a floor: the peak within 2 steps",
              N(a.vertex - 23.0, 1));
        Check(a.wR > a.wL, "and the wider side is the upper one", N(a.wL) + " / " + N(a.wR));
        // The symmetric 161.4 fit on the same points is pulled toward the wide side.
        std::vector<int> pi; std::vector<float> pf;
        for (int k = 0; k < 7; ++k) { pi.push_back((int)x[(size_t)k]); pf.push_back((float)y[(size_t)k]); }
        const FinePeak old = FitFinePeak(pi, pf);
        Check(old.ok && std::fabs(old.pos - 23.0) > std::fabs(a.vertex - 23.0) + 3.0,
              "where the 161.4 fit is pulled toward the wide side", N(old.pos - 23.0, 1));
        // Coverage: 300 noisy passes, the 1-sigma bar holds the truth 50-85% of the time.
        std::uniform_real_distribution<double> U(0.0, 1.0);
        int in = 0, n = 0;
        for (int t = 0; t < 300; ++t) {
            const double x0 = -60 + 120 * U(rng), hw = 50 + 80 * U(rng), as = -0.3 + 0.6 * U(rng), f0 = 0.02 + 0.1 * U(rng);
            const double sig = 0.01 + 0.03 * U(rng);
            std::vector<double> yy, ww;
            for (int k = 0; k < 7; ++k) {
                const double s = Edge(x[(size_t)k], x0, hw, as, f0), se = sig * s / std::sqrt(20.0);
                yy.push_back(s + se * g(rng)); ww.push_back(1.0 / (se * se));
            }
            const AsymFit f = FitAsymLorentz(x, yy, ww, 26, 700);
            if (!f.ok) continue;
            ++n;
            if (std::fabs(f.vertex - x0) <= f.sigma) ++in;
        }
        Check(n > 250, "nearly every pass fits", N(n));
        Check(in > 0.5 * n && in < 0.85 * n, "the 1-sigma bar holds the true peak about as often as it should",
              N(100.0 * in / (std::max)(1, n)) + "%");
        std::vector<double> x3{0, 100, 200}, y3{1, 2, 1}, w3{1, 1, 1};
        Check(!FitAsymLorentz(x3, y3, w3, 10, 500).ok, "fewer than five points: no fit");
    }

    std::printf("\n3. Gates, fallback, span\n");
    {
        std::vector<int> pos; for (int k = 0; k < 7; ++k) pos.push_back(1000 + 88 * k);
        auto pts = [&](double x0, double noise) {
            std::vector<BatchedPoint> v;
            for (int p : pos) {
                std::vector<float> fr; std::vector<int> b;
                for (int k = 0; k < 20; ++k) { fr.push_back((float)(Edge(p, x0, 90, 0.1, 0.05) * (1.0 + noise * g(rng)))); b.push_back(k / 5); }
                v.push_back(ScoreBatched(fr, b, 0.75f));
            }
            return v;
        };
        const FineFit good = FitFineConfident(pos, pts(1270, 0.02));
        Check(good.ok && good.confident && std::string(good.method) == "asymmetric Lorentzian" &&
              std::fabs(good.pos - 1270) < 20, "a clean pass: confident, asymmetric fit, on the peak",
              N(good.pos - 1270, 1) + " +/- " + N(good.sigma, 1));
        const FineFit noisy = FitFineConfident(pos, pts(1270, 0.6));
        Check(noisy.ok && (!noisy.confident || noisy.profileSigma <= 44), "a hopeless one is not called confident with a wide bar",
              noisy.confident ? "confident" : noisy.why);
        const FineFit edge = FitFineConfident(pos, pts(900, 0.02));
        Check(!edge.bracketed && edge.bestIndex == 0, "a peak beyond the span: not bracketed, the end point named");
        Check(CapFineSpanToZone(1200, 66) == 528 && CapFineSpanToZone(100, 66) == 264 && CapFineSpanToZone(1200, 0) == 1200,
              "the span: at most 8 zones, at least 4, unchanged with no zone");
    }

    std::printf("\n4. The error in three parts\n");
    {
        FocusUncertainty u;
        u.statSteps = 6;
        const std::string t = u.Text();
        Check(t.find("statistical +/-6 steps") != std::string::npos && t.find("mechanical not measured") != std::string::npos &&
              t.find("4.06 um a step +/-17%") != std::string::npos, "unmeasured parts are said to be unmeasured", t);
        u.mechSteps = 8;
        Check(std::fabs(u.CombinedSteps() - 10.0) < 1e-9, "statistical and mechanical combine in quadrature, 6 and 8 to 10");
        u.umRel = -1;
        Check(u.Text().find("uncertainty not recorded") != std::string::npos, "a calibrated figure with no recorded error says so");
        u.stat95Steps = 13;
        Check(u.Text().find("statistical +/-6 steps (68%; +/-13 at 95%)") != std::string::npos,
              "the bar names what it covers: 68%, and the 95% bar beside it", u.Text());
    }

    std::printf("\n4b. What the bar covers (2026-12-14)\n");
    {
        // sigma = sqrt((profile/2)^2 + (spacing/10)^2), sigma95 = 2.2 sigma.
        Check(std::fabs(FineBar68(16.0, 60.0) - 10.0) < 1e-9, "a profile of 16 steps at a spacing of 60: 8 and 6 in quadrature, 10");
        Check(std::fabs(FineBar68(0.5, 88.0) - std::sqrt(0.0625 + 77.44)) < 1e-9,
              "a profile at its floor still carries a tenth of the spacing");
        std::vector<int> pos; for (int k = 0; k < 7; ++k) pos.push_back(1000 + 88 * k);
        std::vector<BatchedPoint> pts;
        for (int p : pos) {
            std::vector<float> fr; std::vector<int> b;
            for (int k = 0; k < 20; ++k) { fr.push_back((float)(Edge(p, 1270, 90, 0.1, 0.05) * (1.0 + 0.02 * g(rng)))); b.push_back(k / 5); }
            pts.push_back(ScoreBatched(fr, b, 0.75f));
        }
        const FineFit f = FitFineConfident(pos, pts);
        Check(f.confident && std::fabs(f.sigma - FineBar68(f.profileSigma, 88.0)) < 1e-9 &&
              std::fabs(f.sigma95 - kFineBar95 * f.sigma) < 1e-9 && f.spacing == 88.0,
              "a confident fit reports the calibrated 68% bar and the 95% one",
              N(f.profileSigma, 1) + " -> " + N(f.sigma, 1) + ", " + N(f.sigma95, 1));
        Check(f.profileSigma <= kFineConfidentFrac * 88.0, "and its confidence still reads the profile alone");
    }

    std::printf("\n5. REFINE's points from batches\n");
    {
        std::vector<double> fr; std::vector<int> b;
        // Fixed batch offsets (2026-12-14). With drawn ones this check was
        // a coin toss: when the frames cluster by batch, the batch error is
        // about sqrt(20/4) times the frame-by-frame one, so the weight falls
        // to about 4/20 = 0.2 of it, which was the threshold itself. It
        // failed under MSVC's normal distribution once the sections above
        // took more draws. These offsets give about 0.26; the check asks
        // for a clear fall, under 0.4.
        const double offs[4] = {-0.15, 0.05, -0.05, 0.15};
        for (int bb = 0; bb < 4; ++bb) { const double off = offs[bb]; for (int k = 0; k < 5; ++k) { fr.push_back(1.0 + off + 0.005 * g(rng)); b.push_back(bb); } }
        const refine::PointScore a = refine::ScorePoint(fr), c = refine::ScorePointBatched(fr, b);
        Check(a.ok && c.ok && c.score == a.score, "the score is ScorePoint's");
        Check(c.weight < 0.4 * a.weight, "the weight falls when the batches disagree", N(c.weight, 0) + " against " + N(a.weight, 0));
        const std::vector<int> none;
        Check(refine::ScorePointBatched(fr, none).weight == a.weight, "with no batches it is ScorePoint unchanged");
    }

    std::printf("\n6. The routine\n");
    {
        double worst = 0; int conf = 0, three = 0, batched = 0, capped = 0;
        for (unsigned seed : {11u, 12u}) {
            const Out r = Focus(4, 66, false, seed);
            if (!r.done || !r.res.success) { Check(false, "autofocus finishes", r.res.message); continue; }
            worst = (std::max)(worst, (double)std::abs(r.end - kFocus));
            // AF_FINE_FIT_LOG=1 prints one run's log: the sample in wiki/Autofocus.md.
            if (seed == 11u && std::getenv("AF_FINE_FIT_LOG"))
                for (const auto& l : r.log) std::printf("    | %s\n", l.c_str());
            if (r.res.fineConfident) ++conf;
            if (r.res.uncertainty.find("statistical") != std::string::npos) ++three;
            if (Logged(r, "4 batches")) ++batched;
            if (Logged(r, "held to")) ++capped;
        }
        Check(worst <= 30, "batches and the zone cap: on focus", "worst " + N(worst) + " steps");
        Check(conf == 2 && three == 2, "confident, with the error in three parts on the result");
        Check(batched == 2 && capped == 2, "the frames came in batches and the span was held to the zone cap");
        const Out v = Focus(1, 0, true, 13);
        Check(v.done && v.res.success && Logged(v, "AutofocusVerifyAlways"),
              "AutofocusVerifyAlways: the same-sky A/B runs after a good sweep, and keeps it", v.res.message);
        const Out nv = Focus(1, 0, false, 13);
        Check(nv.done && nv.res.success && !Logged(nv, "Re-measured start"), "without it, a good sweep runs no A/B");
    }

    std::printf("\n%s\n", g_fail ? "FAILED" : "af_fine_fit: all passed");
    return g_fail ? 1 : 0;
}
