#pragma once
// ============================================================
// AfRun.h -- one autofocus run, read back from the focus history
// ============================================================
//
// Phase 174.6. The owner, 2026-12-13, with screenshots of another capture
// tool's autofocus panel: "combine this autofocus panel example into the
// temperature panel to achieve what I truly want with autofocusing.
// Notice all of the details available."
//
// That panel shows, for any past run: the V-curve with each sample and its
// error bar, the fitted curve and its minimum, the time, best position,
// the metric at best, the temperature, the fit's R2 and how long it took.
// Its own history showed what to guard against: a run at R2 0.20 (one
// sample far off), and one at R2 0.65 where the last two samples went wrong
// while the rest of the curve was clean, refocused 3 minutes later at R2
// 0.99 only 15 steps away. So the fit here is robust: a sample far off a
// first fit is set aside and the curve fitted again, at most a fifth of
// them, and a run is accepted only with enough samples left on both sides
// of its minimum. A poor run is kept in the history, marked, and stays
// out of the focus-temperature model (FocusTempModel.h) unless the owner
// then set the focuser by hand, which makes the settled position his.
//
// Pure: reads one "sweep" line of logs\focus_history.jsonl (FocusHistory.h
// writes it), whether written before this phase or after. The app writes
// the fit's summary into the line too (FitJson), so tools that read the
// file see what the window saw.
//
// The coarse pass scores 1000/HFD at each step (higher is sharper), out
// and back. Shown as HFD in pixels, lower is better, as the reference
// tools do: a V. Its error bar is half the difference between the two
// visits. A fine-only run has no HFD; its curve is the edge score
// (higher is better) with each point's frame spread as the bar.
// ============================================================

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <map>
#include <string>
#include <vector>

#include "FocusCalibration.h"
#include "FocusReplay.h"

namespace raduk::core::afrun {

// The fit has to explain this much of the curve's variation for the run to
// be trusted. The reference tool's settings that worked used 0.85 on stars;
// a planet's disc flattens the bottom of an HFD curve, so a little lower.
// UNVERIFIED(item 102): R2 0.8 separates good and poor sweeps on the 8SE (no sky run since 174.6)
inline constexpr double kMinR2 = 0.80;
// Samples a fit may set aside: a fifth of them (2 of 11), and never so
// many that fewer than 5 remain.
inline constexpr int kMinKept = 5;
// A sample this far off the curve, as a share of the curve's depth, is
// "far off" (FitCurve). Shaped on the reference's spoiled run: its bad
// samples sat 40-60 % of the depth off, its good ones under 5 %.
inline constexpr double kFarOff = 0.10;
// The coarse pass visits each step twice. Their HFDs, median over the
// curve, may differ by this share of the reading before the run is no
// focus reference (2026-11-22's fading Saturn: 100 % and more).
inline constexpr double kVisitsDisagree = 0.25;

struct Sample {
    double pos = NAN;
    double y = NAN;          // HFD px (lower better) or the edge score (higher better)
    double err = 0.0;        // half the error bar, in y's units
    bool dropped = false;    // set aside by the fit
    std::string why;         // why it was set aside
};

struct Line {
    bool ok = false;
    double slope = NAN, icpt = NAN, r2 = NAN;   // y = icpt + slope * pos
    int n = 0;
};

struct Fit {
    bool ok = false;
    bool lowerBetter = true;
    std::string method;               // "hyperbolic" | "parabolic"
    double vertexPos = NAN, vertexY = NAN, r2 = NAN;
    // hyperbolic: y = sqrt(a (pos - vertexPos)^2 + vertexY^2)
    // parabolic:  y = vertexY + a (pos - vertexPos)^2
    double a = NAN;
    Line left, right;
    double crossPos = NAN;            // where the two trend lines meet
    int used = 0, dropped = 0, leftN = 0, rightN = 0;
    std::string verdict;              // "good" | "poor" | "failed" | "no curve"
    std::string why;                  // for anything but good

