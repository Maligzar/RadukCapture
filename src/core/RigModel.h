#pragma once
// ============================================================
// RigModel.h -- phase 205.0: a model of this rig, learned from telemetry.db
// ============================================================
//
// The owner, 2026-12-19, choosing from three proposals: "Start the rig
// model". telemetry.db (phase 196) already holds every locked tracking
// sample with its altitude and azimuth, every lock loss, every focus sweep
// with its temperature, the focuser probe's temperature through the night and
// every GoTo's miss. Each feature reads its own slice as it runs; nothing
// asks what the whole history says about this scope. This does, term by
// term, and says how much each answer rests on:
//
//   1. TRACKING BY SKY REGION. Locked error (median, 90th percentile) per
//      10 degree altitude band and side of the meridian (azimuth < 180 is
//      east), with the hours locked there, the lock losses per hour and the
//      mount's own altitude and azimuth rates. A band whose median is more
//      than twice the best band's, or whose 90th percentile is past 6",
//      is where tracking needs help. The night of 2026-12-11/12 is the
//      example: 1.3 to 1.9" everywhere but west above 50 degrees, where it
//      was 3.1 and 4.8" with the azimuth rate at 26 and 69 deg/h.
//   2. ERROR AGAINST AZIMUTH RATE. Each locked minute's median error
//      against its median azimuth rate, fitted robustly (Theil-Sen). This
//      is the term a feed-forward stage would use: how much error each
//      10 deg/h of azimuth rate adds.
//   3. FOCUS PER DEGREE. core/FocusTempModel.h's own fit (within a night,
//      whole degrees, Theil-Sen), from the sweeps and followups in the
//      database rather than focus_history.jsonl, so it is the keeper's
//      verdict on the full history.
//   4. FOCUSER PROBE COOLING. The EAF's own temperature probe (the
//      `temperature` table, sensor "focuser", whole degrees) against hours
//      into the session, per night, and the camera sensor's lead over it.
//      MEASURED at the probe, which sits in the focuser housing. The rig
//      has three real temperature sensors (the owner, 2026-12-19): the PC,
//      the EAF and the camera. Nothing reads the tube, the mirror or the
//      air; that the probe falls because the night air does is INFERRED. With a confident focus slope (focus is fitted
//      against this same probe) it gives steps per hour: when a refocus
//      will be due.
//   5. GOTO ARRIVAL. Each arrival's miss, and whether the pointing model
//      has any points (align_point, schema 8, when present).
//
// ── The contract ────────────────────────────────────────────
//
//  * READ-ONLY. Load issues SELECTs only, on a connection opened read-only
//    by the caller. Nothing in the app acts on this model: stage 205.0 has
//    no consumer. Feed-forward tracking and pre-emptive refocus are later
//    stages that wait for a sky night proving the 2026-12-19 tracking and
//    alignment fixes.
//  * HARDWARE ONLY. Rows count only from sessions whose rig is "sky" (the
//    phase 196 rule: the emulator never teaches). A row whose session is
//    not one of them is dropped and counted.
//  * EVERY ANSWER CARRIES ITS EVIDENCE. Each term reports its samples,
//    nights and a confidence: NotEnough, OneNight (one night can describe
//    that night, not the scope) or Confident (two nights or more and the
//    term's own minimums). Nothing here is confident on one night.
//  * BAD ROWS ARE DROPPED, NOT GUESSED. An altitude outside -5..95, an
//    error below 0 or past 3600", a temperature past -60..80 C (the EAF
//    says -273 when it cannot read) is left out and counted.
//
// ── What can fail ───────────────────────────────────────────
//
//  * No database, or it will not open: Load is never reached; the caller
//    shows its reason. A query that fails: that term says "not read", the
//    rest go on, and the note says which.
//  * A table an older schema lacks (align_point before schema 8): the
//    term says "not recorded".
//  * A very long history: each table is read newest first up to
//    kMaxRows, and the note says when the cap was reached.
//
// Pure apart from the Query it is handed. tests/rig_model.cpp checks it on
// built data with known answers and on the recorded night of 2026-12-11/12
// (tests/data/rig_model). Plan: docs/Phase205-Plan-Rig-Model.md.
// ============================================================

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "FocusReplay.h"
#include "FocusTempModel.h"

