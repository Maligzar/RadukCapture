#pragma once
// ============================================================
// FocusApproach.h -- phase 198.5: focus a disc from far out (pure)
//
// The owner, 2026-12-06: "MVP1 is for autofocus to refine an already
// focused object. MVP2 will be to focus a disc which aligns with Locate."
// MVP1 is REFINE (FocusRefine.h): five probes one critical zone apart
// round a planet that is already close. From far out REFINE's probes all
// read the same flat, dim edge score and it refuses. This is the stage
// that gets it close: LOCATE puts the disc in the frame, this walks the
// focuser to within a few zones of focus on the disc's half-flux diameter
// (HFD), and REFINE takes over from there.
//
// Plan: docs/Phase198-Plan-Focus-And-Exposure.md, "MVP2".
//
// Why HFD here and not the edge score. HFD is a ratio of radii, so
// exposure and gain cancel out of it, and far from focus it grows in a
// straight line with the defocus (the blur is a disc of diameter
// defocus / N, FocusOptics.h): a wide capture range with a slope that
// says which way focus is. Near focus it flattens (on Jupiter the disc
// itself is about 150 px across and a zone's blur is about 13 px), which
// is exactly where REFINE's edge score is sharp. Each measures where the
// other is blind.
//
// The model behind the fit: the image is the disc convolved with the
// defocus blur, and widths of convolved profiles add roughly in
// quadrature, so HFD^2 = h0^2 + (k (x - focus))^2, a parabola in HFD^2.
// So the fit is FocusRefine's weighted Huber parabola through 1/score
// with score = 1/HFD^2: the same robust code REFINE uses, exact for this
// shape, and it refuses a fit with no support on both sides of its
// vertex or a vertex outside the probed span.
//
// The walk (a Planner, step by step so a test can drive it with no
// threads and the routine with the real focuser):
//
//   1. Measure where the focuser is. No disc there: refuse (LOCATE first).
//   2. Step `firstStepZones` zones the final way. HFD falling: keep going,
//      doubling the step each time it keeps falling, up to
//      `maxStepZones`. Flat: same step. Rising past the smallest seen by
//      more than the noise: the minimum is bracketed.
//   3. Rising on the very first step: the wrong way. Start again from
//      where it began, the other way. Rising both ways at once: the start
//      is already within a step of focus.
//   4. A side stops where the disc fades (its peak below `fadeFloor`, or
//      too few frames measure an HFD) or at the focuser's travel limit.
//      A side that stops before it ever fell turns round, as in 3; one
//      that stops while still falling ends the approach (focus is beyond
//      where the disc can be seen or the focuser may go).
//   5. Bracketed: fit HFD^2. When the fit came from a pass walked the
//      final way and its 1-sigma error is within `handoverZones` zones,
//      that is the handover. Otherwise (the pass went the other way, so
//      the knob's slack shifts every step number, or the bracket was too
//      coarse) a fine pass: seven points across the estimate, each
//      reached the final way after a take-up, spaced from the bracket's
//      own spacing (two to six zones). Fit that. When its minimum lands
//      more than one spacing from the pass's centre, or the fit is too
//      uncertain, another pass centred on it: at most three.
//   6. Anything else is a refusal, in words, and the routine puts the
//      focuser back where it began.
//
// Exposure. The plan (2026-12-06) has exposure re-chosen at each point.
// The owner's later rule (2026-12-12, profiles/FocusPreset.h): "Exposure
// should be dialed in first. Not refined. Simply set to the best
// parameters for the planet." This follows the later rule: one exposure,
// the target's standard, for the whole approach and the REFINE after it.
// HFD does not care about exposure; what the fixed exposure costs is
// range, because a disc spread far out of focus is dimmer (its surface
// brightness falls as 1/HFD^2), and the fade floor ends a side there.
//
// UNVERIFIED(item 108): from a few thousand steps out on a real planet, HFD falls toward focus and the approach hands REFINE a position within its reach
// ============================================================

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "FocusRefine.h"

