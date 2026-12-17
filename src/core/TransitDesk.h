#pragma once
// ============================================================
// TransitDesk.h — phase 190.1: the transit planner in the app
//
// 190.0 (sky/TransitPlan.h) finds when a satellite crosses a body and
// how far to drive to be on the line. This is what the TRANSITS tab and
// the countdown need around it, kept pure so the bench rehearses it:
//
//  1. THE LIST. The chosen satellites (rig.ini TransitSatellites,
//     catalog numbers; the ISS, the Chinese station and Hubble unless
//     set) are taken from the cached elements, the newest set of each,
//     and searched for the next TransitDays days against the Moon, the
//     Sun, Venus, Mars, Jupiter and Saturn (sky/TransitBodies.h). Only
//     the stretches where the satellite is above the floor are searched
//     at 5 s, so three days of three satellites is seconds, not minutes.
//
//  2. ARMING. Refused, with the reason, for a transit too close or gone,
//     a Sun transit outside a solar session, and any body within the Sun
//     guard's keep-out of a risen Sun outside one. The guard on every
//     GoTo (phase 184) still has the last word when the mount moves; this
//     only says no early, while a person is reading.
//
//  3. THE COUNTDOWN. A minute before: point at the body (the same GoTo a
//     person makes, so its profile, the pointing map and the guard all
//     apply). Fifteen seconds before: lock the exposure where auto-
//     exposure has settled it on the body. Five seconds after: save the
//     retro ring, which was made to hold at least 20 s at arming, so the
//     crossing is kept however late anyone presses anything.
//
// The thread that runs the search is the only non-pure part, and it
// holds nothing the UI thread waits on.
// ============================================================

#include "SatSunGuard.h"
#include "../sky/TransitBodies.h"
#include "../sky/TransitPlan.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace raduk::core {

// The ISS, Tiangong (Tianhe) and Hubble: the three anyone images in
// transit, and three is a search of seconds.
inline constexpr const char* kTransitDefaultSatellites = "25544,48274,20580";
inline constexpr double kTransitDefaultDays = 3.0;
inline constexpr double kTransitMaxDays     = 7.0;   // elements are stale long before

// rig.ini TransitSatellites: catalog numbers, separated by commas, spaces
// or semicolons. Anything that is not a positive number is skipped, and
// a number given twice is kept once.
inline std::vector<int> ParseTransitCatalogs(const std::string& text) {
    std::vector<int> out;
    std::string tok;
    auto flush = [&]() {
        if (tok.empty()) return;
        char* end = nullptr;
        const long v = std::strtol(tok.c_str(), &end, 10);
        if (end && *end == '\0' && v > 0 && v < 10000000 &&
            std::find(out.begin(), out.end(), (int)v) == out.end())
            out.push_back((int)v);
        tok.clear();
    };
    for (char c : text) {
        if (c == ',' || c == ';' || c == ' ' || c == '\t') flush();
        else tok.push_back(c);
    }
    flush();
    return out;
}

inline double ClampTransitDays(double d) {
    if (!(d > 0.0)) return kTransitDefaultDays;
    return d > kTransitMaxDays ? kTransitMaxDays : (d < 0.25 ? 0.25 : d);
}

struct TransitRow {
    std::string sat;          // as the elements name it
    int catalog = 0;
    raduk::sky::Tle tle;
    raduk::sky::TransitEvent ev;
};

struct TransitPlanResult {
    std::vector<TransitRow> rows;
    std::vector<int> missing;   // asked for, not in the elements
    int searched = 0;           // satellites searched
};

