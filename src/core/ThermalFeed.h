#pragma once
// ============================================================
// ThermalFeed.h -- phase 189.1: thermal readiness, wired.
//
// 189.0 (ThermalReadiness.h) is the model: the tube's cooling time
// constant fitted from the focuser's own readings, the mirror run forward
// at twice that, and a ready time or a stated trail. This feeds it from
// what the app already keeps: the Focus and temperature window's history
// (core/FocusEnv.h), a point every 10 s with the focuser's reading and the
// area's air from the weather source. Nothing new is read from a device.
//
// Which readings: the newest unbroken stretch with both a focuser reading
// and a fresh air temperature. A gap of more than five minutes in either
// (the focuser closed, the weather gone stale, the app restarted) starts
// the stretch again, because the model starts the mirror where the tube
// was at the stretch's first reading, and readings either side of a gap
// may not be the same evening's tube.
//
// One state the model leaves open: a tube that sits a steady degree or two
// off the air never gives the fit a cooling curve, so the model would say
// "learning" all night. When the stretch is 20 minutes long and the
// focuser has moved less than 0.3 C an hour over that time, this calls it
// Steady: probably settled, with the focuser or the weather reading off by
// that much (INFERRED: the weather is the area's, not the garden's, and
// the EAF reads in whole degrees).
//
// Pure: no windows.h. tests/thermal_feed.cpp gates it.
// ============================================================

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <deque>
#include <string>
#include <vector>

#include "FocusEnv.h"
#include "ThermalReadiness.h"

