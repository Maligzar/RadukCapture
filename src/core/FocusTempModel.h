#pragma once
// ============================================================
// FocusTempModel.h -- how far focus walks per degree, within a night
// ============================================================
//
// Phase 174.1, refitted 2026-12-12. A tube shrinks as it cools and focus
// walks with it. The history (core/FocusHistory.h) holds, for every sweep,
// the focuser's temperature and, in its followup, where the owner actually
// settled. This fits settled position against temperature, per target and
// filter:
//   - within a night only. On an SCT the absolute focuser count is not
//     comparable between nights: the mirror knob, the diagonal, a new
//     adapter (the T-adapter, 2026-12-12) all move where focus sits by
//     thousands of steps. A pair of points from two nights measured the
//     train, not the temperature. Each night gets its own offset; only the
//     slope (steps per degree) is shared. 2026-12-12 at 03:59 the old fit
//     pooled Jupiter's 2026-11-24 points (167,424 to 174,840) with that
//     night's (152,649 to 152,689) and asked for 2,947 steps per degree.
//   - across at least a whole degree. The EAF on the rig reports whole
//     degrees (10, 9, 17, 13 in the 2026-12-12 history), so a 0.5 C guard
//     let one quantisation step stand for a real change.
//   - robustly: the slope is the median of those pairwise slopes
//     (Theil-Sen), so one bad sweep does not bend it;
//   - honestly: it reports the points, the nights that gave a pair, the
//     largest temperature span inside one night, the scatter about each
//     night's own line, and says it is not confident until there is
//     enough of each.
//   - by kind of evidence (2026-12-19). The rig model found Saturn at -827
//     steps per degree and Jupiter at -3, both "confident": Saturn's points
//     were where the owner's hand hunts ended (5,000 to 16,000 steps from
//     the run), believed like a sweep; Jupiter's were the keeper's own
//     looks, which leave focus where it is, read as measured focus at each
//     temperature. Now each point carries its Source and a sigma; the slope
//     is a weighted Theil-Sen with a standard error; holds only bound how
//     steep the walk can be; a slope must be under the tube's ceiling, clear
//     of zero by its own error, inside what the holds allow, and agree with
//     the other targets on the filter. Fitted against the EAF's probe.
//   - without the emulator. Its sweeps go to the same focus_history.jsonl.
//     New sweeps say "rig"; older ones are known by the emulator's own
//     readings (focuser 18.3 +/- 0.1 C beside a camera at exactly 22.4 C,
//     core/EAFEmulator.h and core/CameraEmulator.h).
//
// It only predicts and suggests. Nothing here moves the focuser: the keeper
// (FocusRefine.h) uses the slope only when Confident, and caps its moves.
//
// Pure. Reads the history's text with core/FocusReplay.h's JSON reader.
// tools/focus_mcp.py keeps the same rules (its self-test checks them).
// ============================================================

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "FocusReplay.h"
#include "AfRun.h"
#include "TempText.h"

namespace raduk::core::focustemp {

// Where a point came from, and so how far it is trusted (2026-12-19).
// Every kind is real data; they are trusted in different ways:
//   Sweep       an autofocus run's own result, with a curve the fit did not
//               call poor or failed, left as it was or touched up within
//               Minimums::touchSteps. Focus measured: sigmaSweep.
//   HandTouch   the owner set the focuser by eye within touchSteps of the
//               run's result: focus measured by eye, sigmaTouch.
//   HandSearch  the owner hunted: a move, or rests, more than touchSteps
//               from the result (11,065, 10,998, 16,300 steps on the
//               Saturn nights). Where the hunt ended is still a position he
//               accepted, but at sigmaSearch, a quarter of a turn of the knob.
//   Hold        a keeper look or a REFINE that left focus where it was
//               because the picture held. Not a measurement of where best
//               focus is: evidence that focus stayed within holdTolSteps of
//               that position while the temperature moved. It never draws a
//               slope; it can only say a slope is too steep.
//   KeeperMove  a keeper micro move. The keeper moved because the model told
//               it to, so it is never evidence for the model.
enum class Source { Sweep, HandTouch, HandSearch, Hold, KeeperMove };

inline const char* SourceName(Source s) {
    switch (s) {
        case Source::Sweep:      return "sweep";
        case Source::HandTouch:  return "hand touch";
        case Source::HandSearch: return "hand search";
        case Source::Hold:       return "hold";
        case Source::KeeperMove: return "keeper move";
    }
    return "?";
}

// What it takes to be trusted, and how far each kind of point is believed.
// Below any minimum it still fits and reports, but `confident` is false and
// nothing should act on it.
struct Minimums {
    int points = 6;            // measured points (holds and keeper moves are not)
    int nights = 2;            // nights that each gave at least one pair
    double spanC = 2.0;        // the widest temperature span inside one night
    double pairC = 1.0;        // a pair must differ by this much: the sensor's whole degree