namespace raduk::core::rigmodel {

// The same shape as telemetry::Query (core/SerDeleteGuard.h), so a
// SqliteReader's AsQuery() is handed straight in.
using Rows  = std::vector<std::vector<std::string>>;
using Query = std::function<bool(const std::string& sql, Rows& out)>;

inline constexpr int kMaxRows = 2000000;   // per table, newest first

// ── Inputs ──────────────────────────────────────────────────

struct TrackRow { int64_t session = 0, t = 0; double alt = NAN, az = NAN, err = NAN; };
struct LockLoss { int64_t session = 0, t = 0; std::string kind; };       // "lost" or "abandoned"
struct TempRow  { int64_t session = 0, t = 0; std::string sensor; double c = NAN; };
struct GotoMiss { int64_t session = 0, t = 0; std::string target; double missDeg = NAN; };

struct Inputs {
    std::set<int64_t> hardware;          // session ids with rig "sky"
    std::vector<TrackRow> track;         // stage "locked" only
    std::vector<LockLoss> losses;
    std::vector<TempRow>  temps;
    std::vector<GotoMiss> gotos;         // "arrive" rows with a miss
    std::string focusHistory;            // focus_sweep and focus_followup json, one per line
    int alignPoints = -1;                // -1: no align_point table
    std::vector<std::string> notes;      // what could not be read, and caps reached
};

// ── Rules and results ───────────────────────────────────────

struct Rules {
    int    bandSamples   = 600;    // ten minutes at the 1 Hz track sample
    int    nights        = 2;      // to be Confident
    double helpRatio     = 2.0;    // a band's median against the best band's
    double helpP90       = 6.0;    // arcsec
    int    minuteSamples = 20;     // a locked minute must hold this many samples
    int    rateMinutes   = 60;
    double rateSpanDegH  = 20.0;   // azimuth rate p10..p90 the rate fit needs
    double coolHours     = 2.0;    // a night's cooling needs this long a record
    int    gotoArrivals  = 10;
};

enum class Confidence { NotEnough, OneNight, Confident };

inline const char* ConfidenceText(Confidence c) {
    switch (c) {
        case Confidence::Confident: return "confident";
        case Confidence::OneNight:  return "one night only";
        default:                    return "not enough data";
    }
}

struct Band {
    char side = 'E';           // 'E' azimuth < 180, 'W' otherwise
    int lo = 0;                // altitude band [lo, lo + 10)
    int samples = 0;
    int nights = 0;
    double hours = 0.0;        // locked time in the band
    double median = NAN, p90 = NAN;           // arcsec
    double azRate = NAN, altRate = NAN;       // median deg/h, signed
    int losses = 0;
    double lossesPerHour = NAN;
    Confidence conf = Confidence::NotEnough;
    bool needsHelp = false;
};

struct RateFit {
    int minutes = 0, nights = 0;
    double rateP10 = NAN, rateP90 = NAN;      // |azimuth rate|, deg/h
    double slope = NAN;        // arcsec per deg/h
    double intercept = NAN;    // arcsec at zero azimuth rate
    double scatter = NAN;      // robust sigma of the minutes about the line, arcsec
    Confidence conf = Confidence::NotEnough;
    std::string why;
    double Per10() const { return slope * 10.0; }
};

struct NightCooling { int night = 0; double hours = NAN; double ratePerHour = NAN; double cameraLead = NAN; int samples = 0; };

struct Cooling {
    std::vector<NightCooling> nights;         // only nights long enough to fit
    double ratePerHour = NAN;                 // median over those nights, C/h (negative: cooling)
    double cameraLead = NAN;                  // median camera minus focuser, C
    Confidence conf = Confidence::NotEnough;
};

struct Pointing {
    int arrivals = 0, nights = 0;
    double median = NAN, p90 = NAN;           // degrees
    int alignPoints = -1;
    Confidence conf = Confidence::NotEnough;
};

struct Model {
    int nights = 0;                           // nights with any hardware row
    int64_t firstT = 0, lastT = 0;
    int dropped = 0;                          // rows left out (bad values, not hardware)
    std::vector<Band> bands;                  // sorted: side, then altitude
    RateFit rate;
    std::vector<focustemp::Fit> focus;
    // The tube's walk per degree is one number whatever the target. When
    // targets FocusTempModel calls confident disagree in sign or by more
    // than 3x, no slope is usable and this says why.
    std::string focusDisagree;
    double stepsPerHour = NAN;                // focus slope x cooling, when both are confident
    std::string stepsPerHourKey;
    Cooling cooling;
    Pointing pointing;
    int lost = 0, abandoned = 0;
    std::vector<std::string> notes;
};

// ── Small pure helpers ──────────────────────────────────────

inline double Quantile(std::vector<double> v, double q) {
    if (v.empty()) return NAN;
    std::sort(v.begin(), v.end());
    const double pos = q * (double)(v.size() - 1);
    const size_t i = (size_t)pos;
    const double f = pos - (double)i;
    return i + 1 < v.size() ? v[i] * (1.0 - f) + v[i + 1] * f : v[i];
}
inline double Median(const std::vector<double>& v) { return Quantile(v, 0.5); }

// The evening a session belongs to, from its start (session id = start ms).
inline int NightOfSession(int64_t sessionMs) { return focustemp::NightOf(sessionMs / 1000); }

// Azimuth change folded into -180..180.
// The evening a night number stands for, "2026-12-11" (days since 1970).
inline std::string NightDate(int night) {
    // Howard Hinnant's civil_from_days.
    long long z = night + 719468LL;
    const long long era = (z >= 0 ? z : z - 146096) / 146097;
    const unsigned doe = (unsigned)(z - era * 146097);
    const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const unsigned mp = (5 * doy + 2) / 153;
    const unsigned d = doy - (153 * mp + 2) / 5 + 1;
    const unsigned mo = mp < 10 ? mp + 3 : mp - 9;
    const long long y = (long long)yoe + era * 400 + (mo <= 2);
    char b[40];
    snprintf(b, sizeof b, "%04lld-%02u-%02u", y, mo, d);
    return b;
}

inline double AzDelta(double from, double to) {
    double d = std::fmod(to - from, 360.0);
    if (d > 180.0) d -= 360.0;
    if (d < -180.0) d += 360.0;
    return d;
}

// Theil-Sen over (x, y): median pairwise slope with |dx| >= minDx, then the
// median intercept. Above maxPoints the points are thinned by a fixed
// stride, so the cost stays bounded and the answer does not depend on luck.
inline bool TheilSen(const std::vector<std::pair<double, double>>& in, double minDx,
                     double& slope, double& intercept, double& scatter, size_t maxPoints = 600) {
    std::vector<std::pair<double, double>> p;
    const size_t stride = in.size() > maxPoints ? (in.size() + maxPoints - 1) / maxPoints : 1;
    for (size_t i = 0; i < in.size(); i += stride) p.push_back(in[i]);
    std::vector<double> s;
    for (size_t i = 0; i < p.size(); ++i)
        for (size_t j = i + 1; j < p.size(); ++j) {
            const double dx = p[j].first - p[i].first;
            if (std::fabs(dx) >= minDx) s.push_back((p[j].second - p[i].second) / dx);
        }
    if (s.empty()) return false;
    slope = Median(s);
    std::vector<double> c;
    for (const auto& q : in) c.push_back(q.second - slope * q.first);
    intercept = Median(c);
    std::vector<double> r;
    for (const auto& q : in) r.push_back(std::fabs(q.second - (intercept + slope * q.first)));
    scatter = 1.4826 * Median(r);
    return std::isfinite(slope) && std::isfinite(intercept);
}

inline Confidence ByNights(int nights, bool enough, const Rules& r) {
    if (!enough || nights <= 0) return Confidence::NotEnough;
    return nights >= r.nights ? Confidence::Confident : Confidence::OneNight;
}

// ── The fit ─────────────────────────────────────────────────

inline Model Fit(const Inputs& in, const Rules& r = {}) {
    Model m;
    m.notes = in.notes;
    std::set<int> allNights;
    auto hw = [&](int64_t s) { return in.hardware.count(s) != 0; };
    auto seen = [&](int64_t t) {
        if (!m.firstT || t < m.firstT) m.firstT = t;
        if (t > m.lastT) m.lastT = t;
    };

    // Tracking: good locked samples, per session in time order.
    std::map<int64_t, std::vector<TrackRow>> bySession;
    for (const auto& t : in.track) {
        if (!hw(t.session)) { ++m.dropped; continue; }
        if (!std::isfinite(t.alt) || !std::isfinite(t.az) || !std::isfinite(t.err) ||
            t.alt < -5.0 || t.alt > 95.0 || t.err < 0.0 || t.err > 3600.0) { ++m.dropped; continue; }
        bySession[t.session].push_back(t);
    }

    struct Acc { std::vector<double> err, az, alt; std::set<int> nights; double sec = 0.0; int losses = 0; };
    std::map<std::pair<char, int>, Acc> acc;
    auto keyOf = [](double alt, double az) {
        const int lo = (int)std::floor(alt / 10.0) * 10;
        return std::make_pair(az < 180.0 ? 'E' : 'W', lo);
    };
    // A locked minute: its errors, and its first and last sample for the
    // mount's rates. Rates come from the minute's ends, never from one
    // sample to the next: the mount's position is read about every 2 s and
    // the track sample every 1 s, so half the neighbouring pairs show no
    // motion at all and the other half twice the true rate.
    struct Minute { std::vector<double> err; TrackRow first, last; int night = 0; bool cut = false; };
    std::map<std::pair<int64_t, int64_t>, Minute> minutes;

    for (auto& [sid, rows] : bySession) {
        std::sort(rows.begin(), rows.end(), [](const TrackRow& a, const TrackRow& b) { return a.t < b.t; });
        const int night = NightOfSession(sid);
        allNights.insert(night);
        // The gap that still counts as one hold: three typical intervals, at least 10 s.
        std::vector<double> dts;
        for (size_t i = 1; i < rows.size(); ++i) dts.push_back((rows[i].t - rows[i - 1].t) / 1000.0);
        const double gap = (std::max)(10.0, 3.0 * (dts.empty() ? 1.0 : Median(dts)));
        for (size_t i = 0; i < rows.size(); ++i) {
            const auto& t = rows[i];
            seen(t.t);
            Acc& a = acc[keyOf(t.alt, t.az)];
            a.err.push_back(t.err);
            a.nights.insert(night);
            Minute& mn = minutes[{sid, t.t / 60000}];
            if (mn.err.empty()) mn.first = t;
            else if ((t.t - mn.last.t) / 1000.0 > gap) mn.cut = true;   // the hold broke inside the minute
            mn.last = t;
            mn.err.push_back(t.err);
            mn.night = night;
            if (i == 0) continue;
            const double dt = (t.t - rows[i - 1].t) / 1000.0;
            if (dt > 0.0 && dt <= gap) a.sec += dt;
        }
    }
    // Each minute's rates go to the band of its last sample.
    struct RatePoint { double rate, err; int night; };
    std::vector<RatePoint> ratePoints;
    for (const auto& [k, mn] : minutes) {
        const double dt = (mn.last.t - mn.first.t) / 1000.0;
        if (mn.cut || dt < 20.0) continue;
        const double azr = AzDelta(mn.first.az, mn.last.az) / dt * 3600.0;
        const double altr = (mn.last.alt - mn.first.alt) / dt * 3600.0;
        Acc& a = acc[keyOf(mn.last.alt, mn.last.az)];
        a.az.push_back(azr);
        a.alt.push_back(altr);
        if ((int)mn.err.size() >= r.minuteSamples) ratePoints.push_back({std::fabs(azr), Median(mn.err), mn.night});
    }

    // Lock losses, placed in the band of the last locked sample before them.
    for (const auto& l : in.losses) {
        if (!hw(l.session)) { ++m.dropped; continue; }
        if (l.kind == "lost") ++m.lost; else if (l.kind == "abandoned") ++m.abandoned; else continue;
        allNights.insert(NightOfSession(l.session));
        seen(l.t);
        auto it = bySession.find(l.session);
        if (it == bySession.end() || it->second.empty()) continue;
        const auto& rows = it->second;
        auto pos = std::upper_bound(rows.begin(), rows.end(), l.t,
                                    [](int64_t t, const TrackRow& r) { return t < r.t; });
        if (pos == rows.begin()) continue;
        --pos;
        if (l.t - pos->t > 120000) continue;   // no locked sample in the two minutes before it
        acc[keyOf(pos->alt, pos->az)].losses++;
    }

    double best = NAN;
    for (auto& [k, a] : acc) {
        Band b;
        b.side = k.first; b.lo = k.second;
        b.samples = (int)a.err.size();
        b.nights = (int)a.nights.size();
        b.hours = a.sec / 3600.0;
        b.median = Median(a.err);
        b.p90 = Quantile(a.err, 0.9);
        b.azRate = Median(a.az);
        b.altRate = Median(a.alt);
        b.losses = a.losses;
        b.lossesPerHour = b.hours > 0.0 ? b.losses / b.hours : NAN;
        b.conf = ByNights(b.nights, b.samples >= r.bandSamples, r);
        if (b.conf != Confidence::NotEnough && (!std::isfinite(best) || b.median < best)) best = b.median;
        m.bands.push_back(b);
    }
    for (auto& b : m.bands)
        b.needsHelp = b.conf != Confidence::NotEnough &&
                      ((std::isfinite(best) && b.median > r.helpRatio * best) || b.p90 > r.helpP90);

    // Error against azimuth rate, one point per locked minute.
    {
        std::vector<std::pair<double, double>> pts;
        std::vector<double> rates;
        std::set<int> nights;
        for (const auto& p : ratePoints) {
            pts.push_back({p.rate, p.err});
            rates.push_back(p.rate);
            nights.insert(p.night);
        }
        RateFit& f = m.rate;
        f.minutes = (int)pts.size();
        f.nights = (int)nights.size();
        f.rateP10 = Quantile(rates, 0.1);
        f.rateP90 = Quantile(rates, 0.9);
        const bool span = std::isfinite(f.rateP10) && f.rateP90 - f.rateP10 >= r.rateSpanDegH;
        const bool fitted = f.minutes >= 2 && TheilSen(pts, 1.0, f.slope, f.intercept, f.scatter);
        char why[160] = "";
        if (!fitted) snprintf(why, sizeof why, "%d locked minute(s): no line can be drawn", f.minutes);
        else if (f.minutes < r.rateMinutes) snprintf(why, sizeof why, "%d of %d locked minutes", f.minutes, r.rateMinutes);
        else if (!span) snprintf(why, sizeof why, "azimuth rate spans %.0f of %.0f deg/h", f.rateP90 - f.rateP10, r.rateSpanDegH);
        f.why = why;
        f.conf = ByNights(f.nights, fitted && f.why.empty(), r);
        if (f.conf == Confidence::OneNight) f.why = "one night: it describes that night, not the scope";
    }

    // Focus per degree: FocusTempModel's own rules on the database's history.
    m.focus = focustemp::FitAll(focustemp::PointsFromHistory(in.focusHistory));

    // The focuser probe's fall, per night (the EAF's sensor, whole degrees). Not the tube.
    {
        std::map<int, std::vector<const TempRow*>> foc;
        std::map<int, std::vector<double>> leads;
        std::map<std::pair<int64_t, int64_t>, double> focAt;    // (session, t) -> focuser C, for the camera's lead
        for (const auto& t : in.temps) {
            if (!hw(t.session)) { ++m.dropped; continue; }
            if (!std::isfinite(t.c) || t.c < -60.0 || t.c > 80.0) { ++m.dropped; continue; }
            if (t.sensor == "focuser") { foc[NightOfSession(t.session)].push_back(&t); focAt[{t.session, t.t}] = t.c; }
            allNights.insert(NightOfSession(t.session));
            seen(t.t);
        }
        for (const auto& t : in.temps) {
            if (t.sensor != "camera" || !hw(t.session) || !std::isfinite(t.c)) continue;
            auto it = focAt.find({t.session, t.t});
            if (it != focAt.end()) leads[NightOfSession(t.session)].push_back(t.c - it->second);
        }
        std::vector<double> rates, allLeads;
        for (auto& [night, rows] : foc) {
            std::sort(rows.begin(), rows.end(), [](const TempRow* a, const TempRow* b) { return a->t < b->t; });
            const double t0 = (double)rows.front()->t;
            std::vector<std::pair<double, double>> pts;
            for (const auto* r2 : rows) pts.push_back({(r2->t - t0) / 3.6e6, r2->c});
            NightCooling nc;
            nc.night = night;
            nc.samples = (int)rows.size();
            nc.hours = pts.back().first;
            nc.cameraLead = Median(leads[night]);
            if (std::isfinite(nc.cameraLead)) allLeads.push_back(nc.cameraLead);
            double ic = NAN, sc = NAN;
            if (nc.hours >= r.coolHours && TheilSen(pts, 0.25, nc.ratePerHour, ic, sc)) {
                rates.push_back(nc.ratePerHour);
                m.cooling.nights.push_back(nc);
            }
        }
        m.cooling.ratePerHour = Median(rates);
        m.cooling.cameraLead = Median(allLeads);
        m.cooling.conf = ByNights((int)rates.size(), !rates.empty(), r);
    }

    {
        const focustemp::Fit* lo = nullptr;
        const focustemp::Fit* hi = nullptr;
        for (const auto& f : m.focus) {
            if (!f.confident) continue;
            if (!lo || std::fabs(f.slope) < std::fabs(lo->slope)) lo = &f;
            if (!hi || std::fabs(f.slope) > std::fabs(hi->slope)) hi = &f;
        }
        bool oppositeSign = false;
        for (const auto& f : m.focus)
            for (const auto& g : m.focus)
                if (f.confident && g.confident && f.slope * g.slope < 0.0) oppositeSign = true;
        if (lo && hi && lo != hi && (oppositeSign || std::fabs(hi->slope) > 3.0 * (std::max)(std::fabs(lo->slope), 1.0))) {
            char b[200];
            snprintf(b, sizeof b, "%s says %.0f and %s says %.0f steps per C: one tube cannot do both, so neither is usable",
                     lo->key.c_str(), lo->slope, hi->key.c_str(), hi->slope);
            m.focusDisagree = b;
        }
        // 2026-12-19 (174.11): FocusTempModel's FitAll now checks targets on
        // one filter against each other itself and marks both unconfident,
        // so a disagreement can stand with neither slope confident.
        if (m.focusDisagree.empty())
            for (const auto& f : m.focus)
                if (f.ok && !f.disagreeKey.empty()) {
                    char b[200];
                    snprintf(b, sizeof b, "%s says %.0f and %s says %.0f steps per C: one tube cannot do both, so neither is usable",
                             f.key.substr(0, f.key.find('|')).c_str(), f.slope, f.disagreeKey.c_str(), f.disagreeSlope);
                    m.focusDisagree = b;
                    break;
                }
    }

    // Focus walk per hour: the confident focus slope with the most points,
    // times the cooling. Neither alone is enough, nor a slope the targets
    // disagree on.
    if (m.cooling.conf == Confidence::Confident && m.focusDisagree.empty()) {
        const focustemp::Fit* bestFit = nullptr;
        for (const auto& f : m.focus)
            if (f.confident && (!bestFit || f.points > bestFit->points)) bestFit = &f;
        if (bestFit) {
            m.stepsPerHour = bestFit->slope * m.cooling.ratePerHour;
            m.stepsPerHourKey = bestFit->key;
        }
    }

    // GoTo arrivals.
    {
        std::vector<double> miss;
        std::set<int> nights;
        for (const auto& g : in.gotos) {
            if (!hw(g.session)) { ++m.dropped; continue; }
            if (!std::isfinite(g.missDeg) || g.missDeg < 0.0 || g.missDeg > 180.0) { ++m.dropped; continue; }
            miss.push_back(g.missDeg);
            nights.insert(NightOfSession(g.session));
            allNights.insert(NightOfSession(g.session));
            seen(g.t);
        }
        m.pointing.arrivals = (int)miss.size();
        m.pointing.nights = (int)nights.size();
        m.pointing.median = Median(miss);
        m.pointing.p90 = Quantile(miss, 0.9);
        m.pointing.alignPoints = in.alignPoints;
        m.pointing.conf = ByNights(m.pointing.nights, m.pointing.arrivals >= r.gotoArrivals, r);
    }

    m.nights = (int)allNights.size();
    return m;
}

// ── Reading telemetry.db ────────────────────────────────────

inline double ToD(const std::string& s) {
    if (s.empty()) return NAN;
    char* e = nullptr;
    const double v = std::strtod(s.c_str(), &e);
    return e && *e == '\0' ? v : NAN;
}
inline int64_t ToI(const std::string& s) { return s.empty() ? 0 : std::strtoll(s.c_str(), nullptr, 10); }

// Fills `in` from the database behind `q`. Only SELECTs. A query that fails
// leaves its term empty with a note; it returns false only when not even
// the session table could be read.
inline bool Load(const Query& q, Inputs& in, std::string& why) {
    in = Inputs{};
    Rows rows;
    const std::string cap = " ORDER BY t_utc_ms DESC LIMIT " + std::to_string(kMaxRows);
    auto run = [&](const char* what, const std::string& sql) {
        if (!q(sql, rows)) { in.notes.push_back(std::string(what) + ": not read"); rows.clear(); return false; }
        if ((int)rows.size() >= kMaxRows) in.notes.push_back(std::string(what) + ": only the newest rows were read");
        return true;
    };

    if (!q("SELECT id FROM session WHERE rig = 'sky';", rows)) { why = "the session table could not be read"; return false; }
    for (const auto& r : rows) if (!r.empty()) in.hardware.insert(ToI(r[0]));

    Rows tables;
    std::set<std::string> have;
    if (q("SELECT name FROM sqlite_master WHERE type = 'table';", tables))
        for (const auto& t : tables) if (!t.empty()) have.insert(t[0]);
    auto exists = [&](const char* t) { return have.empty() || have.count(t) != 0; };

    if (run("track_sample", "SELECT session_id, t_utc_ms, alt_deg, az_deg, err_arcsec FROM track_sample WHERE stage = 'locked'" + cap + ";"))
        for (const auto& r : rows) if (r.size() >= 5) in.track.push_back({ToI(r[0]), ToI(r[1]), ToD(r[2]), ToD(r[3]), ToD(r[4])});

    if (run("lock_event", "SELECT session_id, t_utc_ms, kind FROM lock_event WHERE kind IN ('lost', 'abandoned')" + cap + ";"))
        for (const auto& r : rows) if (r.size() >= 3) in.losses.push_back({ToI(r[0]), ToI(r[1]), r[2]});

    if (run("temperature", "SELECT session_id, t_utc_ms, sensor, celsius FROM temperature" + cap + ";"))
        for (const auto& r : rows) if (r.size() >= 4) in.temps.push_back({ToI(r[0]), ToI(r[1]), r[2], ToD(r[3])});

    if (run("pointing", "SELECT session_id, t_utc_ms, target, row FROM pointing WHERE event = 'arrive'" + cap + ";"))
        for (const auto& r : rows) {
            if (r.size() < 4) continue;
            replay::J j;
            if (!replay::Reader(r[3]).Parse(j) || j.t != replay::J::Obj) continue;
            const auto& v = j["miss_deg"];
            const double miss = v.t == replay::J::Num ? v.n : ToD(v.s);
            if (std::isfinite(miss)) in.gotos.push_back({ToI(r[0]), ToI(r[1]), r[2], miss});
        }

    // The focus history: every sweep from a hardware session, and every followup.
    if (run("focus_sweep", "SELECT session_id, json FROM focus_sweep" + cap + ";"))
        for (const auto& r : rows)
            if (r.size() >= 2 && in.hardware.count(ToI(r[0])) && !r[1].empty()) in.focusHistory += r[1] + "\n";
    if (run("focus_followup", "SELECT json FROM focus_followup" + cap + ";"))
        for (const auto& r : rows) if (!r.empty() && !r[0].empty()) in.focusHistory += r[0] + "\n";

    if (exists("align_point") && q("SELECT COUNT(*) FROM align_point;", rows) && !rows.empty() && !rows[0].empty())
        in.alignPoints = (int)ToI(rows[0][0]);
    return true;
}

// ── The report ──────────────────────────────────────────────

inline std::string Fmt(const char* f, double a) { char b[64]; snprintf(b, sizeof b, f, a); return b; }

// A Markdown report: the REPORT bundle's rig_model.md, and what TOOLS >
// RIG MODEL saves. Celsius and arcseconds, like the database.
inline std::string ReportMarkdown(const Model& m) {
    std::string o = "# Rig model (phase 205.0, read-only)\n\n";
    char b[400];
    snprintf(b, sizeof b, "From telemetry.db: %d night(s) of hardware sessions; %d row(s) left out (emulator, or values missing or out of range). "
                          "Nothing in the app acts on this yet.\n\n", m.nights, m.dropped);
    o += b;
    for (const auto& n : m.notes) o += "- Note: " + n + "\n";
    if (!m.notes.empty()) o += "\n";

    o += "## 1. Tracking by sky region\n\n";
    snprintf(b, sizeof b, "Locked error by 10 degree altitude band and side of the meridian. Lock losses: %d lost, %d abandoned. "
                          "The error includes the seeing, so a low band is worse for that reason alone.\n\n", m.lost, m.abandoned);
    o += b;
    o += "| Side | Altitude | Median | 90% | Locked h | Losses/h | Az rate deg/h | Alt rate deg/h | Nights | Confidence |\n";
    o += "|---|---|---|---|---|---|---|---|---|---|\n";
    for (const auto& x : m.bands) {
        snprintf(b, sizeof b, "| %s | %d-%d | %.2f\" | %.2f\" | %.2f | %s | %s | %s | %d | %s%s |\n",
                 x.side == 'E' ? "East" : "West", x.lo, x.lo + 10, x.median, x.p90, x.hours,
                 std::isfinite(x.lossesPerHour) ? Fmt("%.1f", x.lossesPerHour).c_str() : "-",
                 std::isfinite(x.azRate) ? Fmt("%.0f", x.azRate).c_str() : "-",
                 std::isfinite(x.altRate) ? Fmt("%.0f", x.altRate).c_str() : "-",
                 x.nights, ConfidenceText(x.conf), x.needsHelp ? ", needs help" : "");
        o += b;
    }
    if (m.bands.empty()) o += "| - | - | - | - | - | - | - | - | 0 | no locked samples |\n";
    o += "\n## 2. Error against azimuth rate\n\n";
    const auto& f = m.rate;
    if (std::isfinite(f.slope)) {
        snprintf(b, sizeof b, "%.2f\" at zero azimuth rate, plus %.2f\" for each 10 deg/h (scatter %.2f\"), from %d locked minute(s) on %d night(s); "
                              "azimuth rate %.0f to %.0f deg/h. %s%s%s\n",
                 f.intercept, f.Per10(), f.scatter, f.minutes, f.nights, f.rateP10, f.rateP90, ConfidenceText(f.conf),
                 f.why.empty() ? "" : ": ", f.why.c_str());
    } else {
        snprintf(b, sizeof b, "Not fitted: %s.\n", f.why.c_str());
    }
    o += b;

    o += "\n## 3. Focus per degree (FocusTempModel's rules)\n\n";
    if (m.focus.empty()) o += "No sweep with a followup and a temperature yet.\n";
    for (const auto& x : m.focus) {
        if (x.ok)
            snprintf(b, sizeof b, "- %s: %.0f steps per C from %d point(s), %d night(s) with a pair, widest span in a night %.0f C, scatter %.0f steps. %s%s\n",
                     x.key.c_str(), x.slope, x.points, x.nights, x.nightSpanC, x.scatter,
                     x.confident ? "Confident." : "Not confident: ", x.confident ? "" : x.why.c_str());
        else
            snprintf(b, sizeof b, "- %s: no slope (%s).\n", x.key.c_str(), x.why.c_str());
        o += b;
    }

    if (!m.focusDisagree.empty()) o += "\nThe targets disagree: " + m.focusDisagree + ".\n";

    o += "\n## 4. Focuser probe temperature\n\n";
    o += "Measured by the EAF's own probe in the focuser housing (the temperature table's focuser sensor), one of the rig's three real temperature sensors with the PC and the camera. "
         "It is not the tube, the mirror or the air: nothing reads those. That it falls because the night air does is inferred.\n\n";
    for (const auto& n : m.cooling.nights) {
        snprintf(b, sizeof b, "- Night of %s: the EAF probe fell %.1f C per hour over %.1f h (%d readings); the camera sensor (measured) ran %s C above it.\n",
                 NightDate(n.night).c_str(), n.ratePerHour, n.hours, n.samples,
                 std::isfinite(n.cameraLead) ? Fmt("%.1f", n.cameraLead).c_str() : "?");
        o += b;
    }
    snprintf(b, sizeof b, "Median %s C per hour at the probe: %s.\n",
             std::isfinite(m.cooling.ratePerHour) ? Fmt("%.1f", m.cooling.ratePerHour).c_str() : "?", ConfidenceText(m.cooling.conf));
    o += b;
    if (std::isfinite(m.stepsPerHour)) {
        snprintf(b, sizeof b, "Together with %s's focus slope, fitted against the same probe: focus walks about %.0f steps per hour.\n", m.stepsPerHourKey.c_str(), m.stepsPerHour);
        o += b;
    } else {
        o += "Focus walk per hour: needs a confident focus slope the targets agree on, and a confident probe trend.\n";
    }

    o += "\n## 5. GoTo arrival\n\n";
    const auto& p = m.pointing;
    if (p.arrivals)
        snprintf(b, sizeof b, "%d arrival(s) on %d night(s): median miss %.3f deg, 90%% %.3f deg (%s). ",
                 p.arrivals, p.nights, p.median, p.p90, ConfidenceText(p.conf));
    else
        snprintf(b, sizeof b, "No GoTo arrival recorded. ");
    o += b;
    if (p.alignPoints < 0) o += "Alignment points: not recorded by this database (align_point arrives with schema 8).\n";
    else { snprintf(b, sizeof b, "Alignment points recorded: %d.\n", p.alignPoints); o += b; }
    return o;
}

} // namespace raduk::core::rigmodel
