#pragma once
// ============================================================
// FocusExpect.h -- phase 198.6: where tonight says focus should be (pure)
// ============================================================
//
// 2026-12-20 01:37: REFINE on Jupiter started at 161,727 and probed 132
// steps either side, sized only by the mechanical estimate of the focus
// zone. Focus was at 156,617, 5,110 steps in. The owner's history knew
// better: every autofocus result and every hand correction after one is in
// focus_history.jsonl. This reads that history the way the temperature
// model does (FocusTempModel.h, phase 174.11: each point carries its
// source and how far it is believed) and answers one question for REFINE:
// for this target, filter and optical train, tonight, at this focuser
// temperature, where is focus most likely, and how sure is that?
//
// The newest usable point wins. Only points from the same night, train,
// target and filter count, because an SCT's focuser count moves by
// thousands of steps between nights (the mirror knob, the diagonal, the
// T-adapter). Each source keeps the sigma phase 174.11 gave it, so a hand
// hunt's end (400 steps) is believed far less than an autofocus result (15)
// or a hand touch-up (30); a keeper or REFINE hold says only that focus was
// within the hold tolerance (132); a keeper's own move and a refused
// REFINE with no hand move say nothing, exactly as in the model.
//
// The point is moved to tonight's temperature by the model's slope when
// the model is confident, and otherwise widened by kUnmodelledStepsPerC for
// every degree since; it is widened by kDriftStepsPerHour for every hour
// since (the keeper's unexplained drift). REFINE uses the answer to size
// how far it looks: when it starts further from the baseline than
// FarFromBaseline says, it walks toward it rather than refusing.
//
// Pure: the caller passes the history's text (with any followup still
// open appended, FocusHistory.h FollowupTracker::Peek) and the model's fit.
// ============================================================

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "FocusRefine.h"
#include "FocusTempModel.h"

namespace raduk::core::focusexpect {

namespace ft = raduk::core::focustemp;

// Unmodelled walk per degree: the wiki's derived 40 to 50 steps per degree
// for this tube (FocusTempModel.h, Minimums::maxStepsPerC), the high end.
// UNVERIFIED(item 162): tonight's newest autofocus result or hand correction, widened this way, contains focus at the next REFINE
inline constexpr double kUnmodelledStepsPerC = 50.0;
// The keeper's unexplained drift (FocusRefine.h KeeperConfig, 400 steps^2
// an hour: 20 steps an hour, 1 sigma).
inline constexpr double kDriftStepsPerHour = 20.0;

struct Expect {
    bool        ok = false;
    int         pos = 0;          // where focus should be now, steps
    double      sigma = 0.0;      // how sure (1 sigma), steps
    std::string source;           // "sweep" | "hand touch" | "hand search" | "hold"
    std::string sweepId;          // the run it came from
    int         at = 0;           // the position as recorded, before any temperature shift
    double      ageMin = NAN;     // minutes since
    double      dTempC = NAN;     // degrees since (now less then)
    double      shiftSteps = 0.0; // the temperature model's shift, steps
    std::string why;              // in words
};

inline Expect Find(const std::string& historyText, const std::string& target, const std::string& filter,
                     const std::string& train, int64_t nowUnix, double tempC,
                     const ft::Minimums& m = {}) {
    Expect b;
    const std::string key = ft::KeyOf(target, filter);
    const std::vector<ft::Point> pts = ft::PointsFromHistory(historyText, train, m);
    const int night = ft::NightOf(nowUnix);
    const ft::Point* best = nullptr;
    for (const ft::Point& p : pts) {
        if (p.key != key || p.night != night || p.unix > nowUnix) continue;
        if (p.source == ft::Source::KeeperMove) continue;   // never evidence (174.11)
        if (!best || p.unix >= best->unix) best = &p;
    }
    char w[320];
    if (!best) {
        std::snprintf(w, sizeof w, "no autofocus result or hand correction for %s tonight", key.c_str());
        b.why = w;
        return b;
    }
    b.ok = true;
    b.at = best->settled;
    b.sweepId = best->sweepId;
    b.source = ft::SourceName(best->source);
    double sig = best->source == ft::Source::Hold ? m.holdTolSteps : best->sigma;
    b.ageMin = (double)(nowUnix - best->unix) / 60.0;
    double pos = best->settled;
    const bool haveT = std::isfinite(tempC) && std::isfinite(best->tempC);
    b.dTempC = haveT ? tempC - best->tempC : NAN;
    std::string tempWords;
    if (haveT && b.dTempC != 0.0) {
        const ft::Fit f = ft::FitChecked(key, pts, m);
        if (f.confident && std::isfinite(f.slopeSe)) {
            b.shiftSteps = f.slope * b.dTempC;
            pos += b.shiftSteps;
            sig = std::sqrt(sig * sig + (f.slopeSe * b.dTempC) * (f.slopeSe * b.dTempC));
            std::snprintf(w, sizeof w, ", moved %+.0f steps for %+.0f C by the temperature model", b.shiftSteps, b.dTempC);
        } else {
            const double add = kUnmodelledStepsPerC * std::fabs(b.dTempC);
            sig = std::sqrt(sig * sig + add * add);
            std::snprintf(w, sizeof w, ", widened %.0f steps for %+.0f C (no confident temperature model)", add, b.dTempC);
        }
        tempWords = w;
    }
    const double drift = kDriftStepsPerHour * (std::max)(0.0, b.ageMin) / 60.0;
    sig = std::sqrt(sig * sig + drift * drift);
    b.pos = (int)std::lround(pos);
    b.sigma = sig;
    std::snprintf(w, sizeof w, "%s at %d, %.0f min ago%s: focus expected at %d +/- %.0f steps",
                  b.source.c_str(), b.at, b.ageMin, tempWords.c_str(), b.pos, b.sigma);
    b.why = w;
    return b;
}

// How far a start is from the baseline, and whether that is far enough to
// widen the search: past refine::kBaselineFarZones zones and past twice the
// baseline's sigma (FocusRefine.h FarFromBaseline, which REFINE applies).
inline bool FarFromBaseline(int start, const Expect& b, int zoneSteps, int* gap = nullptr) {
    if (gap) *gap = b.ok ? b.pos - start : 0;
    return b.ok && raduk::core::refine::FarFromBaseline(start, b.pos, b.sigma, zoneSteps);
}

}  // namespace raduk::core::focusexpect
