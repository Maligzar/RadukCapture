#pragma once
// ============================================================
//  JupiterPlan.h -- phase 144: Jupiter's events put to work
//
//  Phase 137 lists the Red Spot's transits and the moons' events on J.
//  This turns them into answers the rest of the app can use:
//
//    OnDisc(jd)        what is on the disc at that moment: the Red Spot
//                      within its window of the meridian, moons and
//                      shadows crossing, moons hidden.
//    Prime             a moment worth the derotation window: the Red
//                      Spot near the meridian, or a moon or its shadow
//                      on the disc. Autorun does not spend one on a
//                      focus sweep (AutorunRunner, deferFocusInPrime).
//    PrimeEndJd        when the present prime spell ends, for the log.
//    TonightLines      the next hours for the assistant's snapshot.
//
//  Phase 225: NextGrs is the one answer to "when is the Red Spot next on
//  the meridian", read by the object panel's RED SPOT row and the main
//  view's dock line alike (tests/grs_data.cpp holds them to it). Each
//  transit carries its +- from the database's backtest when the figure
//  came from there (GrsModel::Sigma68Min), and GrsPassLine says the whole
//  pass: on the disc from 2h29m before (90 degrees of System II), well
//  placed within 50 minutes, off the disc 2h29m after.
//
//  Phase 215.0: the owner, 2026-12-20, "So when Jupiter shows it's always
//  telling the viewer when the next GRS event is". GrsEvents splits each
//  pass into its five moments (into view, well placed, on the meridian,
//  past its best, out of view), and NextGrs also finds the next of those
//  the site sees: the dock line shows it, and the object panel shows it
//  under the transit when it is not the transit itself. Both look three
//  days ahead (kGrsLookDays), so a daylight transit or a Jupiter below the
//  horizon is skipped to the next one seen rather than ending in "none".
//
//  The Red Spot window is +-50 minutes of its transit: about +-30 deg
//  of longitude at System II's rate. That is the usual amateur reckoning
//  for "well placed" (inferred from common practice, not a measured
//  limit); foreshortening grows quickly beyond it. A constant here, not
//  a setting, until a night says otherwise.
//
//  Pure: tests/jupiter_plan.cpp.
// ============================================================

#include "JupiterEvents.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

