#pragma once
// ============================================================
//  FocusHud.h -- the Focus and temperature window, in four lines on the
//  main view (phase 174.7)
//
//  The owner, 2026-12-14: "Lets add the new Temp window details to the UI
//  HUD. There is room in the upper left." The window (Shift+T) keeps the
//  whole night; this is what is worth a glance while capturing:
//
//    FOCUS 168893   trend -1.2°C/h (-2.2°F/h)
//    AF 42 min ago   best 168880   R² 0.98   trusted
//    since AF -1.0°C (-1.8°F), about +120 steps
//    Focuser 9°C 48°F   Air 7.0°C 44.6°F   Tube-air +2.0°C (+3.6°F)
//
//  A poor or failed run says so and why, in the warning colour, because
//  that run taught the temperature model nothing. "since AF" uses the
//  window's own baseline (the last run this session), else the newest
//  run on record for this rig and train when it is under 12 hours old,
//  so a restart does not lose it. Each line has a short form for a
//  narrow window. Pure: built from copies, tested by tests/focus_hud.cpp.
//
//  Phase 174.8 adds the window's FOCUS line under the four lines: the
//  focuser's position through the night with the AF and K marks.
// ============================================================

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cwchar>
#include <string>
#include <vector>

#include "AfRun.h"
#include "FocusEnv.h"
#include "TempText.h"

