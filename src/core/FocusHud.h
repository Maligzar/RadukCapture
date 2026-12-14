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
// ============================================================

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

struct Readout {
    std::vector<Line> lines;   // empty: nothing to show yet
};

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
    return r;
}

} // namespace raduk::core::focushud