    double At(double pos) const {
        if (!ok) return NAN;
        const double d = pos - vertexPos;
        if (method == "hyperbolic") return std::sqrt((std::max)(0.0, a * d * d + vertexY * vertexY));
        return vertexY + a * d * d;
    }
    bool Good() const { return verdict == "good"; }
};

inline double R2(const std::vector<double>& y, const std::vector<double>& yhat) {
    if (y.size() < 3 || y.size() != yhat.size()) return NAN;
    double m = 0;
    for (double v : y) m += v;
    m /= (double)y.size();
    double sst = 0, sse = 0;
    for (size_t i = 0; i < y.size(); ++i) { sst += (y[i] - m) * (y[i] - m); sse += (y[i] - yhat[i]) * (y[i] - yhat[i]); }
    if (!(sst > 0)) return NAN;
    return 1.0 - sse / sst;
}

inline Line FitTrend(const std::vector<double>& x, const std::vector<double>& y) {
    Line l;
    l.n = (int)x.size();
    if (l.n < 2) return l;
    double a = 0, b = 0;
    if (!FitLine(x, y, a, b)) return l;
    l.ok = true; l.icpt = a; l.slope = b;
    std::vector<double> yh;
    for (double v : x) yh.push_back(a + b * v);
    l.r2 = l.n >= 3 ? R2(y, yh) : 1.0;   // two points make a line exactly
    return l;
}

// One fit over the samples not set aside. lowerBetter: a hyperbola through
// y (a parabola through y^2, which a defocused star's HFD follows); else a
// parabola opening downward.
inline bool FitOnce(const std::vector<Sample>& s, bool lowerBetter, Fit& f) {
    std::vector<double> x, y;
    for (const auto& p : s)
        if (!p.dropped) { x.push_back(p.pos); y.push_back(p.y); }
    if (x.size() < 4) { f.ok = false; f.why = "fewer than 4 samples"; return false; }
    double xc = 0;
    for (double v : x) xc += v;
    xc /= (double)x.size();
    std::vector<double> u, v;
    for (size_t i = 0; i < x.size(); ++i) { u.push_back(x[i] - xc); v.push_back(lowerBetter ? y[i] * y[i] : y[i]); }
    double A = 0, B = 0, C = 0;
    if (!FitParabola(u, v, A, B, C)) { f.ok = false; f.why = "the samples do not fit a curve"; return false; }
    if (lowerBetter) {
        if (!(A > 0)) { f.ok = false; f.why = "the curve does not rise on both sides"; return false; }
        const double u0 = -B / (2 * A);
        const double m2 = C - B * B / (4 * A);
        f.method = "hyperbolic";
        f.vertexPos = xc + u0;
        f.vertexY = std::sqrt((std::max)(m2, 1e-9));
        f.a = A;
    } else {
        if (!(A < 0)) { f.ok = false; f.why = "the curve does not fall on both sides"; return false; }
        const double u0 = -B / (2 * A);
        f.method = "parabolic";
        f.vertexPos = xc + u0;
        f.vertexY = C - B * B / (4 * A);
        f.a = A;
    }
    f.ok = true;
    f.lowerBetter = lowerBetter;
    std::vector<double> yh;
    for (double p : x) yh.push_back(f.At(p));
    f.r2 = R2(y, yh);
    return true;
}

inline double MedianOf(std::vector<double> v) {
    if (v.empty()) return NAN;
    std::sort(v.begin(), v.end());
    const size_t n = v.size();
    return n % 2 ? v[n / 2] : 0.5 * (v[n / 2 - 1] + v[n / 2]);
}

// Residual check for one fit over the kept samples: the largest residual,
// and how far off a sample has to be to be called far off: a tenth of the
// curve's depth (its highest kept reading less its lowest). Not a multiple
// of the residuals' own spread: two bad samples distort the fit, which
// inflates that spread until neither looks bad (tests/af_run.cpp case 2).
inline void Residuals(const std::vector<Sample>& s, const Fit& f, double& worst, double& thr) {
    double lo = INFINITY, hi = -INFINITY;
    worst = 0;
    for (const auto& p : s) {
        if (p.dropped) continue;
        const double r = std::fabs(p.y - f.At(p.pos));
        worst = (std::max)(worst, r);
        lo = (std::min)(lo, p.y); hi = (std::max)(hi, p.y);
    }
    thr = kFarOff * (hi - lo);
}

// The whole fit: set aside unreadable samples; then the fewest samples
// whose removal leaves a curve with nothing far off it, where each one
// removed is itself far off that curve. Every subset of up to maxDrop is
// tried (at most a fifth, and 3: 11 points is 67 fits), because removing
// the worst one at a time fails when two bad samples pull the first fit
// toward each other (case 2 of tests/af_run.cpp). Nothing is set aside
// when no such subset exists: the curve is just poor, and R2 says so.
inline Fit FitCurve(std::vector<Sample>& s, bool lowerBetter, double minR2 = kMinR2) {
    Fit f;
    f.lowerBetter = lowerBetter;
    f.method = lowerBetter ? "hyperbolic" : "parabolic";
    for (auto& p : s)
        if (!std::isfinite(p.pos) || !std::isfinite(p.y) || p.y <= 0.0) { p.dropped = true; p.why = "no reading"; }
    std::vector<int> live;
    for (size_t i = 0; i < s.size(); ++i) if (!s[i].dropped) live.push_back((int)i);
    const int readable = (int)live.size();
    const int maxDrop = (std::max)(0, (std::min)({readable / 5, readable - kMinKept, 3}));
    int dropped = 0;
    std::vector<int> best;                       // the subset set aside
    bool found = false;
    for (int k = 0; k <= maxDrop && !found; ++k) {
        double bestSse = INFINITY;
        std::vector<int> pick;
        std::vector<int> c((size_t)k);
        for (int i = 0; i < k; ++i) c[(size_t)i] = i;
        while (true) {
            std::vector<Sample> t = s;
            for (int i : c) t[(size_t)live[(size_t)i]].dropped = true;
            Fit g;
            if (FitOnce(t, lowerBetter, g)) {
                double worst = 0, thr = 0;
                Residuals(t, g, worst, thr);
                bool ok = worst <= thr;
                for (int i : c) ok = ok && std::fabs(s[(size_t)live[(size_t)i]].y - g.At(s[(size_t)live[(size_t)i]].pos)) > thr;
                if (ok) {
                    double sse = 0;
                    for (const auto& p : t) if (!p.dropped) sse += (p.y - g.At(p.pos)) * (p.y - g.At(p.pos));
                    if (sse < bestSse) { bestSse = sse; pick.clear(); for (int i : c) pick.push_back(live[(size_t)i]); }
                }
            }
            // next combination of k out of readable
            int i = k - 1;
            while (i >= 0 && c[(size_t)i] == readable - k + i) --i;
            if (i < 0) break;
            ++c[(size_t)i];
            for (int j = i + 1; j < k; ++j) c[(size_t)j] = c[(size_t)j - 1] + 1;
        }
        if (std::isfinite(bestSse)) { found = true; best = pick; }
    }
    for (int i : best) { s[(size_t)i].dropped = true; s[(size_t)i].why = "far off the curve"; ++dropped; }
    FitOnce(s, lowerBetter, f);
    f.dropped = dropped;
    for (const auto& p : s) if (!p.dropped) ++f.used;
    if (!f.ok) { f.verdict = "poor"; if (f.why.empty()) f.why = "no fit"; return f; }

    // Each side of the minimum, without the sample nearest it (the bottom
    // of the V belongs to neither line).
    std::vector<double> lx, ly, rx, ry;
    int nearest = -1;
    double nd = INFINITY;
    double pmin = INFINITY, pmax = -INFINITY;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i].dropped) continue;
        pmin = (std::min)(pmin, s[i].pos); pmax = (std::max)(pmax, s[i].pos);
        if (std::fabs(s[i].pos - f.vertexPos) < nd) { nd = std::fabs(s[i].pos - f.vertexPos); nearest = (int)i; }
        if (s[i].pos < f.vertexPos) ++f.leftN; else if (s[i].pos > f.vertexPos) ++f.rightN;
    }
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i].dropped || (int)i == nearest) continue;
        if (s[i].pos < f.vertexPos) { lx.push_back(s[i].pos); ly.push_back(s[i].y); }
        else { rx.push_back(s[i].pos); ry.push_back(s[i].y); }
    }
    f.left = FitTrend(lx, ly);
    f.right = FitTrend(rx, ry);
    if (f.left.ok && f.right.ok && std::fabs(f.left.slope - f.right.slope) > 1e-12)
        f.crossPos = (f.right.icpt - f.left.icpt) / (f.left.slope - f.right.slope);

    char b[160];
    if (!(f.vertexPos >= pmin && f.vertexPos <= pmax)) {
        f.verdict = "poor"; f.why = "the minimum lies outside the samples";
    } else if (f.leftN < 2 || f.rightN < 2) {
        std::snprintf(b, sizeof b, "too few samples beside the minimum (%d left, %d right)", f.leftN, f.rightN);
        f.verdict = "poor"; f.why = b;
    } else if (!(f.r2 >= minR2)) {
        std::snprintf(b, sizeof b, "R2 %.2f is under %.2f", f.r2, minR2);
        f.verdict = "poor"; f.why = b;
    } else {
        f.verdict = "good";
    }
    return f;
}

