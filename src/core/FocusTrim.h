#pragma once
// ============================================================
// FocusTrim.h -- RUNS' refocus: a trim, never a sweep (2026-12-06)
//
// The owner, 2026-12-06: "During Runs auto focus should be tiny minor
// adjustments always. It should never do anything big. Moving 10-30 steps
// I would think since once we hit Runs it's because we already focused."
//
// Before this, RUNS' "focus before run" was the full autofocus sweep:
// 3000 steps out, 6000 across, then a fine pass. On 2026-12-05 at 23:36 a
// single bad frame (98% among readings of 3-7%) won the fit and the sweep
// moved focus 1299 steps out; the RUNS guard (RunsFocusMaxDrift=2000) let
// it stand, and Saturn went soft for the rest of the sequence. At 22:42
// the sweep's first 3000-step jump broke PLANET LOCK.
//
// The trim: score where the focuser is, then one step each side, and move
// only when a side is clearly better, never further than a hard limit
// from the owner's own focus (the RUNS baseline). "Clearly" is measured
// against the frames' own spread, so on a noisy night it stays put. Every
// probe is approached the final way (outward by default) after a short
// take-up of the knob's slack, the backlash figure, not autofocus's
// 1500-step overshoot.
//
// Pure: positions and numbers in, positions and a reason out. The moving
// and the frames are AutofocusRoutine's (RunTrim); tests/focus_trim.cpp.
// ============================================================

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace raduk::core {

inline constexpr int    kTrimStepDefault        = 20;    // each side of the current position
inline constexpr int    kTrimMaxFromBaseline    = 60;    // never further from the owner's focus
inline constexpr double kTrimMinGain            = 0.03;  // a side must read at least 3% better
inline constexpr double kTrimNoiseSigmas        = 2.0;   // and beat the frames' noise by this

struct TrimPlan {
    std::vector<int> pos;     // ascending
    int  centre = -1;         // index of the position the trim starts from
    int  low = 0, high = 0;   // the band it may use: the baseline +/- the limit, inside the bounds
    bool ok = false;
    std::string why;          // when !ok
};

// Where to look. `at` is where the focuser is; if it is already outside
// the band (moved by hand since RUNS began), the trim's centre is the
// nearest edge of the band, so the trim can only bring it back toward the
// owner's focus.
inline TrimPlan PlanTrim(int at, int baseline, int step, int maxFromBaseline, int minBound, int maxBound) {
    TrimPlan p;
    if (step < 1) step = 1;
    if (maxFromBaseline < step) maxFromBaseline = step;
    p.low  = (std::max)(baseline - maxFromBaseline, minBound);
    p.high = (std::min)(baseline + maxFromBaseline, maxBound);
    if (p.low > p.high) { p.why = "the baseline is outside the focuser's range"; return p; }
    const int c = (std::max)(p.low, (std::min)(p.high, at));
    if (c - step >= p.low)  p.pos.push_back(c - step);
    p.centre = (int)p.pos.size();
    p.pos.push_back(c);
    if (c + step <= p.high) p.pos.push_back(c + step);
    if (p.pos.size() < 2) { p.why = "no room to look either side inside the limit"; return p; }
    p.ok = true;
    return p;
}

// How far in a probe goes before coming back out: the knob's slack as the
// app knows it, at least twice the step, never more than the overshoot.
inline int TrimTakeup(int backlash, int step, int overshoot) {
    int t = (std::max)(backlash, 2 * step);
    if (overshoot > 0) t = (std::min)(t, overshoot);
    return (std::max)(t, 1);
}

// A robust sigma of one point's frames: half the 16th-84th percentile range.
inline double TrimFrameSigma(std::vector<float> v) {
    if (v.size() < 3) return 0.0;
    std::sort(v.begin(), v.end());
    auto pct = [&](double q) {
        const double i = q * (double)(v.size() - 1);
        const size_t a = (size_t)std::floor(i), b = (std::min)(a + 1, v.size() - 1);
        return (double)v[a] + (i - (double)a) * ((double)v[b] - (double)v[a]);
    };
    return 0.5 * (pct(0.84) - pct(0.16));
}

struct TrimDecision {
    int  to = -1;             // where to end; the centre when it stays
    bool moved = false;
    std::string why;
};

// scores[i]: the point's score (higher is sharper); frames[i]: its frames.
inline TrimDecision DecideTrim(const std::vector<int>& pos, const std::vector<float>& scores,
                               const std::vector<std::vector<float>>& frames, int centre,
                               double minGain = kTrimMinGain, double sigmas = kTrimNoiseSigmas) {
    TrimDecision d;
    const int n = (int)pos.size();
    if (centre < 0 || centre >= n || (int)scores.size() != n || (int)frames.size() != n) {
        d.why = "nothing to compare"; return d;
    }
    d.to = pos[(size_t)centre];
    char b[220];
    int best = centre;
    for (int i = 0; i < n; ++i) if (scores[(size_t)i] > scores[(size_t)best]) best = i;
    const double sc = scores[(size_t)centre];
    if (best == centre) {
        std::snprintf(b, sizeof(b), "the current position %d read best (%.4f): stayed", pos[(size_t)centre], sc);
        d.why = b; return d;
    }
    // Both sides better than the middle is not a focus curve: the sky changed.
    if (n == 3 && scores[0] > sc && scores[2] > sc) {
        std::snprintf(b, sizeof(b), "both sides read better than the middle (%.4f, %.4f vs %.4f): "
                      "not a focus curve, stayed at %d", scores[0], scores[2], sc, pos[(size_t)centre]);
        d.why = b; return d;
    }
    const double sb = scores[(size_t)best];
    auto se = [&](int i) {
        const size_t k = frames[(size_t)i].size();
        return k >= 3 ? TrimFrameSigma(frames[(size_t)i]) / std::sqrt((double)k) : 1e30;
    };
    const double noise = sigmas * std::sqrt(se(best) * se(best) + se(centre) * se(centre));
    if (sb - sc <= noise) {
        std::snprintf(b, sizeof(b), "%d read %.4f against %.4f here, inside the frames' noise (%.4f): stayed at %d",
                      pos[(size_t)best], sb, sc, noise, pos[(size_t)centre]);
        d.why = b; return d;
    }
    if (sc > 0.0 && sb < sc * (1.0 + minGain)) {
        std::snprintf(b, sizeof(b), "%d read only %.1f%% better than %d: stayed",
                      pos[(size_t)best], 100.0 * (sb / sc - 1.0), pos[(size_t)centre]);
        d.why = b; return d;
    }
    d.to = pos[(size_t)best];
    d.moved = true;
    std::snprintf(b, sizeof(b), "%d read %.4f against %.4f at %d (%.1f%% better, beyond the noise): moved %+d",
                  pos[(size_t)best], sb, sc, pos[(size_t)centre],
                  sc > 0.0 ? 100.0 * (sb / sc - 1.0) : 0.0, pos[(size_t)best] - pos[(size_t)centre]);
    d.why = b;
    return d;
}

} // namespace raduk::core
