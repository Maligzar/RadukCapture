#pragma once
// ============================================================
// FocusFineFit.h -- the fine pass's statistics, confidence-aware (pure)
//
// 2026-12-13, from an outside review of the autofocus maths (ChatGPT,
// relayed by the owner) checked against the code and then against the
// Monte Carlo harness (tests/af_monte_carlo.cpp). What changes in the
// sweep's fine pass (phase 145/161.4):
//
//  1. Frames are scored in BATCHES spread over time, not one burst. The
//     render loop scores the newest frame at most every 33 ms
//     (app/AutofocusFeed.h): about 27 scores a second from a 215 fps ROI
//     (every 8th frame), 20 from a 20 fps full frame. A 20-frame burst
//     spans 0.7 to 1 s, inside one stretch of seeing:
//     consecutive scores share their seeing and are not 20 independent
//     readings. ScoreBatched takes the point's score over all its frames
//     (the configured percentile, unchanged) but its STANDARD ERROR from
//     the scatter of the batch-level values, the batch-means estimator for
//     a correlated series. With one burst, the burst is cut into four
//     consecutive blocks, which catches correlation shorter than a block
//     and is otherwise a lower bound.
//
//  2. The fit is an ASYMMETRIC LORENTZIAN WITH A FLOOR (FitAsymLorentz):
//     score = f + A / (1 + ((x - x0)/w)^2), w = wL below the peak and wR
//     above. An edge metric falls as 1/(w0^2 + k^2 d^2) with defocus d, a
//     Lorentzian; it never reaches zero (noise and the planet's own limb
//     leave a floor); and an SCT focused by moving its primary need not
//     blur the same way on both sides. Its error bar is the profile
//     likelihood of x0, so the uncertainty of the two widths is in it.
//     The harness tried the phase-198 weighted parabola through 1/score
//     first, as the review suggested: on symmetric curves it was the best
//     of all, but a floor and a 30% lopsided curve pulled it a third of a
//     zone toward the wide side and its success fell from 94% (the old
//     fit on the same capped span) to 72%. The asymmetric fit reached
//     96% (600 draws, seed 20261213), and its error bar
//     covered the true error about as often as an honest one should once
//     drift and the focuser's own scatter (which no statistical bar can
//     see) are taken out.
//     The curve's SHAPE is profiled too: score = f + A (1 + u^2)^-p with p
//     tried at 0.5, 1 and 2. A blurred limb's gradient energy falls about
//     as 1/w (p near 0.5), fine detail's as 1/w^4 (p near 2), and a real
//     planet lies between. A plain Lorentzian (p = 1) fitted to p = 2 curves
//     fell below the old fit (86% against 94%); profiling p brought it back
//     to 93%, and to 95% on p = 0.5 and 96% on p = 1 curves.
//     It is CONFIDENT only when its error bar is under half the spacing of
//     the points and its peak lies within one and a half spacings of the
//     best point. Otherwise the old fit (a parabola through the logarithm
//     of the points within half height, or three points) gives the
//     position and the result is flagged as lower confidence; with no fit
//     at all, the best point. The old shape-only test (a three-point
//     parabola that merely opens downward) no longer decides anything on
//     its own.
//
//  3. The span is capped by the critical focus zone: at most kFineMaxZones
//     zones (about 530 steps at 66), at least kFineMinZones. The coarse
//     curve's width alone was sized when a step was believed to be 0.5 um;
//     at 4.06 um the edge metric's curve is only about one to two zones
//     wide to half height.
//
//  4. The error is reported in three parts (FocusUncertainty): the fit's
//     statistical error, the mechanism's repeatability, and the relative
//     uncertainty of the step-to-micrometre figure. They are different
//     things and are not added into one number that looks like accuracy.
//
//  5. 2026-12-14: the error bar says what it covers. `sigma` is a 68%
//     bar (one standard deviation) and `sigma95` a 95% one, for the fit's
//     peak against true focus at the middle of the pass. The profile
//     interval alone (chi2 + s2) was nominally 68% but held the truth in
//     62% of runs at 1 sigma and 84% at 2 (1,500 draws, the harness):
//     too wide where it was wide and far too narrow where it was narrow
//     (37% at 1 sigma in its narrowest quarter). Its scale comes from a
//     reduced chi-square with one or two degrees of freedom (typically
//     about 12, so s about 3.5), and an error the residuals cannot show
//     (the probes' own landing scatter, focus drift during the pass, a
//     curve between the shapes tried) does not shrink with it. So
//         sigma   = sqrt( (profile / 2)^2 + (spacing / 10)^2 )
//         sigma95 = 2.2 sigma
//     fitted on two seeds of the harness (1,500 draws each: 0.58 and
//     0.088, 0.56 and 0.092, rounded) so each quarter of the profile's
//     range covers about 68%, and checked on a third seed and a 20 fps
//     full-frame camera (wiki Autofocus, section 15.2). It is calibrated
//     for the app's 7 points: with 9 it covers about 58/89%. The
//     confidence gate still reads the profile alone, so no position moves.
//
// Gated by tests/af_monte_carlo.cpp and tests/af_fine_fit.cpp.
// ============================================================

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "FocusDirection.h"   // ScorePercentile, FitFinePeak
#include "FocusRefine.h"      // Median, MadSigma
#include "FocusOptics.h"