namespace transit_desk_detail {

// The stretches where the satellite is above `minAltDeg`, padded so the
// 190.0 search has its two steps of run-up either side.
inline std::vector<std::pair<double, double>> UpWindows(const raduk::sky::Sgp4& s,
                                                        const raduk::sky::LunarObserver& o,
                                                        double startJd, double endJd,
                                                        double minAltDeg) {
    std::vector<std::pair<double, double>> out;
    const double step = 30.0 / 86400.0, pad = 40.0 / 86400.0;
    // A little under the floor, so a pass that just tops it at 30 s
    // spacing is not stepped over.
    const double floorDeg = minAltDeg - 3.0;
    bool up = false;
    double from = 0.0;
    for (double t = startJd; t <= endJd + step; t += step) {
        const raduk::sky::SatLook l = raduk::sky::SatLookAt(s, t, o);
        const bool nowUp = l.ok && l.altDeg > floorDeg;
        if (nowUp && !up) from = t - step;
        if (!nowUp && up) out.push_back({ (std::max)(startJd, from - pad), (std::min)(endJd, t + pad) });
        up = nowUp;
    }
    if (up) out.push_back({ (std::max)(startJd, from - pad), endJd });
    return out;
}

} // namespace transit_desk_detail

// Every crossing and near miss of the chosen satellites, soonest first.
inline TransitPlanResult PlanTransits(const std::vector<raduk::sky::Tle>& elements,
                                      const std::vector<int>& catalogs,
                                      const raduk::sky::LunarObserver& site,
                                      double startJd, double days,
                                      const std::vector<raduk::sky::TransitBody>& bodies,
                                      const raduk::sky::TransitSearch& cfg = {}) {
    TransitPlanResult res;
    days = ClampTransitDays(days);
    // The newest set of each catalog number: the groups overlap.
    std::map<int, const raduk::sky::Tle*> newest;
    for (const auto& t : elements) {
        if (!t.valid) continue;
        if (std::find(catalogs.begin(), catalogs.end(), t.catalog) == catalogs.end()) continue;
        auto it = newest.find(t.catalog);
        if (it == newest.end() || t.epochJd > it->second->epochJd) newest[t.catalog] = &t;
    }
    const double endJd = startJd + days;
    for (int cat : catalogs) {
        auto it = newest.find(cat);
        if (it == newest.end()) { res.missing.push_back(cat); continue; }
        const raduk::sky::Tle& tle = *it->second;
        raduk::sky::Sgp4 s;
        if (!s.Init(tle)) { res.missing.push_back(cat); continue; }
        ++res.searched;
        for (const auto& w : transit_desk_detail::UpWindows(s, site, startJd, endJd, cfg.minAltDeg)) {
            const double hours = (w.second - w.first) * 24.0;
            for (const auto& ev : raduk::sky::FindTransits(s, tle, site, bodies, w.first, hours, cfg)) {
                if (ev.jd < startJd || ev.jd > endJd) continue;
                TransitRow r;
                r.sat = tle.name.empty() ? std::to_string(cat) : tle.name;
                r.catalog = cat;
                r.tle = tle;
                r.ev = ev;
                res.rows.push_back(std::move(r));
            }
        }
    }
    std::sort(res.rows.begin(), res.rows.end(),
              [](const TransitRow& a, const TransitRow& b) { return a.ev.jd < b.ev.jd; });
    return res;
}

// ── Arming ───────────────────────────────────────────────────

struct TransitTiming {
    // UNVERIFIED(item 133): a minute is enough to slew, settle and let AE settle on the body before the lock
    double leadSec      = 60.0;   // point this long before
    double lockSec      = 15.0;   // lock the exposure this long before
    double keepAfterSec = 5.0;    // save the ring this long after
    double minArmSec    = 20.0;   // closer than this, the mount cannot get there
};

// The retro ring's length while a transit is armed: what is configured,
// but never less than this, so the ring holds the crossing at the save.
inline constexpr float kTransitRetroMinSec = 20.0f;
inline float TransitRetroSeconds(float configured) {
    return configured >= kTransitRetroMinSec ? configured : kTransitRetroMinSec;
}