namespace raduk::core::focushud {

enum class Tone { Text, Accent, Warn, Dim };

struct Line {
    std::wstring text;      // the full line
    std::wstring shortText; // for a narrow window
    Tone tone = Tone::Text;
};

// Phase 174.8: the window's FOCUS lane, small. The owner, 2026-12-14:
// "The UI update to include a focus graph line we have in the panel is
// important." The same line from the same history: the focuser's position
// on a time axis of what has been collected (at least 15 minutes), its
// range never narrower than 200 steps, and each autofocus run (AF) and
// keeper move (K) marked where it happened. Points are 0..1 on both axes,
// y up; a NaN y is a gap, drawn as one.
enum class MarkTone { AfGood, AfPoor, Keep };
struct GraphMark {
    float x = 0.0f;
    MarkTone tone = MarkTone::AfGood;
};
struct Graph {
    std::vector<float> x, y;
    std::vector<GraphMark> marks;
    double lo = NAN, hi = NAN;        // steps, bottom and top of the lane
    int64_t spanMs = 0;               // the time axis
    bool Valid() const {
        size_t finite = 0;
        for (float v : y) if (std::isfinite(v)) ++finite;
        return finite >= 2 && std::isfinite(lo) && std::isfinite(hi) && hi > lo;
    }
};

struct Readout {
    std::vector<Line> lines;   // empty: nothing to show yet
    Graph graph;               // 174.8: !Valid() until two points of focus
};

// At most maxPts points, picked as the window's lane picks them (every
// stride-th point, so a gap stays a gap).
inline Graph BuildGraph(const focusenv::History& hist, size_t maxPts = 200) {
    Graph g;
    const auto& pts = hist.Points();
    if (pts.size() < 2 || maxPts < 2) return g;
    const int64_t t0 = pts.front().unixMs;
    const int64_t t1 = (std::max)(pts.back().unixMs, t0 + (int64_t)15 * 60000);
    std::vector<double> v;
    for (const auto& p : pts) v.push_back(p.focPos);
    for (const auto& m : hist.Markers()) { v.push_back(m.from); v.push_back(m.to); }
    const focusenv::Range r = focusenv::RangeOf(v, 200.0);
    if (!r.Valid()) return g;
    g.lo = r.lo; g.hi = r.hi; g.spanMs = t1 - t0;
    const size_t stride = (std::max)((size_t)1, (pts.size() + maxPts - 1) / maxPts);
    auto X = [&](int64_t t) { return (float)((double)(t - t0) / (double)(t1 - t0)); };
    for (size_t i = 0; i < pts.size(); i += stride) {
        g.x.push_back(X(pts[i].unixMs));
        g.y.push_back(std::isfinite(pts[i].focPos) ? (float)((pts[i].focPos - r.lo) / (r.hi - r.lo)) : NAN);
    }
    // The newest point always, so the line ends at now.
    if ((pts.size() - 1) % stride) {
        g.x.push_back(X(pts.back().unixMs));
        g.y.push_back(std::isfinite(pts.back().focPos) ? (float)((pts.back().focPos - r.lo) / (r.hi - r.lo)) : NAN);
    }
    for (const auto& m : hist.Markers()) {
        if (m.unixMs < t0 || m.unixMs > t1) continue;
        GraphMark gm;
        gm.x = X(m.unixMs);
        gm.tone = m.kind == focusenv::MarkKind::Keep ? MarkTone::Keep
                : m.ok ? MarkTone::AfGood : MarkTone::AfPoor;
        g.marks.push_back(gm);
    }
    return g;
}

// "last 2.4 h", "last 25 min" for the axis.
inline std::wstring SpanText(int64_t spanMs) {
    wchar_t b[40];
    const int64_t s = spanMs / 1000;
    if (s < 90 * 60) std::swprintf(b, 40, L"last %lld min", (long long)((s + 30) / 60));
    else std::swprintf(b, 40, L"last %.1f h", s / 3600.0);
    return b;
}

inline std::wstring AgeText(int64_t ageS) {
    wchar_t b[48];
    if (ageS < 0) return L"just now";
    if (ageS < 90) return L"just now";
    if (ageS < 90 * 60) { std::swprintf(b, 48, L"%lld min ago", (long long)((ageS + 30) / 60)); return b; }
    if (ageS < 36 * 3600) { std::swprintf(b, 48, L"%.1f h ago", ageS / 3600.0); return b; }
    std::swprintf(b, 48, L"%lld days ago", (long long)(ageS / 86400));
    return b;
}

// hist: the window's history (may be empty); fit: the model for the
// target and filter in use, or null; last: the newest run on record for
// this rig and train, or null; nowUnix: seconds; dewRisk as the weather
// gives it.
inline Readout Build(const focusenv::History& hist, const focustemp::Fit* fit,
                     const afrun::Run* last, int64_t nowUnix, const std::string& dewRisk) {
    Readout r;
    wchar_t b[200];
    const bool hasNow = hist.HasNow();
    const focusenv::Sample now = hasNow ? hist.Now() : focusenv::Sample{};

    // 1. Where focus is, and which way the tube is going.
    if (hasNow && std::isfinite(now.focPos)) {
        Line l; l.tone = Tone::Accent;
        std::swprintf(b, 200, L"FOCUS %.0f", now.focPos);
        l.shortText = b;
        const double rate = focusenv::RateCPerHour(hist.Points(), &focusenv::Sample::focC);
        l.text = b;
        if (std::isfinite(rate)) {
            std::swprintf(b, 200, L"   trend %+.1f°C/h (%+.1f°F/h)", rate, rate * 1.8);
            l.text += b;
        }
        r.lines.push_back(l);
    }

    // 2. The last autofocus run, and whether to trust it.
    if (last) {
        Line l;
        const std::wstring age = AgeText(nowUnix - last->unixSec);
        const afrun::Fit& f = last->fit;
        const bool good = f.verdict == "good" || f.verdict.empty();
        std::wstring head = L"AF " + age;
        std::wstring body;
        if (last->result != 0) { std::swprintf(b, 200, L"   best %d", last->result); body += b; }
        if (std::isfinite(f.r2)) { std::swprintf(b, 200, L"   R² %.2f", f.r2); body += b; }
        if (last->fit.verdict == "no curve") {
            body += L"   no curve recorded";
            l.tone = Tone::Dim;
        } else if (good) {
            body += L"   trusted";
            l.tone = Tone::Text;
        } else {
            std::wstring v = f.verdict == "failed" ? L"FAILED" : L"POOR";
            std::wstring why(f.why.begin(), f.why.end());
            body += L"   " + v + (why.empty() ? L"" : L": " + why);
            l.tone = Tone::Warn;
            l.shortText = head + L"   " + v;
        }
        l.text = head + body;
        if (l.shortText.empty()) {
            l.shortText = head;
            if (std::isfinite(f.r2)) { std::swprintf(b, 200, L"   R² %.2f", f.r2); l.shortText += b; }
        }
        r.lines.push_back(l);
    }

    // 3. How far the temperature has moved since then, and what the model
    //    puts on it.
    double baseC = NAN;
    if (const focusenv::Marker* m = hist.LastSweep(); m && std::isfinite(m->focC)) baseC = m->focC;
    else if (last && std::isfinite(last->focC) && nowUnix - last->unixSec < 12 * 3600) baseC = last->focC;
    if (hasNow && std::isfinite(baseC) && std::isfinite(now.focC)) {
        Line l; l.tone = Tone::Accent;
        const double dT = now.focC - baseC;
        l.text = L"since AF " + focusenv::DeltaCF(dT);
        l.shortText = l.text;
        if (fit && fit->ok) {
            const double steps = fit->Shift(baseC, now.focC);
            if (std::isfinite(steps)) {
                std::swprintf(b, 200, L", about %+.0f steps%ls", steps,
                              fit->confident ? L"" : L" (model not trusted yet)");
                l.text += b;
                std::swprintf(b, 200, L", %+.0f steps%ls", steps, fit->confident ? L"" : L"?");
                l.shortText += b;
            }
        }
        r.lines.push_back(l);
    }

    // 4. The temperatures that drive it.
    if (hasNow && (std::isfinite(now.focC) || std::isfinite(now.airC))) {
        Line l;
        l.tone = (dewRisk == "warning" || dewRisk == "elevated") ? Tone::Warn : Tone::Text;
        l.text = L"Focuser " + TempCFShort(now.focC, 0);
        l.shortText = l.text;
        if (std::isfinite(now.airC)) {
            l.text += L"   Air " + TempCFShort(now.airC, 1);
            if (std::isfinite(now.focC)) l.text += L"   Tube-air " + focusenv::DeltaCF(now.focC - now.airC);
            l.shortText += L"   Air " + TempCFShort(now.airC, 0);
        }
        if (l.tone == Tone::Warn) { l.text += L"   DEW RISK"; l.shortText += L"   DEW"; }
        r.lines.push_back(l);
    }
    r.graph = BuildGraph(hist);
    return r;
}

} // namespace raduk::core::focushud