namespace raduk::core {

inline constexpr int    kFineDefaultBlocks  = 4;     // blocks a burst is cut into for its error
inline constexpr double kFineConfidentFrac  = 0.5;   // vertex error under half a spacing
inline constexpr double kFineMaxZones       = 8.0;   // fine span cap, in focus zones
inline constexpr double kFineMinZones       = 4.0;   // and floor
inline constexpr double kFineMinWidthSpacings = 0.3; // the fit's widths: from 0.3 of the spacing
inline constexpr double kFineMaxWidthSpacings = 8.0; // to 8 spacings
// 2026-12-14: the reported bar (point 5 above). Calibrated against known
// truth in tests/af_monte_carlo.cpp; change them only with a new run there.
inline constexpr double kFineBarProfileScale  = 0.5;  // the profile's half-width, scaled
inline constexpr double kFineBarFloorSpacings = 0.1;  // a floor, a tenth of the spacing, in quadrature
inline constexpr double kFineBar95            = 2.2;  // the 95% bar over the 68% one
// The 68% bar from the profile's half-width and the points' spacing.
inline double FineBar68(double profileSigma, double spacing) {
    const double a = kFineBarProfileScale * (std::max)(0.0, profileSigma);
    const double b = kFineBarFloorSpacings * (std::max)(0.0, spacing);
    return std::sqrt(a * a + b * b);
}
// The shape exponents the fine fit profiles over (see FitAsymLorentz).
inline const std::vector<double>& FinePowers() { static const std::vector<double> p{0.5, 1.0, 2.0}; return p; }

// One fine point, scored.
struct BatchedPoint {
    bool   ok = false;
    double score = 0.0;    // the configured percentile over all frames (as before)
    double median = 0.0;   // the median over all frames: logged beside it, a diagnostic
    double se = 0.0;       // standard error of `score`, from the batches
    double seIid = 0.0;    // what the error would be if every frame were independent
    int    frames = 0;
    int    batches = 0;    // batches (or blocks) the error came from
};

// frames: the point's scores in time order. batchOf: each frame's batch
// (0, 1, ...), or empty for one burst, which is then cut into
// kFineDefaultBlocks consecutive blocks.
inline BatchedPoint ScoreBatched(const std::vector<float>& frames, const std::vector<int>& batchOf,
                                 float percentile) {
    BatchedPoint p;
    std::vector<float> all;
    for (float v : frames) if (std::isfinite(v) && v > 0.0f) all.push_back(v);
    p.frames = (int)all.size();
    if (p.frames < 3) return p;
    p.score  = ScorePercentile(all, percentile);
    p.median = ScorePercentile(all, 0.5f);

    // Batches: by label when given, else consecutive blocks.
    std::vector<std::vector<float>> groups;
    if (batchOf.size() == frames.size() && !batchOf.empty()) {
        int nb = 0;
        for (int b : batchOf) nb = (std::max)(nb, b + 1);
        groups.assign((size_t)(std::max)(nb, 1), {});
        for (size_t i = 0; i < frames.size(); ++i)
            if (std::isfinite(frames[i]) && frames[i] > 0.0f && batchOf[i] >= 0) groups[(size_t)batchOf[i]].push_back(frames[i]);
    } else {
        const int nb = (std::min)(kFineDefaultBlocks, p.frames / 3);
        groups.assign((size_t)(std::max)(nb, 1), {});
        for (int i = 0; i < p.frames; ++i) groups[(size_t)((long long)i * (long long)groups.size() / p.frames)].push_back(all[(size_t)i]);
    }
    std::vector<double> bv;
    for (auto& g : groups) if ((int)g.size() >= 2) bv.push_back(ScorePercentile(g, percentile));
    p.batches = (int)bv.size();

    // The independent-frames figure: the frames' robust sigma over sqrt(n).
    std::vector<double> ad(all.begin(), all.end());
    const double fsig = refine::MadSigma(ad, refine::Median(ad));
    p.seIid = fsig / std::sqrt((double)p.frames);

    double seBatch = 0.0;
    if (p.batches >= 2) {
        double m = 0.0;
        for (double v : bv) m += v;
        m /= (double)bv.size();
        double s2 = 0.0;
        for (double v : bv) s2 += (v - m) * (v - m);
        s2 /= (double)(bv.size() - 1);
        seBatch = std::sqrt(s2 / (double)bv.size());
    }
    // Never below the independent-frames figure, never below 0.5% of the
    // score: no reading of a seeing-limited planet is better than that.
    p.se = (std::max)({seBatch, p.seIid, 0.005 * p.score});
    p.ok = p.score > 0.0;
    return p;
}

// ── 2026-12-13: the asymmetric Lorentzian with a floor ─────────────
// score(x) = f + A (1 + ((x - x0) / w)^2)^-p, w = wL below x0 and wR above,
// p the shape exponent (1: a Lorentzian; see FinePowers()).
// For fixed x0, wL, wR, p the model is linear in f and A, solved by weighted
// least squares; x0 on a 1-step grid across the points (at most 400 of
// them), wL and wR on a logarithmic grid refined by golden section, p over
// the powers given. chi2(x0) minimised over the rest is the profile; the
// vertex is its minimum and its error bar where it rises by s2 (1 scaled
// by the reduced chi-square when that is over 1). Profile likelihood
// carries the uncertainty of the widths into the error bar, which a
// symmetric fit cannot: an asymmetric curve's centre of mass is not its
// peak.
struct AsymFit {
    bool ok = false;
    double vertex = 0, sigma = -1, wL = 0, wR = 0, floor = 0, amp = 0, chi2 = 0;
    double power = 1.0;   // the shape exponent the profile chose (1: a Lorentzian)
    double scale2 = 1.0;  // s2, the reduced chi-square when over 1, else 1 (logged)
    std::string why;
};
// powers: the shape exponents p tried, score = f + A (1 + u^2)^-p. {1} is
// the plain Lorentzian. With more than one, p is profiled like the widths
// and costs one more degree of freedom.
inline AsymFit FitAsymLorentz(const std::vector<double>& x, const std::vector<double>& y,
                              const std::vector<double>& w, double minWidth, double maxWidth,
                              const std::vector<double>& powers = {1.0}) {
    AsymFit r;
    const size_t n = (std::min)({x.size(), y.size(), w.size()});
    if (n < 5) { r.why = "fewer than five points"; return r; }
    double xmin = x[0], xmax = x[0];
    for (size_t i = 0; i < n; ++i) { xmin = (std::min)(xmin, x[i]); xmax = (std::max)(xmax, x[i]); }
    const int nw = 14;
    std::vector<double> widths;
    for (int k = 0; k < nw; ++k)
        widths.push_back(minWidth * std::pow(maxWidth / minWidth, (double)k / (nw - 1)));
    const int nx = (int)std::lround(xmax - xmin) + 1;
    const int stride = (std::max)(1, nx / 400);
    std::vector<double> prof;
    std::vector<double> xs;
    double best = 1e300; AsymFit bestFit;
    // chi2 for one x0, wL, wR, with f and A solved; fills f, A.
    double pw = powers.empty() ? 1.0 : powers[0];
    auto shape = [&](double u) { const double b = 1.0 / (1.0 + u * u); return pw == 1.0 ? b : std::pow(b, pw); };
    auto chiAt = [&](double x0, double wl, double wr, double* fOut, double* aOut) -> double {
        double Sw = 0, Sg = 0, Sgg = 0, Sy = 0, Sgy = 0;
        for (size_t i = 0; i < n; ++i) {
            const double d = x[i] - x0, u = d / (d < 0 ? wl : wr);
            const double g = shape(u);
            Sw += w[i]; Sg += w[i] * g; Sgg += w[i] * g * g; Sy += w[i] * y[i]; Sgy += w[i] * g * y[i];
        }
        const double det = Sw * Sgg - Sg * Sg;
        if (!(std::fabs(det) > 1e-300)) return 1e300;
        double A = (Sw * Sgy - Sg * Sy) / det;
        double f = (Sy - A * Sg) / Sw;
        if (f < 0) { f = 0; A = Sgy / Sgg; }   // a floor below zero means none
        if (!(A > 0)) return 1e300;
        double c = 0;
        for (size_t i = 0; i < n; ++i) {
            const double d = x[i] - x0, u = d / (d < 0 ? wl : wr);
            const double e = y[i] - (f + A * shape(u));
            c += w[i] * e * e;
        }
        if (fOut) *fOut = f;
        if (aOut) *aOut = A;
        return c;
    };
    // Golden-section search on log width, one side, the other held.
    auto golden = [&](double x0, double& wl, double& wr, bool left) {
        double a = std::log(minWidth), b = std::log(maxWidth);
        const double gr = 0.5 * (std::sqrt(5.0) - 1.0);
        auto at = [&](double lw) { return left ? chiAt(x0, std::exp(lw), wr, nullptr, nullptr)
                                               : chiAt(x0, wl, std::exp(lw), nullptr, nullptr); };
        // Bracket round the current value, a grid step each way.
        const double cur = std::log(left ? wl : wr), h = std::log(maxWidth / minWidth) / (nw - 1);
        a = (std::max)(a, cur - h); b = (std::min)(b, cur + h);
        double c = b - gr * (b - a), d = a + gr * (b - a), fc = at(c), fd = at(d);
        for (int it = 0; it < 18; ++it) {
            if (fc < fd) { b = d; d = c; fd = fc; c = b - gr * (b - a); fc = at(c); }
            else         { a = c; c = d; fc = fd; d = a + gr * (b - a); fd = at(d); }
        }
        const double lw = 0.5 * (a + b);
        if (at(lw) < at(cur)) (left ? wl : wr) = std::exp(lw);
    };
    for (int k = 0; k < nx; k += stride) {
        const double x0 = xmin + k;
        AsymFit pf;
        double pbest = 1e300;
        for (double p : (powers.empty() ? std::vector<double>{1.0} : powers)) {
            pw = p;
            double cbest = 1e300, bl = widths[0], br = widths[0];
            for (double wl : widths) for (double wr : widths) {
                const double c = chiAt(x0, wl, wr, nullptr, nullptr);
                if (c < cbest) { cbest = c; bl = wl; br = wr; }
            }
            if (cbest < 1e299)
                for (int round = 0; round < 3; ++round) { golden(x0, bl, br, true); golden(x0, bl, br, false); }
            AsymFit cf;
            cbest = chiAt(x0, bl, br, &cf.floor, &cf.amp);
            if (cbest < pbest) { pbest = cbest; pf = cf; pf.wL = bl; pf.wR = br; pf.power = p; }
        }
        xs.push_back(x0); prof.push_back(pbest);
        if (pbest < best) { best = pbest; bestFit = pf; bestFit.vertex = x0; }
    }
    if (!(best < 1e299)) { r.why = "no width fits the points"; return r; }
    const double dof = (double)n - 5.0 - (powers.size() > 1 ? 1.0 : 0.0);
    const double s2 = dof > 0 ? (std::max)(1.0, best / dof) : 1.0;
    // Profile interval: where chi2 <= best + s2.
    double lo = bestFit.vertex, hi = bestFit.vertex;
    for (size_t k = 0; k < xs.size(); ++k)
        if (prof[k] <= best + s2) { lo = (std::min)(lo, xs[k]); hi = (std::max)(hi, xs[k]); }
    r = bestFit;
    r.chi2 = best;
    r.scale2 = s2;
    // The profile interval's half-width: nominally 1 sigma (Wilks), but see
    // point 5 in the header for what it covers in practice.
    r.sigma = (std::max)(0.5 * (hi - lo), 0.5 * stride);
    // A peak on the first or last point, or an interval reaching an end,
    // is not bracketed by the data.
    if (lo <= xmin || hi >= xmax) { r.why = "the peak's interval reaches an end of the points"; return r; }
    r.ok = true;
    return r;
}

// The fine fit.
struct FineFit {
    bool   ok = false;          // a position was chosen
    bool   bracketed = false;   // the best point is not at an end
    bool   confident = false;   // the asymmetric fit passed its gates
    double pos = 0.0;
    // 2026-12-14: the error bar, steps (< 0: none). sigma holds true focus
    // at the middle of the pass in 68% of runs, sigma95 in 95% (point 5).
    double sigma = -1.0;
    double sigma95 = -1.0;
    double profileSigma = -1.0;  // the profile interval's half-width, which the confidence gate reads
    double scale2 = 1.0;         // the fit's reduced chi-square when over 1
    double spacing = 0.0;        // the points' spacing round the best one, steps
    int    bestIndex = 0;
    int    used = 0;
    const char* method = "";    // "asymmetric Lorentzian" | "log parabola" | "three points" | "best point"
    double wL = 0, wR = 0, floor = 0;   // the fitted curve, when there was one
    double power = 1.0;                 // its shape exponent
    std::string why;            // why the asymmetric fit was not taken, when it was not
};

// pos ascending; pts the matching points.
inline FineFit FitFineConfident(const std::vector<int>& pos, const std::vector<BatchedPoint>& pts,
                                const std::vector<double>& powers = FinePowers()) {
    FineFit r;
    const int n = (int)(std::min)(pos.size(), pts.size());
    if (n < 3) { r.why = "fewer than three points"; return r; }
    std::vector<float> sc((size_t)n, 0.0f);
    for (int i = 0; i < n; ++i) sc[(size_t)i] = pts[(size_t)i].ok ? (float)pts[(size_t)i].score : 0.0f;
    const FinePeak old = FitFinePeak(pos, sc);
    r.bestIndex = old.bestIndex;
    r.bracketed = old.bracketed;
    if (!old.bracketed) { r.why = "the best point is at an end of the span"; return r; }
    const int pk = old.bestIndex;
    const double spacing = (std::max)((double)(pos[(size_t)pk] - pos[(size_t)pk - 1]),
                                      (double)(pos[(size_t)pk + 1] - pos[(size_t)pk]));

    std::vector<double> x, y, w;
    for (int i = 0; i < n; ++i) {
        const BatchedPoint& p = pts[(size_t)i];
        if (!p.ok || !(p.se > 0.0)) continue;
        x.push_back(pos[(size_t)i]);
        y.push_back(p.score);
        w.push_back(1.0 / (p.se * p.se));
    }
    const double minSpacing = (std::min)((double)(pos[(size_t)pk] - pos[(size_t)pk - 1]),
                                         (double)(pos[(size_t)pk + 1] - pos[(size_t)pk]));
    const AsymFit f = FitAsymLorentz(x, y, w, kFineMinWidthSpacings * minSpacing, kFineMaxWidthSpacings * spacing, powers);
    r.spacing = spacing;
    if (f.ok) {
        r.profileSigma = f.sigma;
        r.scale2 = f.scale2;
        r.sigma = FineBar68(f.sigma, spacing);
        r.sigma95 = kFineBar95 * r.sigma;
        r.wL = f.wL; r.wR = f.wR; r.floor = f.floor; r.power = f.power;
        char b[200];
        if (!(f.sigma <= kFineConfidentFrac * spacing)) {
            std::snprintf(b, sizeof b, "the fit's error (%.0f steps) is over half the spacing (%.0f)",
                          f.sigma, spacing);
            r.why = b;
        } else if (!(std::fabs(f.vertex - pos[(size_t)pk]) <= 1.5 * spacing)) {
            std::snprintf(b, sizeof b, "the fit's peak (%.0f) is over 1.5 spacings from the best point (%d)",
                          f.vertex, pos[(size_t)pk]);
            r.why = b;
        } else {
            r.ok = true; r.confident = true; r.pos = f.vertex; r.used = (int)x.size();
            r.method = "asymmetric Lorentzian";
            return r;
        }
    } else {
        r.why = "asymmetric fit: " + f.why;
    }
    if (old.ok) {
        r.ok = true; r.pos = old.pos; r.used = old.used;
        r.method = old.used >= 5 ? "log parabola" : "three points";
        return r;
    }
    r.ok = true; r.pos = pos[(size_t)pk]; r.used = 1; r.method = "best point";
    r.sigma = spacing / std::sqrt(12.0);   // the best point stands for a spacing around it
    r.sigma95 = kFineBar95 * r.sigma;
    return r;
}

// The fine span, capped by the focus zone. zoneSteps <= 0: unchanged.
inline int CapFineSpanToZone(int span, int zoneSteps) {
    if (zoneSteps <= 0) return span;
    const int hi = (int)std::lround(kFineMaxZones * zoneSteps);
    const int lo = (int)std::lround(kFineMinZones * zoneSteps);
    return (std::max)(lo, (std::min)(span, hi));
}

// ── The error, in three parts ───────────────────────────────────
// statSteps: the fit's error bar, 68% (one standard deviation, point 5);
//   stat95Steps the 95% one.
// mechSteps: how well the focuser returns to a step (CALIBRATE FOCUS's
//   repeatability, else unknown, < 0).
// umPerStep and its relative uncertainty: what a step is in the focal
//   plane; the calibrated figure when there is one, else the mechanical
//   estimate's +/-17% (FocusOptics.h).
struct FocusUncertainty {
    double statSteps = -1.0;    // 68% (one standard deviation)
    double stat95Steps = -1.0;  // 95%, when known (2026-12-14)
    double mechSteps = -1.0;
    double umPerStep = optics::kUmPerStep;
    double umRel     = optics::kUmPerStepRelSigma;
    std::string mechSource = "not measured (rig.ini FocuserRepeatSteps)";
    std::string umSource   = "mechanical estimate";