// "" when the transit may be armed now, otherwise why not, for a person.
// sunGuardOn: false inside a solar session (or the emulator's
// RADUK_EMU_SUNGUARD=0), exactly what lifts the GoTo guard.
inline std::string TransitArmWhyNot(const TransitRow& r, double nowJd,
                                    const raduk::sky::LunarObserver& site, bool sunGuardOn,
                                    const TransitTiming& tm = {}) {
    char b[240];
    if (!site.set) return "set the observing site first";
    const double toGo = (r.ev.jd - nowJd) * 86400.0;
    if (toGo < 0.0) return "that transit has passed";
    if (toGo < tm.minArmSec) {
        std::snprintf(b, sizeof b, "too late to point: it is %.0f s away", toGo);
        return b;
    }
    if (r.ev.isSun && sunGuardOn)
        return "a Sun transit needs a solar session: fit the full-aperture filter, GoTo the Sun "
               "and confirm the filter in the Sun guard's dialog, then arm it";
    if (sunGuardOn) {
        const SunGuardConfig sg;
        const double sep = SunSepIfUp(r.ev.jd, site, r.ev.altDeg, r.ev.azDeg);
        if (sep >= 0.0 && sep < sg.keepOutDeg) {
            const bool the = r.ev.body == "Moon";
            std::snprintf(b, sizeof b, "%s%s is %.0f deg from the Sun then - nothing is pointed "
                          "within %.0f deg of it outside a solar session",
                          the ? "the " : "", r.ev.body.c_str(), sep, sg.keepOutDeg);
            return b;
        }
    }
    return "";
}

// ── The countdown ────────────────────────────────────────────

enum class TransitStage { Idle, Armed, Pointed, Locked, Done };
enum class TransitAction { None, Point, Lock, Save, Missed };

inline const char* TransitActionName(TransitAction a) {
    switch (a) {
        case TransitAction::Point:  return "point";
        case TransitAction::Lock:   return "lock";
        case TransitAction::Save:   return "save";
        case TransitAction::Missed: return "missed";
        default:                    return "none";
    }
}

// One action per call, the earliest due; call until None. Missed is
// when the PC slept or the loop stalled past the whole window before
// anything was pointed: nothing is moved for a crossing that is over.
struct TransitCountdown {
    TransitStage stage = TransitStage::Idle;
    double eventJd = 0.0;
    TransitTiming tm;

    void Arm(double jd, const TransitTiming& t = {}) { eventJd = jd; tm = t; stage = TransitStage::Armed; }
    void Cancel() { stage = TransitStage::Idle; }
    bool Active() const { return stage != TransitStage::Idle && stage != TransitStage::Done; }
    double SecondsTo(double nowJd) const { return (eventJd - nowJd) * 86400.0; }

    TransitAction Tick(double nowJd) {
        const double toGo = SecondsTo(nowJd);
        switch (stage) {
            case TransitStage::Armed:
                if (toGo < -tm.keepAfterSec) { stage = TransitStage::Done; return TransitAction::Missed; }
                if (toGo <= tm.leadSec) { stage = TransitStage::Pointed; return TransitAction::Point; }
                return TransitAction::None;
            case TransitStage::Pointed:
                if (toGo <= tm.lockSec) { stage = TransitStage::Locked; return TransitAction::Lock; }
                return TransitAction::None;
            case TransitStage::Locked:
                if (toGo <= -tm.keepAfterSec) { stage = TransitStage::Done; return TransitAction::Save; }
                return TransitAction::None;
            default:
                return TransitAction::None;
        }
    }
};

// ── Saying it ────────────────────────────────────────────────

// "T-01:23" before, "T+00:04" after.
inline std::string TransitCountdownText(double secondsTo) {
    const bool before = secondsTo >= 0.0;
    long s = (long)std::floor(std::fabs(secondsTo) + (before ? 0.999 : 0.0));
    char b[32];
    if (s >= 3600) std::snprintf(b, sizeof b, "T%c%ld:%02ld:%02ld", before ? '-' : '+', s / 3600, (s / 60) % 60, s % 60);
    else           std::snprintf(b, sizeof b, "T%c%02ld:%02ld", before ? '-' : '+', s / 60, s % 60);
    return b;
}