namespace raduk::core::approach {

// Frames measured at each point at the least (the app's framesPerStep, 8,
// when larger): the median and its spread need a handful.
inline constexpr int kMinFramesPerPoint = 5;

struct Config {
    int    zone = 66;               // the critical focus zone in steps (FocusRefine.h ResolveZone)
    int    firstStepZones = 4;      // the walk's first step
    int    maxStepZones = 16;       // the widest it doubles to
    // The fit's 1-sigma must be within this many zones. Half a zone puts
    // REFINE's reach (two zones and a bit, 133 steps) at four sigma. One
    // zone (PR 370) put it at two: in 2,000 simulated starts within 300
    // steps of focus, 27 handovers fell out of reach (3 at half a zone,
    // with 10 refusals instead of 4), and the emulated routine missed
    // about once in twenty near focus.
    double handoverZones = 0.5;
    double minRelChange = 0.03;     // an HFD change under 3% is never counted as a change
    double changeSigmas = 3.0;      // ... nor one under this many standard errors
    // UNVERIFIED(item 108): a peak under 12 of 255 is where a defocused disc at the focus exposure stops giving a usable HFD
    int    fadeFloor = 12;          // a peak under this (0-255) is a faded disc
    int    maxPoints = 40;          // every measurement, all passes
    int    finalDir = +1;           // the way every final approach travels
    int    minBound = 0;
    int    maxBound = 1 << 30;
};

// One position, measured.
struct Point {
    int    pos = 0;
    int    dir = 0;          // the way it was reached
    int    pass = 0;
    bool   ok = false;
    double hfd = 0.0;        // px, median of the frames
    double sigma = 0.0;      // its standard error, px
    double peak = -1.0;      // the frame's brightest level (0-255), median; < 0 unknown
    int    frames = 0;       // frames with an HFD
    int    asked = 0;        // frames looked at
    std::string why;         // why it is not ok
};

// One position's frames: the HFD of each (px; <= 0 or not finite: none
// measured) and each frame's peak (< 0: unknown).
inline Point MeasurePoint(int pos, int dir, const std::vector<double>& hfds,
                          const std::vector<int>& peaks, int fadeFloor) {
    Point p;
    p.pos = pos;
    p.dir = dir;
    p.asked = (int)(std::max)(hfds.size(), peaks.size());
    std::vector<double> v;
    for (double h : hfds) if (std::isfinite(h) && h > 0.5) v.push_back(h);
    p.frames = (int)v.size();
    std::vector<double> pk;
    for (int x : peaks) if (x >= 0) pk.push_back((double)x);
    if (!pk.empty()) p.peak = refine::Median(pk);
    char b[200];
    if (p.peak >= 0 && p.peak < fadeFloor) {
        std::snprintf(b, sizeof b, "the disc has faded: its peak is %.0f, under the floor of %d", p.peak, fadeFloor);
        p.why = b;
        return p;
    }
    if (p.frames < refine::kMinFrames) {
        std::snprintf(b, sizeof b, "no disc measured: %d of %d frames gave a half-flux diameter", p.frames,
                      (std::max)(p.asked, p.frames));
        p.why = b;
        return p;
    }
    p.hfd = refine::Median(v);
    double sig = refine::MadSigma(v, p.hfd);
    sig = (std::max)(sig, 0.005 * p.hfd);   // a floor: no measurement is exact
    p.sigma = sig / std::sqrt((double)v.size());
    p.ok = true;
    return p;
}

// The HFD^2 parabola through a set of points (see the header). Only ok
// points count.
inline refine::PeakFit FitHfd(const std::vector<Point>& pts) {
    std::vector<double> xs, ys, ws;
    for (const Point& p : pts) {
        if (!p.ok || !(p.hfd > 0) || !(p.sigma > 0)) continue;
        const double h = p.hfd;
        const double s = 1.0 / (h * h);
        const double se = 2.0 * p.sigma / (h * h * h);   // d(1/h^2)/dh = -2/h^3
        xs.push_back(p.pos);
        ys.push_back(s);
        ws.push_back(1.0 / (se * se));
    }
    return refine::FitPeakRobust(xs, ys, ws);
}

// The same with each side's slope its own (an SCT's inside and outside of
// focus differ, spherical aberration): HFD^2 = h0^2 + kL^2 (x - x0)^2
// below x0 and h0^2 + kR^2 (x - x0)^2 above. For a given x0 that is a
// weighted linear fit in (h0^2, kL^2, kR^2); x0 is the one with the least
// weighted squared residual, found on a grid and then by golden section.
// The symmetric fit is pulled toward the shallow side by such a
// difference (tests/focus_approach.cpp: 2.3 zones with slopes 25% apart);
// this one is not. Its 1-sigma is where the residual rises by the reduced
// chi-square (at least 1) either side. It needs two points either side
// of its vertex and both slopes positive, else it is refused and the
// symmetric fit stands.
struct AsymFit {
    bool   ok = false;
    double vertex = 0.0, sigma = 0.0;
    double h0sq = 0.0, kL2 = 0.0, kR2 = 0.0;
    int    n = 0;
    std::string why;
};

inline AsymFit FitHfdAsym(const std::vector<Point>& pts) {
    AsymFit f;
    std::vector<double> x, y, w;
    for (const Point& p : pts) {
        if (!p.ok || !(p.hfd > 0) || !(p.sigma > 0)) continue;
        x.push_back(p.pos);
        y.push_back(p.hfd * p.hfd);
        const double se = 2.0 * p.hfd * p.sigma;
        w.push_back(1.0 / (se * se));
    }
    f.n = (int)x.size();
    if (f.n < 7) { f.why = "fewer than seven measured positions"; return f; }
    double xmin = x[0], xmax = x[0];
    for (double v : x) { xmin = (std::min)(xmin, v); xmax = (std::max)(xmax, v); }
    if (!(xmax > xmin)) { f.why = "every point at one position"; return f; }
    // chi^2 at a trial vertex; p: h0^2, kL^2, kR^2.
    auto chiAt = [&](double x0, double p[3]) -> double {
        double M[3][3] = {}, r[3] = {}, inv[3][3];
        for (size_t i = 0; i < x.size(); ++i) {
            const double d2 = (x[i] - x0) * (x[i] - x0);
            const double phi[3] = {1.0, x[i] < x0 ? d2 : 0.0, x[i] >= x0 ? d2 : 0.0};
            for (int a = 0; a < 3; ++a) {
                r[a] += w[i] * phi[a] * y[i];
                for (int b = 0; b < 3; ++b) M[a][b] += w[i] * phi[a] * phi[b];
            }
        }
        if (!refine::detail::Solve3(M, r, p, inv)) return INFINITY;
        double chi = 0;
        for (size_t i = 0; i < x.size(); ++i) {
            const double d2 = (x[i] - x0) * (x[i] - x0);
            const double m = p[0] + (x[i] < x0 ? p[1] : p[2]) * d2;
            chi += w[i] * (y[i] - m) * (y[i] - m);
        }
        return chi;
    };
    const int grid = 400;
    const double gs = (xmax - xmin) / grid;
    double best = INFINITY, bx = xmin, p[3];
    for (int i = 0; i <= grid; ++i) {
        const double x0 = xmin + i * gs;
        const double c = chiAt(x0, p);
        if (c < best) { best = c; bx = x0; }
    }
    // Golden section in the grid cell either side.
    double lo = (std::max)(xmin, bx - gs), hi = (std::min)(xmax, bx + gs);
    const double g = 0.5 * (std::sqrt(5.0) - 1.0);
    double c1 = hi - g * (hi - lo), c2 = lo + g * (hi - lo);
    double f1 = chiAt(c1, p), f2 = chiAt(c2, p);
    for (int it = 0; it < 40; ++it) {
        if (f1 < f2) { hi = c2; c2 = c1; f2 = f1; c1 = hi - g * (hi - lo); f1 = chiAt(c1, p); }
        else         { lo = c1; c1 = c2; f1 = f2; c2 = lo + g * (hi - lo); f2 = chiAt(c2, p); }
    }
    f.vertex = 0.5 * (lo + hi);
    const double chiMin = chiAt(f.vertex, p);
    f.h0sq = p[0]; f.kL2 = p[1]; f.kR2 = p[2];
    if (!(p[1] > 0) || !(p[2] > 0)) { f.why = "a side's HFD does not grow away from the vertex"; return f; }
    int left = 0, right = 0;
    for (double v : x) { if (v < f.vertex) ++left; else if (v > f.vertex) ++right; }
    if (left < 2 || right < 2) { f.why = "fewer than two points on one side of the vertex"; return f; }
    // The 1-sigma: where chi^2 rises by the reduced chi-square.
    const double s2 = (std::max)(1.0, chiMin / (double)(std::max)(1, f.n - 4));
    double q[3];
    auto edge = [&](int dir) {
        const double step = (std::max)(0.5, (xmax - xmin) / 2000.0);
        double d = 0;
        while (d < (xmax - xmin)) {
            d += step;
            if (chiAt(f.vertex + dir * d, q) - chiMin >= s2) return d;
        }
        return xmax - xmin;
    };
    f.sigma = 0.5 * (edge(-1) + edge(+1));
    f.ok = true;
    return f;
}

// The fitted HFD at a position; NaN when the fit says nothing there.
inline double FittedHfd(const refine::PeakFit& f, double x) {
    const double u = x - f.x0;
    const double v = f.a * u * u + f.b * u + f.c;
    return v > 0 ? std::sqrt(v) : NAN;
}

enum class Kind { Measure, Done, Refuse };

inline const char* KindName(Kind k) {
    switch (k) {
        case Kind::Measure: return "measure";
        case Kind::Done:    return "done";
        case Kind::Refuse:  return "refuse";
    }
    return "?";
}

struct Action {
    Kind kind = Kind::Measure;
    int  pos = 0;          // Measure: where; Done: the handover
    int  dir = 0;          // Measure: the way to reach it
    bool newPass = false;  // Measure: reach it after a take-up (the slack taken up `dir`)
    std::string why;       // Done / Refuse: in words
};

class Planner {
public:
    Planner(const Config& c, int start) : m_c(c), m_start(start) {
        m_c.zone = (std::max)(4, m_c.zone);
        m_c.finalDir = m_c.finalDir < 0 ? -1 : 1;
        m_c.firstStepZones = (std::max)(1, m_c.firstStepZones);
        m_c.maxStepZones = (std::max)(m_c.firstStepZones, m_c.maxStepZones);
        m_dir = m_c.finalDir;
        m_step = m_c.firstStepZones * m_c.zone;
        m_next = Measure(m_start, m_dir, true);
    }

