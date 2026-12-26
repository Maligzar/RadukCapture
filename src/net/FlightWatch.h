#pragma once
// ============================================================
// FlightWatch.h -- phase 204.1: each aircraft's path through this sky
//
// Phase 204.0 (FlightFeed.h) gives a position, a height, a speed and a
// track for each aircraft round the site; phase 213.0 (sky/AircraftSky.h)
// turns one position into altitude, azimuth and range from the site. This
// joins the two: an aircraft's dead-reckoned path over the next seconds,
// one point a step, as seen from the site, so the map, the preview label
// (204.2), the recording's tag (204.3) and the crossing warning (204.4)
// all ask one question the same way: how close does it come to where the
// scope points, when, and how fast is it moving across the sky?
//
// Height: the GNSS height when the feed has it, else the pressure
// altitude corrected by the day's sea-level pressure (NaN = no weather,
// used as it is). The dead reckoning stops at kFlightMaxExtrapolateSec
// after the fix, so an older fix gives a shorter path; the path only ever
// says what the fix can support.
//
// Accuracy, inferred from the plan's budget and not yet measured: a fix
// 10 s old is good to about 100 m along its track, about 0.6 deg at 10 km.
// So from the internet feed this can say "near the field"; only a fresh
// fix from a receiver can say "in the field".
//
// Phase 204.2 adds the camera's field: which aircraft are in it, or will
// cross it or pass within one field of it in the next 30 s, and the line
// the preview shows for the first of them ("AAL1234 B738 31,000 ft, 12 km
// - crosses in 8 s"). The line sits in the view's information band, off
// the image (phase 207's layout contract), so it never covers the planet.
//
// Phase 204.3 adds the looks a recording keeps: for each aircraft, the
// closest it comes to the field's centre over the next moment (a little
// more than the second between looks, so no moment falls between two),
// handed to core/AircraftRun.h when it is within kAircraftRunNearDeg.
//
// Phase 204.4 adds the warning before a crossing: when an aircraft's path
// goes through the frame in the next 30 s, the notification bar says so
// with a countdown, once a second, and an audible cue sounds once (with
// rig.ini AudioCues=1). One warning a pass: the same aircraft is not
// warned of again for a minute after its pass ends.
//
// Pure: no Windows. tests/flight_watch.cpp gates it.
// ============================================================

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <map>
#include <string>
#include <vector>

#include "FlightFeed.h"
#include "../core/AircraftRun.h"
#include "../sky/AircraftSky.h"