    // Statistical and mechanical together, in steps (they are independent
    // and both in steps); < 0 when neither is known.
    double CombinedSteps() const {
        if (statSteps < 0 && mechSteps < 0) return -1.0;
        const double s = statSteps > 0 ? statSteps : 0.0, m = mechSteps > 0 ? mechSteps : 0.0;
        return std::sqrt(s * s + m * m);
    }
    std::string Text() const {
        char b[400];
        char st[64], me[96];
        if (statSteps >= 0 && stat95Steps >= 0)
            std::snprintf(st, sizeof st, "+/-%.0f steps (68%%; +/-%.0f at 95%%)", statSteps, stat95Steps);
        else if (statSteps >= 0) std::snprintf(st, sizeof st, "+/-%.0f steps", statSteps);
        else std::snprintf(st, sizeof st, "unknown");
        if (mechSteps >= 0) std::snprintf(me, sizeof me, "+/-%.0f (%s)", mechSteps, mechSource.c_str());
        else std::snprintf(me, sizeof me, "%s", mechSource.c_str());
        char ca[64];
        if (umRel >= 0) std::snprintf(ca, sizeof ca, "+/-%.0f%%", 100.0 * umRel);
        else std::snprintf(ca, sizeof ca, "uncertainty not recorded");
        std::snprintf(b, sizeof b, "statistical %s; mechanical %s; calibration %.2f um a step %s (%s)",
                      st, me, umPerStep, ca, umSource.c_str());
        return b;
    }
};

}  // namespace raduk::core

