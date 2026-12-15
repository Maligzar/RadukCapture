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

// One ground-truth point: where focus settled, and the temperature then.
struct Point {
    std::string key;          // "<target>|<filter>"
    std::string sweepId;
    double tempC = NAN;
    int settled = 0;
    int night = 0;            // the evening it belongs to: days since 1970, shifted 12 h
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

// Sweeps joined to their followups. A sweep with no followup, or no
// temperature, gives no point: settled focus is the label, never a guess.
// Phase 174.6: a run the robust fit calls poor, or a failed one, teaches
// the model nothing unless the owner then set the focuser by hand
// (AfRun.h TeachesModel). `train`, when given, keeps another optical
// train's runs out (a line from before 174.6 names none and stays in).
inline std::vector<Point> PointsFromHistory(const std::string& text, const std::string& train = {}) {
    using replay::J;
    std::map<std::string, int> settled;
    std::map<std::string, bool> moved;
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
        else if (j["kind"].s == "followup") {
            settled[j["sweep"].s] = j["settled"].integer();
            moved[j["sweep"].s] = j["moved_from_result"].integer() != 0;
        }
    }
    std::vector<Point> out;
    for (const auto& s : sweeps) {
        auto it = settled.find(s["id"].s);
        if (it == settled.end()) continue;
        const double t = s["at"]["focuser_temp_c"].num();
        if (!std::isfinite(t) || t < -60.0 || t > 80.0) continue;   // the EAF says -273 when it cannot read
        if (EmulatorSweep(s["at"]["rig"].s, t, s["at"]["sensor_temp_c"].num())) continue;
        if (!train.empty() && !s["at"]["train"].s.empty() && s["at"]["train"].s != train) continue;
        if (!afrun::TeachesModel(s, moved[s["id"].s])) continue;
        Point pt;
        pt.key = KeyOf(s["at"]["target"].s, s["at"]["filter"].s);
        pt.sweepId = s["id"].s;
        pt.tempC = t;
        pt.settled = it->second;
        pt.night = NightOf((int64_t)s["unix"].num(0));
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

// What it takes to be trusted. Below any of these it still fits and
// reports, but `confident` is false and nothing should act on it.
struct Minimums {
    int points = 6;
    int nights = 2;            // nights that each gave at least one pair
    double spanC = 2.0;        // the widest temperature span inside one night
    double pairC = 1.0;        // a pair must differ by this much: the sensor's whole degree
};

struct Fit {
    std::string key;
    int points = 0;            // all points for the key
    int nights = 0;            // nights that gave a pair (the slope rests on these)
    int pairs = 0;
    double tMin = NAN, tMax = NAN;   // over all points
    double nightSpanC = NAN;   // the widest span inside one night
    double slope = NAN;        // steps per degree C
    double intercept = NAN;    // the LATEST night's position at 0 C: Predict holds within that night only
    int latestNight = 0;
    double scatter = NAN;      // robust sigma of the points about their own night's line, steps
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
    char b[160];
    const char* unit = TempUnitKey(u);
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
    } else {
        return {};
    }
    return b;
}

inline Fit FitPoints(const std::string& key, const std::vector<Point>& pts, const Minimums& m = {}) {
    Fit f;
    f.key = key;
    std::map<int, std::vector<const Point*>> byNight;
    for (const auto& p : pts) {
        if (p.key != key) continue;
        ++f.points;
        byNight[p.night].push_back(&p);
        f.tMin = std::isfinite(f.tMin) ? std::min(f.tMin, p.tempC) : p.tempC;
        f.tMax = std::isfinite(f.tMax) ? std::max(f.tMax, p.tempC) : p.tempC;
    }

    // Pairwise slopes, inside one night, across a real temperature difference.
    std::vector<double> slopes;
    double widest = 0.0;
    for (const auto& [night, mine] : byNight) {
        double lo = mine.front()->tempC, hi = lo;
        bool paired = false;
        for (size_t i = 0; i < mine.size(); ++i) {
            lo = std::min(lo, mine[i]->tempC); hi = std::max(hi, mine[i]->tempC);
            for (size_t j = i + 1; j < mine.size(); ++j) {
                const double dt = mine[j]->tempC - mine[i]->tempC;
                if (std::fabs(dt) >= m.pairC) {
                    slopes.push_back((mine[j]->settled - mine[i]->settled) / dt);
                    paired = true;
                }
            }
        }
        widest = std::max(widest, hi - lo);
        if (paired) ++f.nights;
    }
    f.pairs = (int)slopes.size();
    if (f.points) f.nightSpanC = widest;
    if (!slopes.empty()) {
        f.slope = Median(slopes);
        // Each night its own offset; the scatter is about those lines.
        std::vector<double> res;
        for (const auto& [night, mine] : byNight) {
            std::vector<double> icpt;
            for (const auto* p : mine) icpt.push_back(p->settled - f.slope * p->tempC);
            const double c = Median(icpt);
            for (const auto* p : mine) res.push_back(std::fabs(p->settled - (c + f.slope * p->tempC)));
            f.intercept = c;           // byNight is ordered: the last one is the latest night
            f.latestNight = night;
        }
        f.scatter = 1.4826 * Median(res);
        f.ok = std::isfinite(f.slope) && std::isfinite(f.intercept);
    }

    f.why = WhyText(f, m, TempUnit::C);   // the history and the log keep Celsius
    f.confident = f.ok && f.why.empty();
    return f;
}

// Every key in the history, fitted.
inline std::vector<Fit> FitAll(const std::vector<Point>& pts, const Minimums& m = {}) {
    std::set<std::string> keys;
    for (const auto& p : pts) keys.insert(p.key);
    std::vector<Fit> out;
    for (const auto& k : keys) out.push_back(FitPoints(k, pts, m));
    return out;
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
