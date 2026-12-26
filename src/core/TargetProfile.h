#pragma once
// ============================================================
//  TargetProfile.h -- phase 221: the target's profile, all at once
//
//  Roadmap Track 1 row 10 (the owner picked it 2026-12-24): "Target
//  profile on selection: diameter, alt/az, central meridian, Red Spot,
//  moons, shadow transits". Every piece already existed -- the apparent
//  size (phase 3), the altitude and air masses (92), the central meridians,
//  the Red Spot and the moons' events (137, 144) -- but the sizes and the
//  altitude were on the object panel, and Jupiter's were only in the log
//  and the assistant. Row 10's "left": all of it on the panel at once.
//
//  This builds the rows the object panel draws under its figures, one line
//  each, label and text. Plain C++ with no Windows, so tests/target_profile
//  .cpp reaches every line. Nothing here is invented: each row is computed
//  from the ephemeris, rig.ini's Red Spot longitude, or JPL Horizons' moon
//  events as cached by JupiterDesk, and a row with nothing true to say is
//  left out, as everywhere on that panel.
//
//   WHERE          the compass point in words, rising or setting
//                  (the panel adds an AZIMUTH card beside ALTITUDE NOW)
//   LIT            the phase, for Mercury, Venus and Mars
//   CENTRAL MERIDIAN   Jupiter's Systems I, II and III
//   RED SPOT       on the disc now, or its next meridian time with its
//                  +- (phase 225), an amber note when it is over 60 days
//                  old, the next moment of a pass the site sees when that
//                  is not the transit (phase 215.0: into view, well
//                  placed, past its best, out of view), and where the
//                  longitude comes from
//   ON THE DISC    the moons and shadows crossing now
//   NEXT           the next moon or shadow events
//   FETCHED        how old those events are (phase 223.0, core/DataAge.h)
//
//  Phase 225: the Red Spot's longitude comes from a database of published
//  measurements (sky/GrsData.h) when there is one, and the transit time is
//  sky::jupiter::NextGrs, the same call the main view's dock line makes.
// ============================================================

#include "../sky/GrsData.h"
#include "../sky/JupiterPlan.h"
#include "DataAge.h"
#include "../sky/SkyObject.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