namespace raduk::net {

struct FlightSite {
    double latDeg = 0.0, lonDeg = 0.0, elevM = 0.0;
};

// The height to place a predicted position at: the feed's GNSS height as
// dead-reckoned, else the pressure altitude (dead-reckoned the same way)
// corrected by the day's pressure.
inline double PredictedHeightFt(const Aircraft& a, const PredictedPosition& p, double seaLevelHpa) {
    const double ft = std::isfinite(p.altFt) ? p.altFt : a.BestAltFt();
    if (a.AltIsGeometric()) return ft;
    return raduk::sky::PressureAltToTrueFt(ft, seaLevelHpa);
}

// UNVERIFIED(item 188): a predicted pass matched against a plane seen crossing near the scope
// The aircraft's path as seen from the site, from now to aheadSec later
// (or as far as its fix can be dead-reckoned), one point every stepSec.
// Empty when it cannot be placed now.
inline std::vector<raduk::sky::AirTrackPt> AircraftSkyTrack(const Aircraft& a, double nowUnix,
                                                            const FlightSite& site, double seaLevelHpa,
                                                            double aheadSec = 30.0, double stepSec = 1.0) {
    std::vector<raduk::sky::AirTrackPt> out;
    if (a.onGround || !a.HasAlt() || stepSec <= 0.0) return out;
    const int n = (int)std::floor(aheadSec / stepSec + 1e-9);
    out.reserve((size_t)n + 1);
    for (int i = 0; i <= n; ++i) {
        const double t = i * stepSec;
        const PredictedPosition p = PredictAircraft(a, nowUnix + t);
        if (!p.ok) break;
        const double ft = PredictedHeightFt(a, p, seaLevelHpa);
        if (!std::isfinite(ft)) break;
        const auto l = raduk::sky::AircraftLookAt(site.latDeg, site.lonDeg, site.elevM, p.latDeg, p.lonDeg, ft);
        raduk::sky::AirTrackPt q;
        q.t = t; q.altDeg = l.altDeg; q.azDeg = l.azDeg; q.rangeKm = l.rangeKm;
        out.push_back(q);
    }
    return out;
}

// ── Phase 204.2: the camera's field ─────────────────────────

// Where the scope points and how big the camera's field is.
struct ScopeField {
    bool   valid = false;
    double altDeg = 0.0, azDeg = 0.0;
    double radiusDeg = 0.0;     // centre to corner: inside this is in the frame
    double widthDeg = 0.0;      // the field's long side: "within one field"
};

// The field from the plate scale and the frame (ROI) in pixels.
// UNVERIFIED(item 189): a plane predicted in the field matched against a streak crossing the frame
inline ScopeField FieldFromOptics(double altDeg, double azDeg, double arcsecPerPx, int widthPx, int heightPx) {
    ScopeField f;
    if (!(arcsecPerPx > 0.0) || widthPx <= 0 || heightPx <= 0 || !std::isfinite(altDeg) || !std::isfinite(azDeg))
        return f;
    f.valid = true;
    f.altDeg = altDeg; f.azDeg = azDeg;
    f.radiusDeg = arcsecPerPx * std::hypot((double)widthPx, (double)heightPx) / 2.0 / 3600.0;
    f.widthDeg = arcsecPerPx * (double)(std::max)(widthPx, heightPx) / 3600.0;
    return f;
}

struct FieldPass {
    std::string hex, label, type;
    double heightFt = NAN, rangeKm = 0.0;
    raduk::sky::AirApproach pass;    // the closest it comes to the field's centre
    bool inFieldNow = false;         // inside the frame now
    bool crossesField = false;       // inside the frame at its closest, within the look-ahead
};

// Every aircraft in the field, or passing within one field of it, above
// the horizon, in the next aheadSec: those in the frame now first, then
// those crossing it soonest, then the near misses soonest.
inline std::vector<FieldPass> PassesNearField(const std::vector<Aircraft>& aircraft, double nowUnix,
                                              const FlightSite& site, double seaLevelHpa,
                                              const ScopeField& field, double aheadSec = 30.0) {
    std::vector<FieldPass> out;
    if (!field.valid || field.altDeg <= 0.0) return out;
    const double nearDeg = field.radiusDeg + field.widthDeg;
    for (const auto& a : aircraft) {
        const auto path = AircraftSkyTrack(a, nowUnix, site, seaLevelHpa, aheadSec);
        if (path.empty()) continue;
        const auto ap = raduk::sky::ClosestApproach(path, field.altDeg, field.azDeg);
        if (!ap.ok) continue;
        const bool nowIn = path[0].altDeg > 0.0 && ap.sepNowDeg <= field.radiusDeg;
        if (!nowIn && (ap.minSepDeg > nearDeg || ap.altAtMinDeg <= 0.0)) continue;
        FieldPass f;
        f.hex = a.hex; f.label = a.Label(); f.type = a.type;
        const auto p0 = PredictAircraft(a, nowUnix);
        f.heightFt = PredictedHeightFt(a, p0, seaLevelHpa);
        f.rangeKm = path[0].rangeKm;
        f.pass = ap;
        f.inFieldNow = nowIn;
        f.crossesField = ap.minSepDeg <= field.radiusDeg;
        out.push_back(std::move(f));
    }
    auto rank = [](const FieldPass& f) { return f.inFieldNow ? 0 : f.crossesField ? 1 : 2; };
    std::stable_sort(out.begin(), out.end(), [&](const FieldPass& x, const FieldPass& y) {
        if (rank(x) != rank(y)) return rank(x) < rank(y);
        return x.pass.tMinSec < y.pass.tMinSec;
    });
    return out;
}

// The preview's line for one pass: who, how high, how far, and when.
// "AAL1234 B738 31,000 ft, 12 km - in the field"
// "AAL1234 B738 31,000 ft, 12 km - crosses in 8 s"
// "N123AB 4,500 ft, 3 km - passes 0.6 deg off in 14 s"
inline std::string FieldPassText(const FieldPass& f) {
    std::string s = f.label;
    if (!f.type.empty()) s += " " + f.type;
    const std::string ft = raduk::sky::FeetText(f.heightFt);
    if (!ft.empty()) s += " " + ft;
    char b[96];
    std::snprintf(b, sizeof(b), ", %.0f km", f.rangeKm);
    s += b;
    const int t = (int)std::lround(f.pass.tMinSec);
    if (f.inFieldNow)          std::snprintf(b, sizeof(b), " - in the field");
    else if (f.crossesField)   std::snprintf(b, sizeof(b), " - crosses in %d s", t);
    else                       std::snprintf(b, sizeof(b), " - passes %.1f deg off in %d s", f.pass.minSepDeg, t);
    s += b;
    return s;
}

// ── Phase 204.3: what a recording keeps ─────────────────────

// Each aircraft's closest approach to the field's centre between now and
// windowSec on, when that is within nearDeg and above the horizon. Looks
// taken about once a second with a window a little longer overlap, so a
// crossing between two looks is still caught at its closest.
inline std::vector<raduk::core::AircraftSighting> RunSightings(const std::vector<Aircraft>& aircraft, double nowUnix,
                                                               const FlightSite& site, double seaLevelHpa,
                                                               const ScopeField& field, double windowSec = 1.5,
                                                               double nearDeg = raduk::core::kAircraftRunNearDeg) {
    std::vector<raduk::core::AircraftSighting> out;
    if (!field.valid || field.altDeg <= 0.0) return out;
    for (const auto& a : aircraft) {
        const auto path = AircraftSkyTrack(a, nowUnix, site, seaLevelHpa, windowSec, windowSec);
        if (path.empty()) continue;
        raduk::sky::AirApproach ap;
        if (path.size() >= 2) ap = raduk::sky::ClosestApproach(path, field.altDeg, field.azDeg);
        else {
            ap.ok = true;
            ap.sepNowDeg = ap.minSepDeg = raduk::sky::SkySepDeg(path[0].altDeg, path[0].azDeg, field.altDeg, field.azDeg);
            ap.altAtMinDeg = path[0].altDeg; ap.rangeAtMinKm = path[0].rangeKm;
        }
        if (!ap.ok || ap.minSepDeg > nearDeg || ap.altAtMinDeg <= 0.0) continue;
        raduk::core::AircraftSighting s;
        s.hex = a.hex; s.label = a.Label(); s.type = a.type;
        s.heightFt = PredictedHeightFt(a, PredictAircraft(a, nowUnix + ap.tMinSec), seaLevelHpa);
        s.rangeKm = ap.rangeAtMinKm;
        s.sepDeg = ap.minSepDeg;
        s.atUnix = nowUnix + ap.tMinSec;
        s.nowUnix = nowUnix;
        s.inField = ap.minSepDeg <= field.radiusDeg;
        out.push_back(std::move(s));
    }
    return out;
}

// ── Phase 204.4: a warning before a crossing ────────────────

// UNVERIFIED(item 191): the countdown's seconds checked against a plane crossing where the tube points
class CrossingWarner {
public:
    enum class Kind { None, First, Update, Now, Clear };
    struct Say {
        Kind kind = Kind::None;
        std::string text;      // the notification bar's words
        bool cue = false;      // sound the cue (only on First)
    };
    static constexpr double kRewarnSec = 60.0;   // the same aircraft, after its pass