// The fit's summary, for the sweep line: {"method":..,"r2":..,...}.
inline std::string FitJson(const Fit& f) {
    using focushist_num = double;
    auto N = [](focushist_num v, int prec = 4) {
        if (!std::isfinite(v)) return std::string("null");
        char b[40]; std::snprintf(b, sizeof b, "%.*g", prec + 3, v);
        return std::string(b);
    };
    auto S = [](const std::string& s) {
        std::string o = "\"";
        for (char c : s) { if (c == '"' || c == '\\') o += '\\'; if ((unsigned char)c >= 0x20) o += c; }
        return o + "\"";
    };
    return "{\"method\":" + S(f.method) + ",\"metric\":" + S(f.lowerBetter ? "hfd_px" : "edge") +
           ",\"vertex\":" + N(f.vertexPos) + ",\"at_vertex\":" + N(f.vertexY) + ",\"r2\":" + N(f.r2, 3) +
           ",\"left_slope\":" + N(f.left.slope) + ",\"left_r2\":" + N(f.left.r2, 3) +
           ",\"right_slope\":" + N(f.right.slope) + ",\"right_r2\":" + N(f.right.r2, 3) +
           ",\"cross\":" + N(f.crossPos) + ",\"used\":" + std::to_string(f.used) +
           ",\"dropped\":" + std::to_string(f.dropped) + ",\"min_r2\":" + N(kMinR2, 2) +
           ",\"verdict\":" + S(f.verdict) + ",\"why\":" + S(f.why) + "}";
}