    // How far each kind is believed, steps (1 sigma). Inferred, not measured:
    // a sweep's own error bar runs 5 to 20 steps (wiki Autofocus section 5);
    // a hand touch-up is the owner's eye on the live view; a hunt's end is
    // anywhere he stopped turning, a quarter turn of 5,760 steps.
    double sigmaSweep = 15.0;
    double sigmaTouch = 30.0;
    double sigmaSearch = 400.0;
    int touchSteps = 200;      // a hand move past this is a search (tools/focus_mcp.py CORRECTED_STEPS)

    // The tube cannot walk faster than this. Derived, not measured: the wiki
    // (Autofocus, "What to expect") puts aluminium over ~0.3 m through the
    // primary's ~26x at 40 to 50 steps per degree; four times that is the
    // ceiling. The Saturn fit's 827 is past it.
    double maxStepsPerC = 200.0;
    // The slope must be this many of its own standard errors from zero.
    double significance = 2.0;
    // A hold says focus stayed within this of where it was: two focus zones
    // (FocusOptics.h, 66 steps each).
    // UNVERIFIED(item 142): a keeper hold (sharpness at 90% of the baseline or better) means focus is within two zones
    double holdTolSteps = 132.0;
    // Two targets on the same train and filter share a tube: their slopes
    // may differ by at most this many combined standard errors.
    double agreeSigma = 3.0;
};

// One point: where focus was, and the focuser probe's temperature then.
// The EAF's probe is the temperature used throughout: the computer, the EAF
// and the camera are the only real sensors on the rig (the owner,
// 2026-12-19); the camera's sits beside a warm sensor and the area air is a
// weather feed, so any tube temperature would be inferred.
struct Point {
    std::string key;          // "<target>|<filter>"
    std::string sweepId;
    double tempC = NAN;
    int settled = 0;
    int night = 0;            // the evening it belongs to: days since 1970, shifted 12 h
    Source source = Source::Sweep;
    double sigma = 15.0;      // steps, from the source
    std::string train;        // the optical train on the line ("" before phase 174.6)
    bool seqStart = false;    // a keeper's new sequence: a hold run starts again here
    int64_t unix = 0;
    bool Measured() const { return source == Source::Sweep || source == Source::HandTouch || source == Source::HandSearch; }
};

// A sweep the emulator wrote. "rig" says so on sweeps written from
// 2026-12-12; before that, the emulator's fixed readings give it away.
inline bool EmulatorSweep(const std::string& rig, double focuserC, double cameraC) {
    if (!rig.empty()) return rig == "emulator";
    return std::isfinite(focuserC) && std::isfinite(cameraC) &&
           focuserC >= 18.19 && focuserC <= 18.41 && std::fabs(cameraC - 22.4) < 0.001;
}

// The evening a time belongs to: a sweep at 02:00 is the same night as one at 22:00.
inline int NightOf(int64_t unixSec) {
    return (int)((unixSec - 12 * 3600) / 86400);
}

inline std::string KeyOf(const std::string& target, const std::string& filter) {
    return target + "|" + filter;
}

// A keeper look or a REFINE, by the run's own kind, or (before run_kind was
// written, 2026-12-17) by the message the keeper and REFINE start with.
inline bool KeeperOrRefine(const replay::J& s, bool* keeper = nullptr) {
    const std::string& rk = s["run_kind"].s;
    const std::string& msg = s["message"].s;
    const bool k = rk == "keep" || msg.rfind("keeper:", 0) == 0;
    const bool r = rk == "refine" || msg.rfind("refine:", 0) == 0;
    if (keeper) *keeper = k;
    return k || r;
}

// Sweeps joined to their followups, each tagged with where it came from.
// A sweep with no followup, or no temperature, gives no point: settled
// focus is the label, never a guess. Phase 174.6: a run the robust fit
// calls poor, or a failed one, is a measurement only when the owner then
// set the focuser by hand (AfRun.h TeachesModel). `train`, when given,
// keeps another optical train's runs out (a line from before 174.6 names
// none and stays in).
inline std::vector<Point> PointsFromHistory(const std::string& text, const std::string& train = {},
                                            const Minimums& m = {}) {
    using replay::J;
    std::map<std::string, J> followups;
    std::vector<J> sweeps;
    size_t p = 0;
    while (p < text.size()) {
        size_t nl = text.find('\n', p);
        if (nl == std::string::npos) nl = text.size();
        const std::string line = text.substr(p, nl - p);
        p = nl + 1;
        if (line.find_first_not_of(" \t\r") == std::string::npos) continue;
        J j;
        if (!replay::Reader(line).Parse(j) || j.t != J::Obj) continue;
        if (j["kind"].s == "sweep") sweeps.push_back(std::move(j));
        else if (j["kind"].s == "followup") followups[j["sweep"].s] = std::move(j);
    }
    std::vector<Point> out;
    for (const auto& s : sweeps) {
        auto it = followups.find(s["id"].s);
        if (it == followups.end()) continue;
        const J& fu = it->second;
        const double t = s["at"]["focuser_temp_c"].num();
        if (!std::isfinite(t) || t < -60.0 || t > 80.0) continue;   // the EAF says -273 when it cannot read
        if (EmulatorSweep(s["at"]["rig"].s, t, s["at"]["sensor_temp_c"].num())) continue;
        if (!train.empty() && !s["at"]["train"].s.empty() && s["at"]["train"].s != train) continue;

        const int settled = fu["settled"].integer();
        const int moved = fu["moved_from_result"].integer();
        const bool success = s["success"].t != J::Bool || s["success"].b;
        // How far the owner's hand went: the move, and every rest on the way.
        const double ref = fu["sweep_result"].t == J::Num ? fu["sweep_result"].num() : (double)(settled - moved);
        double reach = std::fabs((double)moved);
        for (const auto& r : fu["rests"].a)
            if (r.t == J::Obj && r["pos"].t == J::Num) reach = (std::max)(reach, std::fabs(r["pos"].num() - ref));

        Point pt;
        bool keeper = false;
        const bool keepRefine = KeeperOrRefine(s, &keeper);
        if (moved != 0) {
            pt.source = reach > m.touchSteps ? Source::HandSearch : Source::HandTouch;
        } else if (keepRefine) {
            if (!success) continue;                                   // a refused REFINE says nothing
            const int start = s["start"].integer(), result = s["result"].integer();
            if (keeper && s["message"].s.find("micro move") != std::string::npos && result != start)
                pt.source = Source::KeeperMove;
            else if (result == start)
                pt.source = Source::Hold;
            else
                continue;                                             // a REFINE that moved: its own curve is not kept here
            pt.seqStart = keeper && s["message"].s.find("a new sequence") != std::string::npos;
        } else {
            if (!afrun::TeachesModel(s, false)) continue;
            pt.source = Source::Sweep;
        }
        pt.sigma = pt.source == Source::HandSearch ? m.sigmaSearch
                 : pt.source == Source::HandTouch  ? m.sigmaTouch : m.sigmaSweep;
        pt.key = KeyOf(s["at"]["target"].s, s["at"]["filter"].s);
        pt.sweepId = s["id"].s;
        pt.tempC = t;
        pt.settled = settled;
        pt.unix = (int64_t)s["unix"].num(0);
        pt.night = NightOf(pt.unix);
        pt.train = s["at"]["train"].s;
        out.push_back(pt);
    }
    return out;
}

inline double Median(std::vector<double> v) {
    if (v.empty()) return NAN;
    std::sort(v.begin(), v.end());
    const size_t n = v.size();
    return n % 2 ? v[n / 2] : 0.5 * (v[n / 2 - 1] + v[n / 2]);
}

// The weighted median: the value at half the total weight. Equal weights
// give the plain median (an exact half averages the two either side).
inline double WeightedMedian(std::vector<std::pair<double, double>> vw) {
    double total = 0.0;
    for (const auto& [v, w] : vw) total += w;
    if (vw.empty() || !(total > 0)) return NAN;
    std::sort(vw.begin(), vw.end());
    double acc = 0.0;
    for (size_t i = 0; i < vw.size(); ++i) {
        acc += vw[i].second;
        if (std::fabs(acc - 0.5 * total) <= 1e-9 * total && i + 1 < vw.size())
            return 0.5 * (vw[i].first + vw[i + 1].first);
        if (acc > 0.5 * total) return vw[i].first;
    }
    return vw.back().first;
}

struct Fit {
    std::string key;
    int points = 0;            // measured points for the key (sweeps and hand-set)
    int sweeps = 0, touches = 0, searches = 0, holds = 0, keeperMoves = 0;
    int nights = 0;            // nights that gave a pair (the slope rests on these)
    int pairs = 0;
    double tMin = NAN, tMax = NAN;   // over the measured points
    double nightSpanC = NAN;   // the widest span inside one night (and one train)
    double slope = NAN;        // steps per degree C
    double slopeSe = NAN;      // its standard error, steps per degree C
    double intercept = NAN;    // the LATEST night's position at 0 C: Predict holds within that night only
    int latestNight = 0;
    double scatter = NAN;      // robust sigma of the points about their own night's line, steps
    double holdMaxSlope = NAN; // the steepest walk the keeper's holds allow, steps per degree C
    double holdSpanC = NAN;    // ...over this temperature change at one position
    std::string disagreeKey;   // another target on the same filter whose slope disagrees
    double disagreeSlope = NAN;
    bool ok = false;           // a slope could be drawn at all
    bool confident = false;    // ...and it rests on enough to use
    std::string why;           // what it lacks, when not confident