    const Action& Next() const { return m_next; }
    bool Finished() const { return m_next.kind != Kind::Measure; }

    // The measurement for the Measure that Next() returned.
    void Report(Point p) {
        if (Finished()) return;
        p.pass = m_pass;
        p.dir = m_next.dir;
        m_all.push_back(p);
        m_passPts.push_back(p);
        if (m_stage == Stage::Fine) { FineReport(); return; }
        WalkReport();
    }

    const std::vector<Point>& Points() const { return m_all; }
    const refine::PeakFit& Fit() const { return m_fit; }
    bool HaveFit() const { return m_haveFit; }
    int  Passes() const { return m_pass + 1; }
    int  FinePasses() const { return m_finePasses; }
    // What the fit says the HFD is at the handover (NaN: no fit).
    double PredictedHfd() const { return m_next.kind == Kind::Done ? m_doneHfd : NAN; }
    // The handover's 1-sigma, steps (NaN until Done).
    double HandoverSigma() const { return m_next.kind == Kind::Done ? m_doneSigma : NAN; }
    // Why the plan last turned round or started a fine pass, in words
    // (empty when it never did). The routine logs it once per pass.
    const std::string& LastTurn() const { return m_log; }

private:
    enum class Stage { Walk, Fine };

    Action Measure(int pos, int dir, bool newPass) const {
        Action a;
        a.kind = Kind::Measure;
        a.pos = pos;
        a.dir = dir;
        a.newPass = newPass;
        return a;
    }
    void Refuse(const std::string& why) {
        m_next = Action{};
        m_next.kind = Kind::Refuse;
        m_next.pos = m_start;
        m_next.why = why;
    }
    // The handover, when a fit of these points is good enough: the
    // lopsided fit when it stands (it is not pulled toward the shallow
    // side), else the symmetric one (m_fit, already set).
    bool Accept(const std::vector<Point>& pts, const char* how, bool needBothSides) {
        const double allowed = m_c.handoverZones * m_c.zone;
        m_asym = FitHfdAsym(pts);
        // The walk's points thin out toward focus (its steps double), so
        // one point beyond the minimum leaves the symmetric fit free to be
        // pulled toward the shallow side with a small error bar. From the
        // walk, only a fit with two points either side is taken.
        if (needBothSides && !m_asym.ok) return false;
        if (m_asym.ok && m_asym.sigma <= allowed) {
            Done(m_asym.vertex, m_asym.sigma, m_asym.n, how, "each side its own slope",
                 std::sqrt((std::max)(0.0, m_asym.h0sq)));
            return true;
        }
        if (m_fit.ok && m_fit.sigma <= allowed) {
            Done(m_fit.vertex, m_fit.sigma, m_fit.n, how, m_asym.ok ? "symmetric; the lopsided fit was too uncertain"
                                                                     : ("symmetric; lopsided refused: " + m_asym.why).c_str(),
                 FittedHfd(m_fit, m_fit.vertex));
            return true;
        }
        return false;
    }
    void Done(double vertex, double sigma, int n, const char* how, const std::string& model, double hfdThere) {
        m_next = Action{};
        m_next.kind = Kind::Done;
        m_next.pos = (std::max)(m_c.minBound, (std::min)(m_c.maxBound, (int)std::lround(vertex)));
        m_doneSigma = sigma;
        m_doneHfd = hfdThere;
        char b[320];
        std::snprintf(b, sizeof b, "HFD's minimum at %d +/- %.0f steps (%s, %s, %d points, pass %d), %+d steps from the start; "
                      "fitted HFD there %.1f px",
                      m_next.pos, sigma, how, model.c_str(), n, m_pass + 1, m_next.pos - m_start, hfdThere);
        m_next.why = b;
    }
    bool InBounds(int x) const { return x >= m_c.minBound && x <= m_c.maxBound; }