    // Once a second with PassesNearField's list (empty when there is no
    // feed, no field or nothing near).
    Say Tick(const std::vector<FieldPass>& passes, double nowUnix) {
        for (auto it = m_done.begin(); it != m_done.end();)
            it = nowUnix - it->second > kRewarnSec ? m_done.erase(it) : std::next(it);
        Say s;
        const FieldPass* ahead = nullptr;     // the soonest crossing still to come
        const FieldPass* inNow = nullptr;     // the one warned of, in the frame now
        for (const auto& p : passes) {
            if (!ahead && p.crossesField && !p.inFieldNow && p.pass.tMinSec >= 0.5) ahead = &p;
            if (!m_hex.empty() && p.hex == m_hex && p.inFieldNow) inNow = &p;
        }
        if (ahead && ahead->hex != m_hex && m_done.count(ahead->hex)) ahead = nullptr;
        if (ahead) {
            const bool fresh = ahead->hex != m_hex;
            if (fresh && !m_hex.empty()) m_done[m_hex] = nowUnix;
            m_hex = ahead->hex;
            m_saidNow = false;
            s.kind = fresh ? Kind::First : Kind::Update;
            s.cue = fresh;
            char b[64];
            std::snprintf(b, sizeof(b), " crosses the field in %d s", (int)std::lround(ahead->pass.tMinSec));
            s.text = "Aircraft: " + Who(*ahead) + b;
            return s;
        }
        if (inNow) {
            if (m_saidNow) return s;
            m_saidNow = true;
            s.kind = Kind::Now;
            s.text = "Aircraft: " + Who(*inNow) + " in the field now";
            return s;
        }
        if (!m_hex.empty()) {
            m_done[m_hex] = nowUnix;
            m_hex.clear();
            m_saidNow = false;
            s.kind = Kind::Clear;
        }
        return s;
    }

private:
    static std::string Who(const FieldPass& p) {
        std::string w = p.label;
        if (!p.type.empty()) w += " " + p.type;
        const std::string ft = raduk::sky::FeetText(p.heightFt);
        if (!ft.empty()) w += " at " + ft;
        return w;
    }
    std::string m_hex;                          // the aircraft being warned of
    bool m_saidNow = false;
    std::map<std::string, double> m_done;       // warned of, and when its pass ended
};

} // namespace raduk::net