namespace raduk::sky::jupiter {

// System II turns once in 9h 55m 40.6s.
inline constexpr double kSysIIDegPerMin = 360.0 / 595.677;
inline constexpr double kGrsWindowMin   = 50.0;
// From the limb to the meridian: a quarter turn of System II, 2h29m.
inline constexpr double kGrsOnDiscMin   = 90.0 / kSysIIDegPerMin;
// Phase 215.0: how far ahead NextGrs looks for a pass the site sees.
// Jupiter is up some part of every night for most of the year, and a pass
// comes every 9h56m, so three days always finds one in season; out of
// season (Jupiter near the Sun) the screens say none is seen.
inline constexpr double kGrsLookDays    = 3.0;

// ── Phase 215.0: the five moments of a pass ──
enum class GrsStage { IntoView, WellPlaced, Meridian, PastBest, OutOfView };

// The object panel's words: "comes into view", "well placed", "on the
// meridian", "past its best", "goes out of view".
inline const char* GrsStageWords(GrsStage s) {
    switch (s) {
        case GrsStage::IntoView:   return "comes into view";
        case GrsStage::WellPlaced: return "well placed";
        case GrsStage::Meridian:   return "on the meridian";
        case GrsStage::PastBest:   return "past its best";
        case GrsStage::OutOfView:  return "goes out of view";
    }
    return "";
}
// The dock's short words: "into view", "well placed", "CM", "past best",
// "out of view".
inline const char* GrsStageShort(GrsStage s) {
    switch (s) {
        case GrsStage::IntoView:   return "into view";
        case GrsStage::WellPlaced: return "well placed";
        case GrsStage::Meridian:   return "CM";
        case GrsStage::PastBest:   return "past best";
        case GrsStage::OutOfView:  return "out of view";
    }
    return "";
}
// Minutes from the transit to each moment: the limb is a quarter turn of
// System II away (2h29m), "well placed" is +-kGrsWindowMin.
// UNVERIFIED(item 187): the spot seen coming onto and leaving the disc at these times
inline double GrsStageOffsetMin(GrsStage s) {
    switch (s) {
        case GrsStage::IntoView:   return -kGrsOnDiscMin;
        case GrsStage::WellPlaced: return -kGrsWindowMin;
        case GrsStage::Meridian:   return 0.0;
        case GrsStage::PastBest:   return  kGrsWindowMin;
        case GrsStage::OutOfView:  return  kGrsOnDiscMin;
    }
    return 0.0;
}

struct GrsEvent {
    GrsStage stage = GrsStage::Meridian;
    double   jd = 0;          // UT of the moment
    double   transitJd = 0;   // the pass it belongs to
};

// Minutes from the Red Spot's transit: negative before it, positive
// after, within half a rotation.
inline double GrsMinutesFromMeridian(const GrsModel& g, double jd) {
    double a = CentralMeridians(jd).sysII - g.LongitudeAt(jd);
    while (a > 180) a -= 360;
    while (a < -180) a += 360;
    return a / kSysIIDegPerMin;
}

struct DiscState {
    double grsMin = 0;          // GrsMinutesFromMeridian
    bool   grsNear = false;     // within kGrsWindowMin
    std::vector<Event> active;  // events under way at the moment
    bool Prime() const {
        if (grsNear) return true;
        for (const auto& e : active)
            if (e.kind == Kind::Transit || e.kind == Kind::ShadowTransit) return true;
        return false;
    }
};

inline DiscState OnDisc(double jd, const GrsModel& g, const std::vector<Event>& events) {
    DiscState d;
    d.grsMin = GrsMinutesFromMeridian(g, jd);
    d.grsNear = std::fabs(d.grsMin) <= kGrsWindowMin;
    for (const auto& e : events)
        if (e.startJd <= jd && jd <= e.endJd) d.active.push_back(e);
    return d;
}

// "Red Spot 12 min past the meridian; Io shadow transit; Europa transit",
// or "" when nothing is on or behind the disc.
inline std::string DiscLine(const DiscState& d) {
    std::string out;
    auto add = [&](const std::string& s) { if (!out.empty()) out += "; "; out += s; };
    if (d.grsNear) {
        char b[64];
        const int m = (int)std::lround(d.grsMin);
        if (m == 0)     snprintf(b, sizeof(b), "Red Spot on the meridian");
        else if (m < 0) snprintf(b, sizeof(b), "Red Spot %d min before the meridian", -m);
        else            snprintf(b, sizeof(b), "Red Spot %d min past the meridian", m);
        add(b);
    }
    for (const auto& e : d.active)
        add(std::string(MoonName(e.moon)) + " " + KindName(e.kind));
    return out;
}

// When the prime spell under way at jd ends: the latest end among what
// makes it prime, the Red Spot's window included. jd itself if not prime.
// One step only: an event starting inside the spell is not chained.
inline double PrimeEndJd(double jd, const GrsModel& g, const std::vector<Event>& events) {
    const DiscState d = OnDisc(jd, g, events);
    double end = jd;
    if (d.grsNear) end = (std::max)(end, jd + (kGrsWindowMin - d.grsMin) / 1440.0);
    for (const auto& e : d.active)
        if (e.kind == Kind::Transit || e.kind == Kind::ShadowTransit) end = (std::max)(end, e.endJd);
    return end;
}

// ── Phase 225: the next transit, one answer for every screen ──

// "+-5 min", or "" when the figure's error is not known.
inline std::string PlusMinus(double sigmaMin) {
    if (!(sigmaMin > 0.0)) return "";
    char b[32];
    std::snprintf(b, sizeof(b), "\xC2\xB1%ld min", (std::max)(1L, std::lround(sigmaMin)));
    return b;
}

// Phase 215.0: every moment of the passes that falls in [fromJd, toJd],
// in time order. A pass whose transit lies just outside still gives the
// moments that fall inside (its limb crossings are 2h29m away).
inline std::vector<GrsEvent> GrsEvents(const GrsModel& g, double fromJd, double toJd) {
    std::vector<GrsEvent> out;
    const double pad = kGrsOnDiscMin / 1440.0 + 1e-6;
    for (double t : GrsTransits(g, fromJd - pad, toJd + pad))
        for (GrsStage s : { GrsStage::IntoView, GrsStage::WellPlaced, GrsStage::Meridian,
                            GrsStage::PastBest, GrsStage::OutOfView }) {
            const double x = t + GrsStageOffsetMin(s) / 1440.0;
            if (x >= fromJd && x <= toJd) out.push_back({ s, x, t });
        }
    std::stable_sort(out.begin(), out.end(), [](const GrsEvent& a, const GrsEvent& b) { return a.jd < b.jd; });
    return out;
}

struct GrsOutlook {
    bool   nearNow = false;     // within kGrsWindowMin of the meridian at jd
    double minFromMeridian = 0; // GrsMinutesFromMeridian at jd
    double transitJd = 0;       // the transit under way when nearNow, else the next; 0 if none in kGrsLookDays
    bool   seen = false;        // `up` holds at transitJd (true when there is no `up`)
    double sigmaMin = 0;        // GrsModel::Sigma68Min at transitJd; 0 when not known
    double ageDays = 0;         // GrsModel::AgeDays at jd
    bool   stale = false;       // past GrsModel::kStaleDays
    // Phase 215.0: the next moment of any pass after jd that the site
    // sees, else the next at all with nextSeen false; next.jd 0 if none.
    GrsEvent next;
    bool   nextSeen = false;
    double nextSigmaMin = 0;    // GrsModel::Sigma68Min at next.jd
};

// The transit to show at jd: the one under way, else the next the site
// sees within kGrsLookDays (`up`: Jupiter up and the sky dark), else the
// next at all with seen false. Beside it, the next moment of any pass the
// site sees (215.0), found the same way.
inline GrsOutlook NextGrs(const GrsModel& g, double jd, const std::function<bool(double)>& up) {
    GrsOutlook o;
    o.minFromMeridian = GrsMinutesFromMeridian(g, jd);
    o.nearNow = std::fabs(o.minFromMeridian) <= kGrsWindowMin;
    o.ageDays = g.AgeDays(jd);
    o.stale = o.ageDays > GrsModel::kStaleDays;
    if (o.nearNow) {
        o.transitJd = jd - o.minFromMeridian / 1440.0;
        o.seen = !up || up(jd);
    } else {
        double any = 0.0;
        for (double x : GrsTransits(g, jd, jd + kGrsLookDays)) {
            if (any == 0.0) any = x;
            if (!up || up(x)) { o.transitJd = x; o.seen = true; break; }
        }
        if (o.transitJd == 0.0) o.transitJd = any;
    }
    if (o.transitJd > 0.0) o.sigmaMin = g.Sigma68Min(o.transitJd);
    // Strictly after jd: a moment under way now is not "next".
    const double after = jd + 0.5 / 86400.0;
    GrsEvent any;
    for (const GrsEvent& e : GrsEvents(g, after, jd + kGrsLookDays)) {
        if (any.jd == 0.0) any = e;
        if (!up || up(e.jd)) { o.next = e; o.nextSeen = true; break; }
    }
    if (!o.nextSeen) o.next = any;
    if (o.next.jd > 0.0) o.nextSigmaMin = g.Sigma68Min(o.next.jd);
    return o;
}

// The main view's short line, the next moment the site sees (215.0):
// "GRS into view 0h40m +-5m", "GRS well placed 1h10m", "GRS CM 1h12m +-5m",
// "GRS past best 0h38m", "GRS out of view 2h17m"; near the meridian, where
// it is now: "GRS CM +12m"; "GRS none seen 3d" when no moment is; " old
// fix" when the longitude is stale.
inline std::string GrsDockLine(const GrsOutlook& o, double jd) {
    char b[64];
    double sigma = 0.0;
    if (o.nearNow) {
        const long m = std::lround(o.minFromMeridian);
        if (m == 0) std::snprintf(b, sizeof(b), "GRS on CM");
        else        std::snprintf(b, sizeof(b), "GRS CM %+ldm", m);
        sigma = o.sigmaMin;
    } else if (o.next.jd > 0.0 && o.nextSeen) {
        const long m = (std::max)(0L, std::lround((o.next.jd - jd) * 1440.0));
        std::snprintf(b, sizeof(b), "GRS %s %ldh%02ldm", GrsStageShort(o.next.stage), m / 60, m % 60);
        sigma = o.nextSigmaMin;
    } else {
        std::snprintf(b, sizeof(b), "GRS none seen %.0fd", kGrsLookDays);
    }
    std::string s = b;
    if (sigma > 0.0) {
        char e[24]; std::snprintf(e, sizeof(e), " \xC2\xB1%ldm", (std::max)(1L, std::lround(sigma)));
        s += e;
    }
    if (o.stale) s += " old fix";
    return s;
}

// One transit's whole pass: "Red Spot on the meridian 03:12 UTC +-5 min
// (well placed 02:22 to 04:02; on the disc 00:43 to 05:41)".
inline std::string GrsPassLine(const GrsModel& g, double t) {
    std::string s = "Red Spot on the meridian " + HhMm(t) + " UTC";
    const std::string pm = PlusMinus(g.Sigma68Min(t));
    if (!pm.empty()) s += " " + pm;
    return s + " (well placed " + HhMm(t - kGrsWindowMin / 1440.0) + " to " + HhMm(t + kGrsWindowMin / 1440.0) +
           "; on the disc " + HhMm(t - kGrsOnDiscMin / 1440.0) + " to " + HhMm(t + kGrsOnDiscMin / 1440.0) + ")";
}

// The next `hours` for the assistant, one line each, time order: the Red
// Spot's transits and the moons' events, those for which `up` holds at
// either end (Jupiter up and the sky dark at the site; the caller judges
// that). Empty when there is nothing.
inline std::vector<std::string> TonightLines(double nowJd, double hours, const GrsModel& g,
                                             const std::vector<Event>& events,
                                             const std::function<bool(double)>& up) {
    struct Item { double jd; std::string text; };
    std::vector<Item> items;
    const double to = nowJd + hours / 24.0;
    for (double t : GrsTransits(g, nowJd - kGrsWindowMin / 1440.0, to)) {
        if (up && !up(t)) continue;
        items.push_back({t, GrsPassLine(g, t)});
    }
    for (const auto& e : events) {
        if (e.endJd < nowJd || e.startJd > to) continue;
        if (up && !up(e.startJd) && !up(e.endJd)) continue;
        items.push_back({e.startJd, EventLine(e)});
    }
    std::stable_sort(items.begin(), items.end(), [](const Item& a, const Item& b) { return a.jd < b.jd; });
    std::vector<std::string> out;
    for (auto& i : items) out.push_back(std::move(i.text));
    return out;
}

}  // namespace raduk::sky::jupiter