    double Thr(const Point& a, const Point& b) const {
        return (std::max)(m_c.minRelChange * (std::min)(a.hfd, b.hfd),
                          m_c.changeSigmas * std::sqrt(a.sigma * a.sigma + b.sigma * b.sigma));
    }

    // The pass's ok points, in the order walked.
    std::vector<const Point*> OkPass() const {
        std::vector<const Point*> v;
        for (const Point& p : m_passPts) if (p.ok) v.push_back(&p);
        return v;
    }

    void WalkReport() {
        const Point& p = m_passPts.back();
        if ((int)m_all.size() >= m_c.maxPoints) { SideStopped("the approach's limit of " + std::to_string(m_c.maxPoints) + " measurements"); return; }
        if (!p.ok) {
            if (m_all.size() == 1) {
                Refuse("nothing to focus on where the focuser is (" + p.why +
                       "): put the planet in the frame first (LOCATE), or move the focuser by hand until a disc shows");
                return;
            }
            SideStopped(p.why);
            return;
        }
        const std::vector<const Point*> ok = OkPass();
        if (ok.size() >= 2) {
            const Point* best = ok[0];
            for (const Point* q : ok) if (q->hfd < best->hfd) best = q;
            const Point& prev = *ok[ok.size() - 2];
            // Measured against the smallest BEFORE this point.
            const Point* bestBefore = ok[0];
            for (size_t i = 0; i + 1 < ok.size(); ++i) if (ok[i]->hfd < bestBefore->hfd) bestBefore = ok[i];
            if (p.hfd > bestBefore->hfd + Thr(p, *bestBefore)) {
                if (bestBefore == ok[0] && !Fell(ok)) { WrongWay("HFD grew on the first step"); return; }
                Bracketed();
                return;
            }
            if (p.hfd < prev.hfd - Thr(p, prev)) {
                m_fell = true;
                m_step = (std::min)(2 * m_step, m_c.maxStepZones * m_c.zone);
            }
            (void)best;
        }
        StepOn(p.pos);
    }