// ── a run, from its line ───────────────────────────────────────

struct Run {
    std::string id;
    int64_t unixSec = 0;
    double durationS = NAN;
    std::string kind;                 // "sweep" | "fine only" | "refine" | "keep" | "trim" | "calibrate"
    std::string target, filter, rig, train;
    double focC = NAN, airC = NAN;
    bool success = false;
    int start = 0, result = 0;
    std::string message;
    bool fineUsed = false;
    int finePeak = -1, finePoints = 0;
    double fineSpreadMed = NAN;       // the fine pass's median frame spread, relative
    std::string metric;               // "HFD px" | "edge score"
    std::vector<Sample> curve;
    Fit fit;
    double atBest = NAN;              // the curve's own reading nearest the result
    // Settings, when the line has them (lines from 174.6 on).
    int stepSize = -1, points = -1, framesPerPoint = -1, settleMs = -1;
    int backlash = -1, overshoot = -1, finalDir = 0;
    std::string backlashMethod;
};

inline bool Num(const replay::J& j) { return j.t == replay::J::Num; }

inline Run RunFrom(const replay::J& s) {
    Run r;
    r.id = s["id"].s;
    r.unixSec = (int64_t)s["unix"].num(0);
    r.durationS = s["duration_s"].num();
    r.target = s["at"]["target"].s; r.filter = s["at"]["filter"].s;
    r.rig = s["at"]["rig"].s; r.train = s["at"]["train"].s;
    r.focC = s["at"]["focuser_temp_c"].num();
    if (!(r.focC > -60.0 && r.focC < 80.0)) r.focC = NAN;   // the EAF says -273 when it cannot read
    r.airC = s["at"]["area_air_c"].num();
    r.success = s["success"].t != replay::J::Bool || s["success"].b;
    r.start = s["start"].integer(); r.result = s["result"].integer();
    r.message = s["message"].s;
    const auto& fine = s["fine"];
    r.fineUsed = fine["used"].truth();
    r.finePeak = fine["peak"].integer(-1);
    r.finePoints = (int)fine["pos"].a.size();
    {
        std::vector<double> sp;
        for (const auto& v : fine["spread"].a) if (Num(v)) sp.push_back(v.n);
        r.fineSpreadMed = MedianOf(sp);
    }
    r.kind = s["run_kind"].s;
    const auto& set = s["settings"];
    if (set.t == replay::J::Obj) {
        r.stepSize = set["step"].integer(-1); r.points = set["points"].integer(-1);
        r.framesPerPoint = set["frames_per_point"].integer(-1); r.settleMs = set["settle_ms"].integer(-1);
        r.backlash = set["backlash"].integer(-1); r.overshoot = set["overshoot"].integer(-1);
        r.finalDir = set["final_dir"].integer(0); r.backlashMethod = set["backlash_method"].s;
    }

    // The curve: the coarse pass as HFD, else the fine pass as its edge score.
    const auto& c = s["coarse"];
    const auto& pos = c["pos"].a;
    const auto& out = c["out"].a;
    const auto& back = c["back"].a;
    bool lowerBetter = true;
    if (!pos.empty()) {
        r.metric = "HFD px";
        for (size_t i = 0; i < pos.size(); ++i) {
            const double o = i < out.size() && Num(out[i]) ? out[i].n : 0.0;
            const double k = i < back.size() && Num(back[i]) ? back[i].n : 0.0;
            Sample p;
            p.pos = pos[i].num();
            const double ho = o > 0 ? 1000.0 / o : NAN, hk = k > 0 ? 1000.0 / k : NAN;
            if (o > 0 && k > 0) { p.y = 1000.0 / (0.5 * (o + k)); p.err = 0.5 * std::fabs(ho - hk); }
            else if (o > 0) p.y = ho;
            else if (k > 0) p.y = hk;
            r.curve.push_back(p);
        }
        if (r.kind.empty()) r.kind = "sweep";
    } else if (!fine["pos"].a.empty()) {
        r.metric = "edge score";
        lowerBetter = false;
        const auto& fp = fine["pos"].a;
        const auto& fs = fine["score"].a;
        const auto& fsp = fine["spread"].a;
        for (size_t i = 0; i < fp.size(); ++i) {
            Sample p;
            p.pos = fp[i].num();
            p.y = i < fs.size() ? fs[i].num() : NAN;
            if (i < fsp.size() && Num(fsp[i]) && std::isfinite(p.y)) p.err = std::fabs(fsp[i].n * p.y) * 0.5;
            r.curve.push_back(p);
        }
        if (r.kind.empty()) r.kind = s["fine_only"].truth() ? "fine only" : "sweep";
    } else if (r.kind.empty()) {
        r.kind = "no curve";
    }
    if (r.curve.empty()) {
        r.fit.verdict = r.success ? "no curve" : "failed";
        if (!r.success) r.fit.why = r.message;
    } else {
        r.fit = FitCurve(r.curve, lowerBetter);
        // The app's own judgement of the sky during the run (phase 167.5),
        // and the out-and-back visits: a fit can be smooth through a target
        // that faded, so a curve whose two visits to each step disagree by
        // more than a quarter (the median) is no focus reference either.
        std::vector<double> rel;
        for (const auto& p : r.curve)
            if (!p.dropped && p.y > 0 && p.err > 0) rel.push_back(2.0 * p.err / p.y);
        const double relMed = MedianOf(rel);
        if (r.fit.verdict == "good" && s["sky_changed"].truth()) {
            r.fit.verdict = "poor"; r.fit.why = "the sky changed during the run";
        } else if (r.fit.verdict == "good" && rel.size() >= 3 && relMed > kVisitsDisagree) {
            char b[120];
            std::snprintf(b, sizeof b, "the out and back visits disagree by %.0f%% (the sky changed)", 100.0 * relMed);
            r.fit.verdict = "poor"; r.fit.why = b;
        }
        if (!r.success) { r.fit.verdict = "failed"; r.fit.why = r.message; }
    }
    double nd = INFINITY;
    for (const auto& p : r.curve)
        if (std::isfinite(p.y) && !p.dropped && std::fabs(p.pos - r.result) < nd) { nd = std::fabs(p.pos - r.result); r.atBest = p.y; }
    if (r.fit.ok && r.success) r.atBest = r.fit.At(r.result);
    return r;
}