// The list's columns, past the local time the panel formats itself.
inline std::string TransitWhatText(const TransitRow& r) {
    std::string s = r.ev.crossing ? "crosses " : "misses ";
    s += r.ev.body;
    if (r.ev.isSun) s += " (solar session)";
    return s;
}

inline std::string TransitMissText(const raduk::sky::TransitEvent& e) {
    char b[64];
    if (e.crossing) std::snprintf(b, sizeof b, "%.2f s, %.0f\"", e.durationSec, e.sepArcsec);
    else            std::snprintf(b, sizeof b, "by %.0f\"", e.sepArcsec - e.radiusArcsec);
    return b;
}

inline std::string TransitDriveText(const raduk::sky::TransitEvent& e) {
    if (!e.driveSolved) return "-";
    char b[64];
    std::snprintf(b, sizeof b, "%.1f km %s%s (+/-%.1f)", e.driveKm,
                  e.driveNorthKm >= 0 ? "N" : "S", e.driveEastKm >= 0 ? "E" : "W", e.bandHalfWidthKm);
    return b;
}

// Where the centreline is: the site moved by the solved drive.
inline raduk::sky::LunarObserver TransitCentrelineSite(const raduk::sky::LunarObserver& site,
                                                       const raduk::sky::TransitEvent& e) {
    if (!e.driveSolved) return site;
    return raduk::sky::transit_detail::Moved(site, e.driveNorthKm, e.driveEastKm);
}

// A map of the centreline point, opened in the person's browser when
// they ask: OpenStreetMap, which needs no account. The address carries
// the place, which is the point of it; nothing else.
inline std::string TransitMapUrl(const raduk::sky::LunarObserver& site,
                                 const raduk::sky::TransitEvent& e) {
    const raduk::sky::LunarObserver c = TransitCentrelineSite(site, e);
    double lon = c.lonDeg;
    while (lon > 180.0) lon -= 360.0;
    while (lon < -180.0) lon += 360.0;
    char b[200];
    std::snprintf(b, sizeof b, "https://www.openstreetmap.org/?mlat=%.5f&mlon=%.5f#map=13/%.5f/%.5f",
                  c.latDeg, lon, c.latDeg, lon);
    return b;
}

// ── The search, off the UI thread ────────────────────────────

class TransitDesk {
public:
    ~TransitDesk() { if (m_worker.joinable()) m_worker.join(); }

    bool Busy() const { return m_busy.load(); }

    // Searches from `startJd` on a thread of its own. The elements are
    // read by the caller (they live on disk, SatDesk::ReadElements).
    void Refresh(std::vector<raduk::sky::Tle> elements, std::vector<int> catalogs,
                 raduk::sky::LunarObserver site, double startJd, double days, double minAltDeg) {
        if (m_busy.exchange(true)) return;
        if (m_worker.joinable()) m_worker.join();
        m_worker = std::thread([this, elements = std::move(elements), catalogs = std::move(catalogs),
                                site, startJd, days, minAltDeg]() {
            raduk::sky::TransitSearch cfg;
            cfg.minAltDeg = minAltDeg;
            TransitPlanResult r = PlanTransits(elements, catalogs, site, startJd, days,
                                               raduk::sky::StandardTransitBodies(), cfg);
            {
                std::lock_guard<std::mutex> lk(m_mutex);
                m_result = std::move(r);
            }
            m_fresh.store(true);
            m_busy.store(false);
        });
    }

    // True once, each time a search has finished.
    bool TakeFresh() { return m_fresh.exchange(false); }

    TransitPlanResult Result() const {
        std::lock_guard<std::mutex> lk(m_mutex);
        return m_result;
    }

private:
    mutable std::mutex m_mutex;
    TransitPlanResult m_result;
    std::atomic<bool> m_busy{false}, m_fresh{false};
    std::thread m_worker;
};

} // namespace raduk::core