    // Has the pass's HFD fallen anywhere (beyond its noise)?
    bool Fell(const std::vector<const Point*>& ok) const {
        for (size_t i = 1; i < ok.size(); ++i)
            if (ok[i]->hfd < ok[i - 1]->hfd - Thr(*ok[i], *ok[i - 1])) return true;
        return false;
    }

    void StepOn(int from) {
        int to = from + m_dir * m_step;
        to = (std::max)(m_c.minBound, (std::min)(m_c.maxBound, to));
        if (to == from) { SideStopped("the focuser's travel limit"); return; }
        m_next = Measure(to, m_dir, false);
    }

    void WrongWay(const std::string& why) {
        if (!m_turned) {
            m_turned = true;
            m_dir = -m_dir;
            ++m_pass;
            m_passPts.clear();
            m_fell = false;
            m_step = m_c.firstStepZones * m_c.zone;
            m_log = why + ": turning round, from the start the other way";
            m_next = Measure(m_start, m_dir, true);
            return;
        }
        // Both ways rose (or stopped) at once: the start is within a step.
        FineAround(m_start, m_c.firstStepZones * m_c.zone, "both ways grew from the start: focus is within a step of it");
    }

    void SideStopped(const std::string& why) {
        const std::vector<const Point*> ok = OkPass();
        if (ok.size() >= 3) {
            const Point* best = ok[0];
            for (const Point* q : ok) if (q->hfd < best->hfd) best = q;
            if (best != ok.front() && best != ok.back()) { Bracketed(); return; }
        }
        if (!Fell(ok)) { WrongWay("this side stopped before HFD fell (" + why + ")"); return; }
        Refuse("HFD was still falling when this side stopped (" + why +
               "): focus lies beyond where the disc can be measured or the focuser may go");
    }

