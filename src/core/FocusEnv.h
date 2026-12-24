#pragma once
// ============================================================
//  FocusEnv -- phase 174.4: what the "Focus and temperature" window draws
//
//  The owner, 2026-12-12: "As the temp changes, focus needs to adjust.
//  Seeing this as a graphical line would help us establish telemetry
//  between focus settings, temp, humidity, cloud conditions." So the
//  window that showed two temperature traces now shows, on one time axis:
//
//    focus position, with each autofocus run and keeper move marked;
//    the focuser's and the camera's temperature, the area's air
//      temperature and dew point (from the weather source), and up to
//      kAux more temperatures from a source plugged in later (the dew
//      heater controller);
//    humidity and cloud, 0-100.
//
//  and beside them focus against temperature, every night shifted onto
//  the latest night's offset, with the model's line through them
//  (core/FocusTempModel.h fits within a night; this only draws it).
//
//  Humidity and cloud are context, for dew and transparency. They are
//  not model inputs: nothing here or in the model fits focus to them.
//
//  The sensor is not the mirror. The EAF reads the air at the back of the
//  tube, in whole degrees, and the mirror follows the air some time later.
//  So the window shows the focuser's trend (degrees per hour, in the unit
//  chosen in Settings) and how far the
//  tube is from the air: a tube still well above the air, or a fast
//  trend, is a tube still settling, and a focus set then will walk.
//
//  Pure: no windows.h. tests/focus_temp_model.cpp gates it ("focus env").
// ============================================================

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cwchar>
#include <deque>
#include <map>
#include <string>
#include <vector>

#include "FocusTempModel.h"
#include "TempText.h"

namespace raduk::core::focusenv {

// No reading. The EAF answers -273 (with an error the app did not check)
// while its motor is turned by hand; a closed device used to plot as 0 C.
// Both are gaps now, and so is anything no sensor beside a telescope reads.
inline double CleanC(double c, bool open = true) {
    if (!open || !std::isfinite(c) || c < -60.0 || c > 85.0) return NAN;
    return c;
}

// Temperatures from a source plugged in later: the Celestron Smart
// DewHeater Controller's air sensor, a heater strap's reading. Each slot
// has a name (its telemetry sensor name, "dew_controller_air"); a slot
// with no name is unused and draws nothing.
constexpr int kAux = 3;   // 2026-12-23: 3 -- the dew ring, the camera's strap, the controller's air

struct Sample {
    int64_t unixMs = 0;
    double focPos = NAN;                     // steps
    double focC = NAN, camC = NAN;           // the focuser's and the camera sensor's
    double airC = NAN, dewC = NAN;           // the area's, from the weather source, when fresh
    double humPct = NAN, cloudPct = NAN;
    double aux[kAux] = {NAN, NAN, NAN};
    double sharpPct = NAN;                   // 174.6: the live sharpness, focus drifting between runs
};

enum class MarkKind { Sweep, Keep };
struct Marker {
    int64_t unixMs = 0;
    MarkKind kind = MarkKind::Sweep;
    int from = 0, to = 0;
    bool ok = true;
    double focC = NAN;        // the focuser's reading at the time
};

// The window's memory. Every reading becomes Now() (the header line);
// one in every periodMs is kept for the chart, up to cap of them
// (10 s and 4320: twelve hours, a whole night).
class History {
public:
    explicit History(int64_t periodMs = 10000, size_t cap = 4320, size_t markCap = 200)
        : m_period(periodMs), m_cap(cap), m_markCap(markCap) {}

    // True when the reading was kept as a point.
    bool Push(const Sample& s) {
        m_now = s; m_hasNow = true;
        if (!m_pts.empty() && s.unixMs < m_pts.back().unixMs - 60000) {
            // The clock went back (a time sync): an axis that runs
            // backwards draws nonsense, so start again.
            m_pts.clear(); m_marks.clear();
        }
        if (!m_pts.empty() && s.unixMs - m_pts.back().unixMs < m_period) return false;
        m_pts.push_back(s);
        while (m_pts.size() > m_cap) m_pts.pop_front();
        while (!m_marks.empty() && m_marks.front().unixMs < m_pts.front().unixMs) m_marks.pop_front();
        return true;
    }
    void Mark(const Marker& m) {
        m_marks.push_back(m);
        while (m_marks.size() > m_markCap) m_marks.pop_front();
    }
    bool HasNow() const { return m_hasNow; }
    const Sample& Now() const { return m_now; }
    const std::deque<Sample>& Points() const { return m_pts; }
    const std::deque<Marker>& Markers() const { return m_marks; }
    // The newest autofocus run, or null.
    const Marker* LastSweep() const {
        for (auto it = m_marks.rbegin(); it != m_marks.rend(); ++it)
            if (it->kind == MarkKind::Sweep && it->ok) return &*it;
        return nullptr;
    }

