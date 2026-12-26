#pragma once
// ============================================================
//  TrackLimits.h -- phase 228.0: how far this mount's tracking falls
//  short, measured every night it is locked
//
//  The owner, 2026-12-25, picking the Saturday release: "Our goal at this
//  point is to either fix tracking or find the limits of it", and "I want
//  the hardware limits documented in my repo so that others including
//  Celestron can benefit from our work". The fixes are in (218.0 catch-up,
//  219.0 the altitude band, 219.1 the azimuth-lag warning, 219.3 the
//  approach); what was missing is a number for each limit, every night,
//  in the same words, so nights can be compared and docs/HARDWARE-LIMITS.md
//  can quote them.
//
//  While PLANET LOCK is LOCKED, every control step feeds Meter with the
//  image error along each axis (in axis arcseconds, before the dead band)
//  and the integral each axis has learned on top of the sky model's rate:
//
//    stick-slip  an altitude error that moves at least kSlipMinAs within
//                kSlipWindowSec after kSlipQuietSec of creeping under
//                kSlipQuietAsPerSec: the tube held by friction, then let
//                go. Each one is logged with its size; the night keeps the
//                count, the rate per locked hour, the median and the worst.
//    creep       the rate each axis needs on top of the sky model to stay
//                put (the integral, "/s), reported in "/min: what the
//                motors fall short of, or run past, their command. Sampled
//                once a minute; the night keeps the median and the worst.
//    az lag      each calibration's measured azimuth lag (seconds, from
//                219.1), kept with the night's worst.
//
//  Each night's lines name where the dew-heater controller was mounted
//  (rig.ini HeaterControllerOn: tube, tripod, or not said), since on the
//  tube's front it moves the balance and the altitude axis's friction
//  load with it.
//
//  Pure: tests/track_limits.cpp.
// ============================================================

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace raduk::core::tracklimits {

inline constexpr double kSlipMinAs         = 4.0;   // a let-go at least this far along altitude
inline constexpr double kSlipWindowSec     = 1.5;   // ... within this long
inline constexpr double kSlipQuietSec      = 3.0;   // after this long ...
inline constexpr double kSlipQuietAsPerSec = 1.0;   // ... moving slower than this
inline constexpr double kCreepEverySec     = 60.0;

struct Slip { double tS = 0.0; double sizeAs = 0.0; };

inline double Median(std::vector<double> v) {
    if (v.empty()) return 0.0;
    std::sort(v.begin(), v.end());
    const size_t n = v.size();
    return n % 2 ? v[n / 2] : 0.5 * (v[n / 2 - 1] + v[n / 2]);
}

class Meter {
public:
    // One control step while LOCKED. altErrAs/azErrAs: the image error
    // along each axis, axis arcseconds, before any dead band. integ*: the
    // rate each axis carries on top of the sky model, "/s.
    // Returns true when this step ended a stick-slip (LastSlip()).
    bool Feed(double tS, double altErrAs, double azErrAs, double integAzAsPerSec, double integAltAsPerSec) {
        (void)azErrAs;
        if (m_lastT >= 0.0 && tS > m_lastT && tS - m_lastT < 5.0) m_lockedSec += tS - m_lastT;
        // A gap (a loss, a pause): the history starts again.
        if (m_lastT >= 0.0 && (tS <= m_lastT || tS - m_lastT >= 5.0)) { m_hist.clear(); m_inSlip = false; }
        m_lastT = tS;
        m_hist.push_back({ tS, altErrAs });
        while (!m_hist.empty() && tS - m_hist.front().t > kSlipQuietSec + kSlipWindowSec + 0.5) m_hist.erase(m_hist.begin());

        if (m_creepNext < 0.0) m_creepNext = tS + kCreepEverySec;
        if (tS >= m_creepNext) {
            m_creepNext = tS + kCreepEverySec;
            m_creepAz.push_back(integAzAsPerSec * 60.0);
            m_creepAlt.push_back(integAltAsPerSec * 60.0);
        }

        // A let-go under way: followed until the tube stops moving, so its
        // whole size is counted, then recorded once.
        if (m_inSlip) {
            m_slipExt = (std::max)(m_slipExt, std::fabs(altErrAs - m_slipBase));
            const bool settled = std::fabs(altErrAs - m_slipPrev) < kSlipQuietAsPerSec * 2.0 * (tS - m_slipPrevT + 1e-9) ||
                                 tS - m_slipT0 > 2.0 * kSlipWindowSec;
            m_slipPrev = altErrAs; m_slipPrevT = tS;
            if (!settled) return false;
            m_inSlip = false;
            m_last = { m_slipT0, m_slipExt };
            m_slips.push_back(m_last);
            m_holdUntil = tS + kSlipQuietSec;
            return true;
        }
        if (tS < m_holdUntil) return false;   // one let-go is counted once
        // The let-go: the largest move within the window ending now.
        double lo = altErrAs, hi = altErrAs, tStart = tS;
        for (auto it = m_hist.rbegin(); it != m_hist.rend() && tS - it->t <= kSlipWindowSec; ++it) {
            lo = (std::min)(lo, it->e); hi = (std::max)(hi, it->e); tStart = it->t;
        }
        const double size = hi - lo;
        if (size < kSlipMinAs) return false;
        // Before it: a quiet stretch, the tube held.
        double qlo = 1e9, qhi = -1e9, q0 = -1.0, q1 = -1.0;
        for (const auto& h : m_hist) {
            if (h.t >= tStart) break;
            if (tStart - h.t > kSlipQuietSec) continue;
            qlo = (std::min)(qlo, h.e); qhi = (std::max)(qhi, h.e);
            if (q0 < 0.0) q0 = h.t;
            q1 = h.t;
        }
        if (q0 < 0.0 || q1 - q0 < kSlipQuietSec * 0.8) return false;
        if ((qhi - qlo) / (std::max)(q1 - q0, 1e-3) > kSlipQuietAsPerSec) return false;
        (void)size;
        m_inSlip = true;
        m_slipBase = 0.5 * (qlo + qhi);
        m_slipExt = std::fabs(altErrAs - m_slipBase);
        m_slipT0 = tStart;
        m_slipPrev = altErrAs; m_slipPrevT = tS;
        return false;
    }

    // A calibration's azimuth lag, seconds (0 when none was seen).
    void AddAzLag(double sec) { m_azLags.push_back(sec); }

    const Slip& LastSlip() const { return m_last; }
    int    Slips() const { return (int)m_slips.size(); }
    double LockedHours() const { return m_lockedSec / 3600.0; }
    double SlipsPerHour() const { return m_lockedSec > 600.0 ? m_slips.size() / LockedHours() : 0.0; }
    double SlipMedianAs() const { std::vector<double> v; for (auto& s : m_slips) v.push_back(s.sizeAs); return Median(v); }
    double SlipWorstAs() const { double w = 0; for (auto& s : m_slips) w = (std::max)(w, s.sizeAs); return w; }
    int    CreepSamples() const { return (int)m_creepAz.size(); }
    double CreepAzMedian() const { return Median(m_creepAz); }
    double CreepAltMedian() const { return Median(m_creepAlt); }
    double CreepAzWorst() const { return Worst(m_creepAz); }
    double CreepAltWorst() const { return Worst(m_creepAlt); }
    int    AzLags() const { return (int)m_azLags.size(); }
    double AzLagWorst() const { double w = 0; for (double s : m_azLags) w = (std::max)(w, s); return w; }

private:
    struct H { double t, e; };
    static double Worst(const std::vector<double>& v) {
        double w = 0; for (double x : v) if (std::fabs(x) > std::fabs(w)) w = x; return w;
    }
    std::vector<H> m_hist;
    std::vector<Slip> m_slips;
    std::vector<double> m_creepAz, m_creepAlt, m_azLags;
    Slip m_last;
    double m_lastT = -1.0, m_lockedSec = 0.0, m_creepNext = -1.0, m_holdUntil = -1.0;
    bool   m_inSlip = false;
    double m_slipBase = 0.0, m_slipExt = 0.0, m_slipT0 = 0.0, m_slipPrev = 0.0, m_slipPrevT = 0.0;
};

// Where the heater controller was, as rig.ini says it.
inline const char* MountingWords(const std::string& on) {
    if (on == "tube") return "heater controller on the tube's front";
    if (on == "tripod") return "heater controller on the tripod";
    return "heater controller position not recorded (rig.ini HeaterControllerOn)";
}

inline std::string SlipLine(const Slip& s, int n, const std::string& on) {
    char b[240];
    std::snprintf(b, sizeof b, "[LIMITS] altitude stick-slip %d: let go %.1f\" at once after the tube stood still (%s)",
                  n, s.sizeAs, MountingWords(on));
    return b;
}

// The night's summary: one line per limit, the same words every night.
inline std::vector<std::string> SummaryLines(const Meter& m, const std::string& on) {
    std::vector<std::string> out;
    char b[320];
    std::snprintf(b, sizeof b, "[LIMITS] tonight: %.2f h locked, %s", m.LockedHours(), MountingWords(on));
    out.push_back(b);
    if (m.Slips() > 0)
        std::snprintf(b, sizeof b, "[LIMITS] altitude stick-slip: %d let-goes (%.1f per locked hour), median %.1f\", worst %.1f\"",
                      m.Slips(), m.SlipsPerHour(), m.SlipMedianAs(), m.SlipWorstAs());
    else
        std::snprintf(b, sizeof b, "[LIMITS] altitude stick-slip: none seen (a let-go is %.0f\" within %.1f s after %.0f s still)",
                      kSlipMinAs, kSlipWindowSec, kSlipQuietSec);
    out.push_back(b);
    if (m.CreepSamples() > 0)
        std::snprintf(b, sizeof b, "[LIMITS] rate the motors needed on top of the sky model (creep), from %d minutes: "
                      "az median %+.1f \"/min, worst %+.1f; alt median %+.1f \"/min, worst %+.1f",
                      m.CreepSamples(), m.CreepAzMedian(), m.CreepAzWorst(), m.CreepAltMedian(), m.CreepAltWorst());
    else
        std::snprintf(b, sizeof b, "[LIMITS] creep: not measured (needs a minute LOCKED)");
    out.push_back(b);
    if (m.AzLags() > 0)
        std::snprintf(b, sizeof b, "[LIMITS] azimuth lag in calibration: %d calibrations, worst %.1f s",
                      m.AzLags(), m.AzLagWorst());
    else
        std::snprintf(b, sizeof b, "[LIMITS] azimuth lag in calibration: no calibration tonight");
    out.push_back(b);
    return out;
}

}  // namespace raduk::core::tracklimits