    void Bracketed() {
        std::vector<Point> pts(m_passPts.begin(), m_passPts.end());
        const refine::PeakFit f = FitHfd(pts);
        const std::vector<const Point*> ok = OkPass();
        const Point* best = ok[0];
        size_t bi = 0;
        for (size_t i = 0; i < ok.size(); ++i) if (ok[i]->hfd < best->hfd) { best = ok[i]; bi = i; }
        // The bracket's own spacing round the best point.
        int spacing = m_c.firstStepZones * m_c.zone;
        if (bi > 0) spacing = std::abs(ok[bi]->pos - ok[bi - 1]->pos);
        if (bi + 1 < ok.size()) spacing = (std::max)(spacing, std::abs(ok[bi + 1]->pos - ok[bi]->pos));
        m_fit = f;
        m_haveFit = true;
        if (m_dir == m_c.finalDir && Accept(pts, "the walk, travelling the final way", true)) return;
        const char* why = !f.ok ? "the walk's fit was refused"
                        : m_dir != m_c.finalDir ? "the walk went against the final direction, so its step numbers carry the slack"
                        : "the walk's fit is too uncertain";
        FineAround(f.ok ? (int)std::lround(f.vertex) : best->pos, spacing, why);
    }

    void FineAround(int centre, int spacing, const std::string& why) {
        if ((int)m_all.size() >= m_c.maxPoints) {
            Refuse("the approach's limit of " + std::to_string(m_c.maxPoints) +
                   " measurements came before the minimum was pinned down (" + why + ")");
            return;
        }
        if (m_finePasses >= kMaxFinePasses) {
            Refuse(std::to_string(kMaxFinePasses) + " fine passes did not pin the minimum down (" + why + ")");
            return;
        }
        ++m_finePasses;
        m_stage = Stage::Fine;
        const int fs = (std::max)(2 * m_c.zone, (std::min)(6 * m_c.zone, spacing / 3));
        m_fine.clear();
        for (int k = -3; k <= 3; ++k) {
            const int x = centre + k * fs;
            if (InBounds(x)) m_fine.push_back(x);
        }
        if (m_c.finalDir < 0) std::reverse(m_fine.begin(), m_fine.end());
        if (m_fine.size() < 3) { Refuse("the fine pass would fall outside the focuser's travel"); return; }
        m_fineSpacing = fs;
        m_fineCentre = centre;
        m_dir = m_c.finalDir;
        ++m_pass;
        m_passPts.clear();
        m_fineAt = 0;
        m_log = why;
        m_next = Measure(m_fine[0], m_dir, true);
    }