    std::string auxName[kAux];    // empty: slot unused
    // 2026-12-23: the slot's key on the panel ("RING", "SCOPE"); empty: AUX1/AUX2.
    std::wstring auxKey[kAux];

private:
    int64_t m_period;
    size_t m_cap, m_markCap;
    std::deque<Sample> m_pts;
    std::deque<Marker> m_marks;
    Sample m_now;
    bool m_hasNow = false;
};

// A lane's vertical range over the finite values, never narrower than
// floorSpan. The floor keeps whole-degree steps and a few steps of focus
// jitter from being stretched into what looks like a swing.
struct Range {
    double lo = NAN, hi = NAN;
    bool Valid() const { return std::isfinite(lo) && std::isfinite(hi) && hi > lo; }
};
inline Range RangeOf(const std::vector<double>& v, double floorSpan) {
    Range r;
    for (double x : v) {
        if (!std::isfinite(x)) continue;
        r.lo = std::isfinite(r.lo) ? std::min(r.lo, x) : x;
        r.hi = std::isfinite(r.hi) ? std::max(r.hi, x) : x;
    }
    if (!std::isfinite(r.lo)) return Range{};
    if (r.hi - r.lo < floorSpan) {
        const double mid = 0.5 * (r.lo + r.hi);
        r.lo = mid - 0.5 * floorSpan; r.hi = mid + 0.5 * floorSpan;
    } else {
        const double pad = 0.05 * (r.hi - r.lo);   // nothing drawn on the edge
        r.lo -= pad; r.hi += pad;
    }
    return r;
}

// How fast a temperature is moving, C per hour: the least-squares line
// through the last windowMs of points. NaN until the readings cover half
// the window. The EAF reads whole degrees, so this is coarse: one step
// inside the window reads as about 1.5 times the true rate. An hour's
// window keeps that to what a glance needs (cooling fast, steady,
// warming), which is all the header claims; the chart shows the steps.
inline double RateCPerHour(const std::deque<Sample>& pts, double Sample::*field,
                           int64_t windowMs = 60 * 60000) {
    if (pts.empty()) return NAN;
    const int64_t end = pts.back().unixMs, from = end - windowMs;
    double n = 0, sx = 0, sy = 0, sxx = 0, sxy = 0;
    int64_t first = end;
    for (auto it = pts.rbegin(); it != pts.rend() && it->unixMs >= from; ++it) {
        const double y = (*it).*field;
        if (!std::isfinite(y)) continue;
        const double x = (it->unixMs - end) / 3600000.0;   // hours
        n += 1; sx += x; sy += y; sxx += x * x; sxy += x * y;
        first = std::min(first, it->unixMs);
    }
    if (n < 4 || end - first < windowMs / 2) return NAN;
    const double den = n * sxx - sx * sx;
    if (std::fabs(den) < 1e-12) return NAN;
    return (n * sxy - sx * sy) / den;
}

// ── focus against temperature ──────────────────────────────

struct ScatterPoint {
    double tempC = NAN;
    double pos = NAN;      // settled position, shifted onto the latest night's offset
    bool paired = false;   // its night had two points a whole degree apart (it shaped the slope)
    bool latest = false;   // the latest night's own point
    std::string id;        // 174.6: the run's sweep id, so the window can ring the run on view
};
struct Scatter {
    std::vector<ScatterPoint> pts;
    bool line = false;                  // the fit's line can be drawn
    double slope = NAN, intercept = NAN;
    double tLo = NAN, tHi = NAN;        // the line's extent
    int night = 0;                      // the night whose offset the positions are on
    std::wstring caption;
};

// "2026-12-12" for a NightOf() value (the evening the night began).
inline std::string NightText(int night) {
    // days since 1970-01-01 to a civil date (Howard Hinnant's algorithm)
    int64_t z = (int64_t)night + 719468;
    const int64_t era = (z >= 0 ? z : z - 146096) / 146097;
    const unsigned doe = (unsigned)(z - era * 146097);
    const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const unsigned mp = (5 * doy + 2) / 153;
    const unsigned d = doy - (153 * mp + 2) / 5 + 1;
    const unsigned m = mp < 10 ? mp + 3 : mp - 9;
    const int64_t y = (int64_t)yoe + era * 400 + (m <= 2);
    char b[40];
    std::snprintf(b, sizeof b, "%04d-%02d-%02d", (int)y, (int)m, (int)d);
    return b;
}

// The chart's caption: the model's slope and what it rests on, or why
// there is no line. In the unit chosen in Settings (2026-12-15), worked out
// when it is drawn so a change of unit shows at once. anyPoints: the
// target and filter have at least one point.
inline std::wstring ScatterCaption(const focustemp::Fit& f, bool anyPoints, const focustemp::Minimums& m = {},
                                   TempUnit u = CurrentTempUnit()) {
    if (!anyPoints) return L"No autofocus runs for this target and filter yet";
    const std::string why = focustemp::WhyText(f, m, u);
    wchar_t b[256];
    if (!f.ok) {
        std::swprintf(b, 256, L"No line yet: %hs", why.c_str());
        return b;
    }
    // Steps per degree: per degree F is per degree C over 1.8.
    const double perDeg = f.slope / TempDeltaIn(1.0, u);
    if (f.confident)
        std::swprintf(b, 256, L"%+.0f steps/%ls, scatter %.0f; %d points, %d nights",
                      perDeg, TempUnitSymbol(u), f.scatter, f.points, f.nights);
    else
        std::swprintf(b, 256, L"%+.0f steps/%ls, not trusted yet: %hs",
                      perDeg, TempUnitSymbol(u), why.c_str());
    return b;
}

inline Scatter BuildScatter(const std::vector<focustemp::Point>& all, const focustemp::Fit& f,
                            const focustemp::Minimums& m = {}) {
    Scatter s;
    std::map<int, std::vector<const focustemp::Point*>> byNight;
    for (const auto& p : all)
        // Holds and keeper moves are not where focus was measured (2026-12-19).
        if (p.key == f.key && p.Measured() && std::isfinite(p.tempC)) byNight[p.night].push_back(&p);
    s.caption = ScatterCaption(f, !byNight.empty(), m);
    if (byNight.empty()) return s;
    if (!f.ok) {
        // No slope: the latest night as it was, nothing shifted.
        const auto& [night, mine] = *byNight.rbegin();
        s.night = night;
        for (const auto* p : mine) s.pts.push_back({p->tempC, (double)p->settled, false, true, p->sweepId});
        return s;
    }
    s.night = f.latestNight;
    for (const auto& [night, mine] : byNight) {
        std::vector<double> icpt;
        double lo = mine.front()->tempC, hi = lo;
        for (const auto* p : mine) {
            icpt.push_back(p->settled - f.slope * p->tempC);
            lo = std::min(lo, p->tempC); hi = std::max(hi, p->tempC);
        }
        std::sort(icpt.begin(), icpt.end());
        const size_t k = icpt.size();
        const double c = k % 2 ? icpt[k / 2] : 0.5 * (icpt[k / 2 - 1] + icpt[k / 2]);
        const bool paired = (hi - lo) >= m.pairC;
        for (const auto* p : mine)
            s.pts.push_back({p->tempC, p->settled - c + f.intercept, paired, night == f.latestNight, p->sweepId});
    }
    s.line = true;
    s.slope = f.slope; s.intercept = f.intercept;
    s.tLo = f.tMin - 0.5; s.tHi = f.tMax + 0.5;
    return s;
}

// ── the header line ────────────────────────────────────────

// A temperature difference to the tenth of a degree, and never "-0.0":
// a 0.04 C change printed "+0.0°C (+0.1°F)" before (the owner's
// screenshot, 2026-12-14). Shown since 2026-12-15 in the one unit chosen
// in Settings (TempDelta), from this rounded value.
inline double Tenth(double c) {
    if (!std::isfinite(c)) return c;
    const double r = std::round(c * 10.0) / 10.0;
    return r == 0.0 ? 0.0 : r;
}

// How far the focuser's temperature has moved since the last autofocus,
// and what the model puts on it. One calculation for the window's header
// and the main view's HUD, which disagreed (-33 steps against -0) on the
// owner's screenshot, 2026-12-14. The baseline is this session's last
// run, else baseFallbackC (the newest run on record, when recent). The
// steps come from the change as shown, so "+0.0" is always 0 steps.
struct SinceAf {
    bool ok = false;           // a baseline and a reading
    double dC = NAN;           // to a tenth of a degree
    bool haveSteps = false;    // the model gives a number
    double steps = NAN;        // whole steps, never -0
    bool confident = false;
};
inline SinceAf SinceAutofocus(const History& h, const focustemp::Fit* fit, double baseFallbackC = NAN) {
    SinceAf r;
    if (!h.HasNow() || !std::isfinite(h.Now().focC)) return r;
    double base = baseFallbackC;
    if (const Marker* m = h.LastSweep(); m && std::isfinite(m->focC)) base = m->focC;
    if (!std::isfinite(base)) return r;
    r.ok = true;
    r.dC = Tenth(h.Now().focC - base);
    if (fit && fit->ok) {
        const double s = std::round(fit->Shift(0.0, r.dC));
        if (std::isfinite(s)) {
            r.haveSteps = true;
            r.steps = s == 0.0 ? 0.0 : s;
            r.confident = fit->confident;
        }
    }
    return r;
}

// "+120 steps", "0 steps".
inline std::wstring StepsText(double steps) {
    wchar_t b[40];
    if (steps == 0.0) return L"0 steps";
    std::swprintf(b, 40, L"%+.0f steps", steps);
    return b;
}

struct WeatherNote {
    std::string source;     // "internal" | "leoben", empty when no fresh reading
    int64_t ageS = -1;
    std::string state;      // why there is none
};

// Two lines. The first is the air at the scope; the second is focus.
inline std::wstring HeaderAir(const Sample& n, const WeatherNote& wx) {
    // 2026-12-15: in the one unit chosen in Settings (it was both).
    std::wstring s = L"Focuser " + Temp(n.focC, 0);
    s += L"   Air ";
    if (std::isfinite(n.airC)) {
        wchar_t b[64];
        std::swprintf(b, 64, L" (%hs, %lld min)", wx.source.c_str(), (long long)(std::max<int64_t>(wx.ageS, 0) / 60));
        s += Temp(n.airC, 1) + b;
        s += L"   Tube-air " + TempDelta(n.focC - n.airC);
    } else {
        s += L"-- (" + std::wstring(wx.state.empty() ? L"no weather" : std::wstring(wx.state.begin(), wx.state.end())) + L")";
    }
    if (std::isfinite(n.dewC)) {
        s += L"   Dew point " + Temp(n.dewC, 1);
        if (std::isfinite(n.airC)) s += L", " + TempDelta(n.airC - n.dewC) + L" below air";
    }
    wchar_t b[64];
    if (std::isfinite(n.humPct)) { std::swprintf(b, 64, L"   RH %.0f%%", n.humPct); s += b; }
    if (std::isfinite(n.cloudPct)) { std::swprintf(b, 64, L"   Cloud %.0f%%", n.cloudPct); s += b; }
    return s;
}

inline std::wstring HeaderFocus(const History& h, const focustemp::Fit* fit, double baseFallbackC = NAN) {
    const Sample& n = h.Now();
    std::wstring s;
    wchar_t b[160];
    if (std::isfinite(n.focPos)) { std::swprintf(b, 160, L"Focus %.0f", n.focPos); s += b; }
    else s += L"Focus --";
    const double rate = RateCPerHour(h.Points(), &Sample::focC);
    if (std::isfinite(rate)) s += L"   Trend " + TempRate(rate);
    else s += L"   Trend: under 15 min of readings";
    if (const SinceAf sa = SinceAutofocus(h, fit, baseFallbackC); sa.ok) {
        s += L"   Since autofocus " + TempDelta(sa.dC);
        if (sa.haveSteps)
            s += L", about " + StepsText(sa.steps) + (sa.confident ? L"" : L" (model not trusted yet)");
    }
    return s;
}

} // namespace raduk::core::focusenv