// A line belongs to this rig and train. An old line has no rig or train:
// it was the hardware and the only train there was.
inline bool SameRig(const replay::J& s, const std::string& rig, const std::string& train) {
    const std::string lr = s["at"]["rig"].s, lt = s["at"]["train"].s;
    if (!rig.empty() && (lr.empty() ? "hardware" : lr) != rig) return false;
    if (!train.empty() && !lt.empty() && lt != train) return false;
    return true;
}

// Every run in the history for this rig and train, oldest first, the last
// `cap` of them.
inline std::vector<Run> RunsFromHistory(const std::string& text, const std::string& rig,
                                        const std::string& train, size_t cap = 300) {
    std::vector<Run> out;
    size_t p = 0;
    while (p < text.size()) {
        size_t nl = text.find('\n', p);
        if (nl == std::string::npos) nl = text.size();
        const std::string line = text.substr(p, nl - p);
        p = nl + 1;
        if (line.find("\"kind\":\"sweep\"") == std::string::npos) continue;
        replay::J j;
        if (!replay::Reader(line).Parse(j) || j.t != replay::J::Obj || j["kind"].s != "sweep") continue;
        if (!SameRig(j, rig, train)) continue;
        out.push_back(RunFrom(j));
    }
    std::stable_sort(out.begin(), out.end(), [](const Run& a, const Run& b) { return a.unixSec < b.unixSec; });
    if (out.size() > cap) out.erase(out.begin(), out.end() - (long)cap);
    return out;
}

// May this run teach the focus-temperature model? Not a failed or poor
// run, unless the owner then set the focuser by hand (the followup moved
// it): the settled position is then his, and his is the truth. A run with
// no curve (REFINE, the keeper) says nothing about its own quality.
inline bool TeachesModel(const replay::J& sweep, bool ownerMoved) {
    if (ownerMoved) return true;
    const replay::J& rec = sweep["fit"];
    std::string verdict;
    if (rec.t == replay::J::Obj && !rec["verdict"].s.empty()) verdict = rec["verdict"].s;
    else verdict = RunFrom(sweep).fit.verdict;
    // A line written without "success" (a hand-made one) is not called failed.
    if (sweep["success"].t == replay::J::Bool && !sweep["success"].b) return false;
    return verdict != "poor" && verdict != "failed";
}

} // namespace raduk::core::afrun