    void FineReport() {
        ++m_fineAt;
        if (m_fineAt < m_fine.size() && (int)m_all.size() < m_c.maxPoints) {
            m_next = Measure(m_fine[m_fineAt], m_dir, false);
            return;
        }
        std::vector<Point> pts(m_passPts.begin(), m_passPts.end());
        const refine::PeakFit f = FitHfd(pts);
        m_fit = f;
        m_haveFit = true;
        // A fit is most trustworthy with its points even either side of
        // it. When it lands more than one spacing from the pass's centre,
        // look again centred on it (while fine passes remain).
        if (Accept(pts, "the fine pass", false)) {
            const double off = std::fabs((double)m_next.pos - m_fineCentre);
            if (off <= m_fineSpacing || m_finePasses >= kMaxFinePasses) return;
            char b[200];
            std::snprintf(b, sizeof b, "the fine pass's minimum (%d) is %.0f steps from its centre (%d): again, centred on it",
                          m_next.pos, off, m_fineCentre);
            const int centre = m_next.pos;
            m_next = Action{};
            FineAround(centre, 3 * m_fineSpacing, b);
            return;
        }
        if (f.ok) {
            char b[200];
            std::snprintf(b, sizeof b, "the fine pass's fit is too uncertain (+/- %.0f steps, allowed %.0f)", f.sigma,
                          m_c.handoverZones * m_c.zone);
            FineAround((int)std::lround(f.vertex), 3 * m_fineSpacing, b);
            return;
        }
        // No fit: the minimum may lie off the span. Re-centre on the
        // smallest HFD measured, if any.
        const Point* best = nullptr;
        for (const Point& q : m_passPts) if (q.ok && (!best || q.hfd < best->hfd)) best = &q;
        if (!best) { Refuse("the fine pass measured no disc"); return; }
        FineAround(best->pos, 3 * m_fineSpacing, "the fine pass's fit was refused (" + f.why + ")");
    }

    Config m_c;
    int m_start = 0;
    int m_dir = 1;
    int m_step = 0;
    int m_pass = 0;
    bool m_turned = false;
    bool m_fell = false;
    Stage m_stage = Stage::Walk;
    std::vector<Point> m_all, m_passPts;
    std::vector<int> m_fine;
    size_t m_fineAt = 0;
    int m_fineSpacing = 0;
    int m_fineCentre = 0;
    int m_finePasses = 0;
    static constexpr int kMaxFinePasses = 3;
    refine::PeakFit m_fit;
    AsymFit m_asym;
    bool m_haveFit = false;
    double m_doneSigma = NAN, m_doneHfd = NAN;
    Action m_next;
    std::string m_log;
};

}  // namespace raduk::core::approach