    // Where focus should sit at tempC, tonight. Not across nights.
    double Predict(double tempC) const { return ok ? intercept + slope * tempC : NAN; }
    // How far focus walks between two temperatures. Holds on any night.
    double Shift(double fromC, double toC) const { return ok ? slope * (toC - fromC) : NAN; }
};

// What a fit lacks, in a unit; empty when it is confident. FitPoints keeps
// it in Celsius in Fit::why (the log reads that); a window shows it in the
// unit chosen in Settings (2026-12-15), from the same rule.
inline std::string WhyText(const Fit& f, const Minimums& m, TempUnit u) {
    char b[200];
    const char* unit = TempUnitKey(u);
    const double perDeg = TempDeltaIn(1.0, u);   // steps per C over this is steps per unit
    if (!f.ok) {
        if (u == TempUnit::C)
            snprintf(b, sizeof(b), "%d point(s), no night with %.0f C between two of them", f.points, m.pairC);
        else
            snprintf(b, sizeof(b), "%d point(s), no night with %.1f F between two of them", f.points,
                     TempDeltaIn(m.pairC, u));
    } else if (f.points < m.points) {
        snprintf(b, sizeof(b), "%d of %d points", f.points, m.points);
    } else if (f.nights < m.nights) {
        snprintf(b, sizeof(b), "%d of %d nights with a temperature change", f.nights, m.nights);
    } else if (f.nightSpanC < m.spanC) {
        snprintf(b, sizeof(b), "%.1f of %.1f %s inside one night", TempDeltaIn(f.nightSpanC, u),
                 TempDeltaIn(m.spanC, u), unit);
    } else if (std::fabs(f.slope) > m.maxStepsPerC) {
        snprintf(b, sizeof(b), "%+.0f steps/%s is past the %.0f a degree this tube can walk", f.slope / perDeg,
                 unit, m.maxStepsPerC / perDeg);
    } else if (!(std::fabs(f.slope) >= m.significance * f.slopeSe)) {
        snprintf(b, sizeof(b), "%+.0f +/- %.0f steps/%s: the points do not pin the slope down", f.slope / perDeg,
                 f.slopeSe / perDeg, unit);
    } else if (std::isfinite(f.holdMaxSlope) && std::fabs(f.slope) > f.holdMaxSlope + m.significance * f.slopeSe) {
        snprintf(b, sizeof(b), "the keeper held focus over %.1f %s at one position: under %.0f steps/%s",
                 TempDeltaIn(f.holdSpanC, u), unit, f.holdMaxSlope / perDeg, unit);
    } else if (!f.disagreeKey.empty()) {
        snprintf(b, sizeof(b), "%s says %+.0f steps/%s on the same tube", f.disagreeKey.c_str(),
                 f.disagreeSlope / perDeg, unit);
    } else {
        return {};
    }
    return b;
}

// The trust a fit has earned, from its fields: why and confident.
inline void Judge(Fit& f, const Minimums& m) {
    f.why = WhyText(f, m, TempUnit::C);   // the history and the log keep Celsius
    f.confident = f.ok && f.why.empty();
}

inline Fit FitPoints(const std::string& key, const std::vector<Point>& pts, const Minimums& m = {}) {
    Fit f;
    f.key = key;
    // A segment: one night on one train. Each segment has its own offset.
    std::map<std::pair<int, std::string>, std::vector<const Point*>> seg;
    std::map<std::pair<int, std::string>, std::vector<const Point*>> holdSeg;
    for (const auto& p : pts) {
        if (p.key != key) continue;
        switch (p.source) {
            case Source::Sweep: ++f.sweeps; break;
            case Source::HandTouch: ++f.touches; break;
            case Source::HandSearch: ++f.searches; break;
            case Source::Hold: ++f.holds; break;
            case Source::KeeperMove: ++f.keeperMoves; break;
        }
        if (p.source == Source::Hold) { holdSeg[{p.night, p.train}].push_back(&p); continue; }
        if (!p.Measured()) continue;
        ++f.points;
        seg[{p.night, p.train}].push_back(&p);
        f.tMin = std::isfinite(f.tMin) ? std::min(f.tMin, p.tempC) : p.tempC;
        f.tMax = std::isfinite(f.tMax) ? std::max(f.tMax, p.tempC) : p.tempC;
    }

    // Pairwise slopes inside one segment, across a real temperature
    // difference, each weighted by how well it is known: a pair's slope has
    // variance (sigma_i^2 + sigma_j^2) / dT^2 (weighted Theil-Sen).
    std::vector<std::pair<double, double>> slopes;
    double widest = 0.0;
    std::set<int> pairedNights;
    for (const auto& [sk, mine] : seg) {
        double lo = mine.front()->tempC, hi = lo;
        for (size_t i = 0; i < mine.size(); ++i) {
            lo = std::min(lo, mine[i]->tempC); hi = std::max(hi, mine[i]->tempC);
            for (size_t j = i + 1; j < mine.size(); ++j) {
                const double dt = mine[j]->tempC - mine[i]->tempC;
                if (std::fabs(dt) >= m.pairC) {
                    const double var = mine[i]->sigma * mine[i]->sigma + mine[j]->sigma * mine[j]->sigma;
                    slopes.push_back({(mine[j]->settled - mine[i]->settled) / dt, dt * dt / var});
                    pairedNights.insert(sk.first);
                }
            }
        }
        widest = std::max(widest, hi - lo);
    }
    f.nights = (int)pairedNights.size();
    f.pairs = (int)slopes.size();
    if (f.points) f.nightSpanC = widest;
    if (!slopes.empty()) {
        f.slope = WeightedMedian(slopes);
        // Each segment its own offset; the scatter is about those lines.
        std::vector<double> res, norm;
        double sxx = 0.0;
        int latest = INT32_MIN;
        for (const auto& [sk, mine] : seg) {
            std::vector<std::pair<double, double>> icpt;
            double sw = 0.0, swt = 0.0;
            for (const auto* p : mine) {
                const double w = 1.0 / (p->sigma * p->sigma);
                icpt.push_back({p->settled - f.slope * p->tempC, w});
                sw += w; swt += w * p->tempC;
            }
            const double c = WeightedMedian(icpt);
            const double tbar = swt / sw;
            for (const auto* p : mine) {
                const double r = p->settled - (c + f.slope * p->tempC);
                res.push_back(std::fabs(r));
                norm.push_back(std::fabs(r) / p->sigma);
                sxx += (p->tempC - tbar) * (p->tempC - tbar) / (p->sigma * p->sigma);
            }
            if (sk.first >= latest) { latest = sk.first; f.intercept = c; f.latestNight = sk.first; }
        }
        f.scatter = 1.4826 * Median(res);
        // The slope's standard error: weighted least squares about the
        // segments' own lines, scaled up (never down) when the points sit
        // further from the line than their sources say (a robust reduced
        // chi: the median normalised residual).
        const double inflate = (std::max)(1.0, 1.4826 * Median(norm));
        f.slopeSe = sxx > 0 ? inflate / std::sqrt(sxx) : INFINITY;
        f.ok = std::isfinite(f.slope) && std::isfinite(f.intercept);
    }

    // The keeper's holds: within one sequence, at one position (to within
    // holdTolSteps), while the probe moved. Focus walked less than the
    // tolerance plus whatever the position itself was moved, over that change.
    for (auto& [sk, hs] : holdSeg) {
        std::sort(hs.begin(), hs.end(), [](const Point* a, const Point* b) { return a->unix < b->unix; });
        size_t i = 0;
        while (i < hs.size()) {
            size_t j = i + 1;
            while (j < hs.size() && !hs[j]->seqStart && std::abs(hs[j]->settled - hs[i]->settled) <= m.holdTolSteps) ++j;
            double tlo = INFINITY, thi = -INFINITY; int xlo = INT32_MAX, xhi = INT32_MIN;
            for (size_t k = i; k < j; ++k) {
                tlo = std::min(tlo, hs[k]->tempC); thi = std::max(thi, hs[k]->tempC);
                xlo = std::min(xlo, hs[k]->settled); xhi = std::max(xhi, hs[k]->settled);
            }
            const double dT = thi - tlo;
            if (dT >= m.pairC) {
                const double bound = (m.holdTolSteps + (xhi - xlo)) / dT;
                if (!std::isfinite(f.holdMaxSlope) || bound < f.holdMaxSlope) { f.holdMaxSlope = bound; f.holdSpanC = dT; }
            }
            i = j;
        }
    }

    Judge(f, m);
    return f;
}

// The filter part of a key.
inline std::string FilterOf(const std::string& key) {
    const size_t bar = key.find('|');
    return bar == std::string::npos ? std::string() : key.substr(bar + 1);
}

// Every key in the history, fitted. Targets on the same filter share the
// tube (the points are already one train's when PointsFromHistory was given
// one), so two slopes that disagree beyond their errors are neither trusted.
inline std::vector<Fit> FitAll(const std::vector<Point>& pts, const Minimums& m = {}) {
    std::set<std::string> keys;
    for (const auto& p : pts) keys.insert(p.key);
    std::vector<Fit> out;
    for (const auto& k : keys) out.push_back(FitPoints(k, pts, m));
    for (size_t i = 0; i < out.size(); ++i)
        for (size_t j = 0; j < out.size(); ++j) {
            if (i == j || !out[i].ok || !out[j].ok || FilterOf(out[i].key) != FilterOf(out[j].key)) continue;
            if (!std::isfinite(out[i].slopeSe) || !std::isfinite(out[j].slopeSe)) continue;
            const double se = std::sqrt(out[i].slopeSe * out[i].slopeSe + out[j].slopeSe * out[j].slopeSe);
            if (std::fabs(out[i].slope - out[j].slope) > m.agreeSigma * se && out[i].disagreeKey.empty()) {
                const std::string& k = out[j].key;
                out[i].disagreeKey = k.substr(0, k.find('|'));
                out[i].disagreeSlope = out[j].slope;
            }
        }
    for (auto& f : out) Judge(f, m);
    return out;
}

// One key's fit, checked against the other targets on its filter. What the
// keeper and the window use.
inline Fit FitChecked(const std::string& key, const std::vector<Point>& pts, const Minimums& m = {}) {
    for (auto& f : FitAll(pts, m))
        if (f.key == key) return f;
    return FitPoints(key, pts, m);
}

// Whether the temperature has moved focus by more than `zoneSteps` (the
// critical focus zone, in focuser steps) since the last focus. Needs a
// confident fit and a known zone; otherwise it never suggests.
inline bool RefocusSuggested(const Fit& f, double tempAtFocus, double tempNow, double zoneSteps) {
    if (!f.confident || !(zoneSteps > 0.0)) return false;
    if (!std::isfinite(tempAtFocus) || !std::isfinite(tempNow)) return false;
    return std::fabs(f.slope * (tempNow - tempAtFocus)) > zoneSteps;
}

} // namespace raduk::core::focustemp