namespace raduk::core::thermalfeed {

enum class State {
    NoFocuser,   // no focuser reading now: nothing to say
    NoAir,       // a focuser reading but no fresh air temperature
    Learning,    // under 10 minutes, or no cooling yet to fit
    Cooling,     // fitted; the mirror is not there yet; a ready time
    Trailing,    // the air falls faster than the mirror can follow
    Ready,       // the mirror is within the threshold of the air
    Steady,      // not fitted, but the tube has stopped moving
};

inline const char* StateKey(State s) {
    switch (s) {
        case State::NoFocuser: return "no_focuser";
        case State::NoAir:     return "no_air";
        case State::Learning:  return "learning";
        case State::Cooling:   return "cooling";
        case State::Trailing:  return "trailing";
        case State::Ready:     return "ready";
        case State::Steady:    return "steady";
    }
    return "";
}

struct Config {
    ThermalConfig model;              // 189.0's defaults
    double maxGapSec      = 300.0;    // a longer gap starts the stretch again
    double steadySpanSec  = 1200.0;   // 20 minutes of readings ...
    double steadyRateCph  = 0.3;      // ... moving less than this
};

struct Now {
    State state = State::NoFocuser;
    ThermalVerdict v;                 // the model's verdict (when it ran)
    double spanMin = 0.0;             // the stretch the model saw
    double nowUnix = 0.0;             // the newest reading's time, seconds
    // Minutes until ready from the newest reading; 0 when ready; -1 unknown.
    double ReadyInMin() const {
        if (state == State::Ready) return 0.0;
        if (state == State::Cooling && v.readyAtSec > 0) return (v.readyAtSec - nowUnix) / 60.0;
        return -1.0;
    }
};

// The newest unbroken stretch of the history with both readings.
inline std::vector<ThermalSample> Stretch(const std::deque<focusenv::Sample>& pts,
                                          double maxGapSec = 300.0) {
    std::vector<ThermalSample> rev;
    int64_t later = 0;
    for (auto it = pts.rbegin(); it != pts.rend(); ++it) {
        if (!std::isfinite(it->focC) || !std::isfinite(it->airC)) {
            if (rev.empty()) continue;   // the newest points may still be filling in
            break;
        }
        if (!rev.empty() && (later - it->unixMs) > (int64_t)(maxGapSec * 1000.0)) break;
        ThermalSample s;
        s.tSec = it->unixMs / 1000.0;
        s.tubeC = it->focC;
        s.airC = it->airC;
        rev.push_back(s);
        later = it->unixMs;
    }
    return std::vector<ThermalSample>(rev.rbegin(), rev.rend());
}

inline Now Assess(const focusenv::History& h, const Config& cfg = {}) {
    Now n;
    if (!h.HasNow() || !std::isfinite(h.Now().focC)) return n;
    n.nowUnix = h.Now().unixMs / 1000.0;
    if (!std::isfinite(h.Now().airC)) { n.state = State::NoAir; return n; }

    std::vector<ThermalSample> s = Stretch(h.Points(), cfg.maxGapSec);
    // The newest stretch must reach the present: a stretch that ended an
    // hour ago says nothing about the tube now.
    if (s.empty() || n.nowUnix - s.back().tSec > cfg.maxGapSec) {
        n.state = State::Learning;
        n.v.tubeDeltaC = h.Now().focC - h.Now().airC;
        return n;
    }
    n.nowUnix = s.back().tSec;
    n.spanMin = (s.back().tSec - s.front().tSec) / 60.0;
    n.v = AssessThermal(s, cfg.model);

    if (n.v.fitted) {
        n.state = n.v.ready ? State::Ready
                : n.v.neverAtThisRate ? State::Trailing
                : State::Cooling;
        return n;
    }
    if (n.v.ready) { n.state = State::Ready; return n; }

    // Not fitted and not within the threshold: is the tube still moving?
    n.state = State::Learning;
    if (n.spanMin * 60.0 >= cfg.steadySpanSec) {
        std::deque<focusenv::Sample> tail;
        const int64_t from = (int64_t)((s.back().tSec - cfg.steadySpanSec) * 1000.0);
        for (const auto& p : h.Points())
            if (p.unixMs >= from && std::isfinite(p.focC)) tail.push_back(p);
        const double rate = focusenv::RateCPerHour(tail, &focusenv::Sample::focC,
                                                   (int64_t)(cfg.steadySpanSec * 1000.0));
        if (std::isfinite(rate) && std::fabs(rate) < cfg.steadyRateCph) n.state = State::Steady;
    }
    return n;
}

// Minutes rounded as the line says them: to the minute under 15, then to 5.
inline int RoundMinutes(double m) {
    if (!(m > 0)) return 0;
    if (m < 15) return (int)std::lround(std::max(1.0, m));
    return (int)(std::lround(m / 5.0) * 5);
}

// One line of text and a short form, in the unit chosen in Settings.
struct Text {
    std::wstring text, shortText;
    enum class Tone { Text, Warn, Dim } tone = Tone::Text;
};

inline Text Describe(const Now& n) {
    Text t;
    wchar_t b[96];
    switch (n.state) {
        case State::NoFocuser:
            break;
        case State::NoAir:
            t.text = L"Mirror readiness needs the air temperature (weather)";
            t.shortText = L"Mirror: no air temperature";
            t.tone = Text::Tone::Dim;
            break;
        case State::Learning:
            t.text = L"Mirror: tube " + TempDelta(n.v.tubeDeltaC) + L" against the air, learning how fast it cools";
            t.shortText = L"Mirror: learning, tube " + TempDelta(n.v.tubeDeltaC);
            t.tone = Text::Tone::Dim;
            break;
        case State::Steady:
            t.text = L"Mirror: tube steady at " + TempDelta(n.v.tubeDeltaC) + L" against the air, probably settled";
            t.shortText = L"Mirror: tube steady, probably settled";
            t.tone = Text::Tone::Dim;
            break;
        case State::Ready:
            t.text = n.v.fitted ? L"Mirror about " + TempDelta(n.v.mirrorDeltaC) + L" against the air: ready"
                                : L"Mirror: tube " + TempDelta(n.v.tubeDeltaC) + L" against the air: ready";
            t.shortText = L"Mirror ready";
            break;
        case State::Cooling: {
            const std::wstring d = TempDelta(n.v.mirrorDeltaC);
            const double m = n.ReadyInMin();
            if (m > 0) {
                std::swprintf(b, 96, L"%d min", RoundMinutes(m));
                t.text = L"Mirror about " + d + L" against the air, ready in about " + b;
                t.shortText = L"Mirror " + d + L", ready ~" + b;
            } else {
                t.text = L"Mirror about " + d + L" against the air, not ready within 6 hours";
                t.shortText = L"Mirror " + d + L", not ready";
            }
            t.tone = Text::Tone::Warn;
            break;
        }
        case State::Trailing: {
            const bool falling = n.v.airRateCPerHour < 0;
            t.text = L"Mirror about " + TempDelta(n.v.mirrorDeltaC) + L"; the air is " +
                     (falling ? L"falling " : L"rising ") +
                     TempRate(std::fabs(n.v.airRateCPerHour)).substr(1) + L", so it will trail by about " +
                     TempDelta(std::fabs(n.v.steadyLagC)).substr(1) + L" while that lasts";
            t.shortText = L"Mirror " + TempDelta(n.v.mirrorDeltaC) + L", trailing the air";
            t.tone = Text::Tone::Warn;
            break;
        }
    }
    return t;
}

// The [THERMAL] log line, in Celsius like every log.
inline std::string LogLine(const Now& n) {
    char b[256];
    std::snprintf(b, sizeof b,
                  "state=%s span=%.0fmin tube-air=%+.1fC fitted=%d tau=%.0fmin mirror_tau=%.0fmin "
                  "mirror-air=%+.1fC air_rate=%+.2fC/h trail=%.2fC ready_in=%.0fmin",
                  StateKey(n.state), n.spanMin, n.v.tubeDeltaC, n.v.fitted ? 1 : 0, n.v.tauMin,
                  n.v.mirrorTauMin, n.v.mirrorDeltaC, n.v.airRateCPerHour, n.v.steadyLagC, n.ReadyInMin());
    return b;
}

} // namespace raduk::core::thermalfeed