namespace raduk::core {

struct ProfileRow {
    std::string label;
    std::string text;
    bool        amber = false;   // a caution, not a fault
};

struct ProfileInput {
    std::string target;          // the app's name for it
    double jd = 0.0;             // UT
    bool   haveSky = false;      // alt/az known (the mount, or the ephemeris)
    double altDeg = 0.0, azDeg = 0.0;
    double climbDegPerMin = 0.0; // positive climbing; 0 unknown
    // Jupiter only.
    raduk::sky::jupiter::GrsModel grs;
    std::vector<raduk::sky::jupiter::Event> events;   // JupiterDesk's, around jd
    double eventsCoverToJd = 0.0;                     // how far the cache reaches
    std::function<bool(double)> up;                   // Jupiter up and dark at the site; empty: not known
    // Phase 223.0: the events' age, worded by core/DataAge.h.
    DataAge eventsAge;
    int64_t nowUnix = 0;
    bool    offline = false;                          // NetPolicy: configured or detected
};

// "SSE" for 157 deg: sixteen points, north through east.
inline const char* CompassPoint(double azDeg) {
    static const char* k[16] = { "N", "NNE", "NE", "ENE", "E", "ESE", "SE", "SSE",
                                 "S", "SSW", "SW", "WSW", "W", "WNW", "NW", "NNW" };
    double a = std::fmod(azDeg, 360.0);
    if (a < 0) a += 360.0;
    return k[(int)std::floor((a + 11.25) / 22.5) % 16];
}

// "in 2 h 10 min", "in 25 min", "now".
inline std::string InHowLong(double fromJd, double toJd) {
    const long m = std::lround((toJd - fromJd) * 1440.0);
    char b[48];
    if (m <= 0) return "now";
    if (m < 60) std::snprintf(b, sizeof(b), "in %ld min", m);
    else        std::snprintf(b, sizeof(b), "in %ld h %02ld min", m / 60, m % 60);
    return b;
}

inline bool IsNamed(const std::string& a, const char* b) {
    if (a.size() != std::strlen(b)) return false;
    for (size_t i = 0; i < a.size(); ++i)
        if (std::tolower((unsigned char)a[i]) != std::tolower((unsigned char)b[i])) return false;
    return true;
}

// UNVERIFIED(item 182): the rows checked against the sky and the preview on a
// clear night (the Red Spot's time, a moon crossing, Mars's phase).
inline std::vector<ProfileRow> TargetProfileRows(const ProfileInput& in) {
    namespace J = raduk::sky::jupiter;
    std::vector<ProfileRow> rows;
    char b[220];

    // WHERE: the altitude and azimuth have their cards; this says it in
    // words, and which way it is going.
    if (in.haveSky) {
        const char* way = "";
        if (in.altDeg <= 0.0) way = ", below the horizon";
        else if (in.climbDegPerMin > 0.002) way = ", rising";
        else if (in.climbDegPerMin < -0.002) way = ", setting";
        const char* height = in.altDeg <= 0.0 ? "" : in.altDeg < 20.0 ? "low " : in.altDeg > 70.0 ? "high " : "";
        std::snprintf(b, sizeof(b), "%sin the %s%s", height, CompassPoint(in.azDeg), way);
        rows.push_back({ "WHERE", b });
    }

    // LIT: only where the phase is worth a line (an outer planet is always
    // above 99% lit, Mars dips to 84%).
    for (const char* p : { "Mercury", "Venus", "Mars" }) {
        if (!IsNamed(in.target, p)) continue;
        const auto ph = raduk::sky::PlanetPhaseAt(p, in.jd);
        if (ph.valid) {
            std::snprintf(b, sizeof(b), "%.0f%% of the disc (phase angle %.0f\xC2\xB0)",
                          ph.illuminated * 100.0, ph.phaseAngleDeg);
            rows.push_back({ "LIT", b });
        }
    }

    if (!IsNamed(in.target, "Jupiter")) return rows;

    const auto m = J::CentralMeridians(in.jd);
    std::snprintf(b, sizeof(b), "System I %.1f\xC2\xB0   II %.1f\xC2\xB0   III %.1f\xC2\xB0", m.sysI, m.sysII, m.sysIII);
    rows.push_back({ "CENTRAL MERIDIAN", b });

    // RED SPOT: on the disc's middle now, else the next transit the site
    // sees (or the next at all, said so, when none is seen within a day).
    // Phase 225: from J::NextGrs, the one the main view's dock line reads.
    {
        const J::GrsOutlook o = J::NextGrs(in.grs, in.jd, in.up);
        std::string t;
        if (o.nearNow) {
            J::DiscState d; d.grsMin = o.minFromMeridian; d.grsNear = true;
            t = J::DiscLine(d);   // "Red Spot 12 min past the meridian"
            if (t.rfind("Red Spot ", 0) == 0) t = t.substr(9);
        } else if (o.transitJd > 0.0 && o.seen) {
            t = "next on the meridian " + J::HhMm(o.transitJd) + " UTC, " + InHowLong(in.jd, o.transitJd);
        } else if (o.transitJd > 0.0) {
            t = "next on the meridian " + J::HhMm(o.transitJd) + " UTC, with Jupiter not up here; none seen in the next 3 days";
        }
        if (!t.empty()) {
            const std::string pm = J::PlusMinus(o.sigmaMin);
            if (!pm.empty() && !o.nearNow) {   // "03:12 UTC +-5 min, in 2 h"
                const size_t at = t.find(" UTC");
                if (at != std::string::npos) t.insert(at + 4, " " + pm);
            }
            std::snprintf(b, sizeof(b), " (System II %.0f\xC2\xB0)", in.grs.LongitudeAt(in.jd));
            rows.push_back({ "RED SPOT", t + b });
        }
        if (o.stale) {
            std::snprintf(b, sizeof(b), "its longitude is %.0f days old: times may be minutes out", o.ageDays);
            rows.push_back({ t.empty() ? "RED SPOT" : "", b, true });   // under the transit row, no second label
        }
        // Phase 215.0: the next moment of a pass the site sees, the one the
        // dock line shows, when it is not the transit the row above names:
        // "next: comes into view 00:43 UTC +-5 min, in 40 min".
        if (o.next.jd > 0.0 && o.nextSeen && o.next.stage != J::GrsStage::Meridian) {
            std::string n = std::string("next: ") + J::GrsStageWords(o.next.stage) + " " + J::HhMm(o.next.jd) + " UTC";
            const std::string pm = J::PlusMinus(o.nextSigmaMin);
            if (!pm.empty()) n += " " + pm;
            rows.push_back({ t.empty() && !o.stale ? "RED SPOT" : "", n + ", " + InHowLong(in.jd, o.next.jd) });
        }
        // Where the longitude comes from: the database, or the owner's figure.
        rows.push_back({ "", "from " + raduk::sky::grs::SourceLine(in.grs) });
    }

    // ON THE DISC and NEXT: only from fetched events.
    if (in.eventsCoverToJd < in.jd) {
        if (AgeKnown(in.eventsAge))   // 223.0: a cache that no longer reaches now
            rows.push_back({ "MOONS", "events run out: " + AgeLine(in.eventsAge, in.nowUnix, in.offline) +
                                      " (they come from JPL Horizons when online)", true });
        else
            rows.push_back({ "MOONS", in.offline ? "events not fetched yet (offline; they come from JPL Horizons)"
                                                 : "events not fetched yet (they come from JPL Horizons when online)", true });
        return rows;
    }
    {
        std::string on;
        for (const auto& e : in.events)
            if (e.startJd <= in.jd && in.jd <= e.endJd &&
                (e.kind == J::Kind::Transit || e.kind == J::Kind::ShadowTransit)) {
                if (!on.empty()) on += "; ";
                on += std::string(J::MoonName(e.moon)) + " " + J::KindName(e.kind) + " until " + J::HhMm(e.endJd) + " UTC";
            }
        rows.push_back({ "ON THE DISC", on.empty() ? std::string("no moon or shadow crossing now") : on });
    }
    {
        int shown = 0;
        std::vector<const J::Event*> next;
        for (const auto& e : in.events)
            if (e.startJd > in.jd && e.startJd <= in.jd + 0.5) next.push_back(&e);
        std::sort(next.begin(), next.end(), [](const J::Event* a, const J::Event* c) { return a->startJd < c->startJd; });
        for (const auto* e : next) {
            if (in.up && !in.up(e->startJd) && !in.up(e->endJd)) continue;
            rows.push_back({ shown == 0 ? "NEXT" : "", J::EventLine(*e) + ", " + InHowLong(in.jd, e->startJd) });
            if (++shown == 2) break;
        }
    }
    // FETCHED (223.0): how old the events above are.
    if (AgeKnown(in.eventsAge)) {
        DataAge d = in.eventsAge;
        d.what += " (JPL Horizons)";
        rows.push_back({ "FETCHED", AgeLine(d, in.nowUnix, in.offline), AgeStale(d, in.nowUnix) });
    }
    return rows;
}

} // namespace raduk::core
