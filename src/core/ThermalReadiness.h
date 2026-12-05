#pragma once
// ============================================================
// ThermalReadiness.h -- phase 189.0: is the telescope at the night's
// temperature yet, and when will it be?
//
// A tube carried out warm boils: the mirror heats the air in front of it
// and the image swims however good the sky is. Everyone knows to wait; no
// one knows how long, because it depends on the tube, the night and how
// fast the air is falling. The EAF already reports a temperature on the
// tube every second, and the app knows the outside air (phase 160 weather
// or the user). That is enough to learn this tube's time constant.
//
// The model is Newton's cooling: dT/dt = (Tair - T) / tau. The tube's tau
// is FITTED from the focuser's own readings, as a regression of the rate
// of change against the difference through the origin (slope 1/tau); this
// works while the air keeps falling, which a plain exponential fit does
// not. The mirror is heavier than the air in the tube and lags more: its
// tau is the fitted one times a factor, 2 by default (INFERRED, until the
// Detail meter and seeing figures on real nights calibrate it in 189.1).
//
// Ready means the mirror is estimated within 1.0 C of the air (INFERRED,
// a common rule for SCTs). When the air falls steadily at r C per hour
// the mirror can never catch it: it trails by r x tau for as long as the
// fall lasts, and the verdict says so instead of promising a time.
//
// tests/thermal_readiness.cpp cools a synthetic tube under a falling air
// temperature and checks the fit and the forecast.
// ============================================================

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace raduk::core {

struct ThermalSample {
    double tSec = 0.0;    // seconds, any epoch
    double tubeC = 0.0;   // the focuser's reading
    double airC = 0.0;    // outside air at that time
};

struct ThermalConfig {
    double mirrorFactor = 2.0;   // mirror tau / tube-air tau, INFERRED
    double readyDeltaC  = 1.0;   // INFERRED
    double minSpanSec   = 600.0; // a fit needs 10 minutes
    double stepSec      = 120.0; // finite differences over 2 minutes
    double minDeltaC    = 0.4;   // below this the rate is all noise
    double horizonSec   = 6 * 3600.0;
};

struct ThermalVerdict {
    bool   fitted = false;
    double tauMin = 0.0;          // tube air
    double mirrorTauMin = 0.0;
    double tubeDeltaC = 0.0;      // latest tube - air
    double mirrorDeltaC = 0.0;    // estimated mirror - air, now
    double airRateCPerHour = 0.0; // negative when falling
    double steadyLagC = 0.0;      // mirror trail while the air falls at that rate
    bool   ready = false;
    bool   neverAtThisRate = false;
    double readyAtSec = 0.0;      // same epoch as the samples; 0 if unknown
    std::string text;
};

namespace thermal_detail {

// Least-squares slope of y on x, through the origin.
inline double SlopeThroughOrigin(const std::vector<double>& x, const std::vector<double>& y) {
    double sxx = 0, sxy = 0;
    for (size_t i = 0; i < x.size(); ++i) { sxx += x[i] * x[i]; sxy += x[i] * y[i]; }
    return sxx > 0 ? sxy / sxx : 0.0;
}

// Linear trend of the air over the last `spanSec`, C per second.
inline double AirSlope(const std::vector<ThermalSample>& s, double spanSec) {
    const double tEnd = s.back().tSec;
    double n = 0, st = 0, sa = 0, stt = 0, sta = 0;
    for (const auto& p : s) {
        if (p.tSec < tEnd - spanSec) continue;
        const double t = p.tSec - tEnd;
        n += 1; st += t; sa += p.airC; stt += t * t; sta += t * p.airC;
    }
    const double d = n * stt - st * st;
    return (n >= 3 && d > 0) ? (n * sta - st * sa) / d : 0.0;
}

} // namespace thermal_detail

inline ThermalVerdict AssessThermal(const std::vector<ThermalSample>& s, const ThermalConfig& cfg = {}) {
    using namespace thermal_detail;
    ThermalVerdict v;
    if (s.size() < 2) { v.text = "waiting for focuser temperatures"; return v; }
    v.tubeDeltaC = s.back().tubeC - s.back().airC;
    const double span = s.back().tSec - s.front().tSec;

    // The fit: rate of change against (air - tube), pairs stepSec apart.
    std::vector<double> X, Y;
    size_t j = 0;
    for (size_t i = 0; i < s.size(); ++i) {
        while (j < s.size() && s[j].tSec - s[i].tSec < cfg.stepSec) ++j;
        if (j >= s.size()) break;
        const double dt = s[j].tSec - s[i].tSec;
        const double mid = 0.5 * ((s[i].airC - s[i].tubeC) + (s[j].airC - s[j].tubeC));
        if (std::fabs(mid) < cfg.minDeltaC) continue;
        X.push_back(mid);
        Y.push_back((s[j].tubeC - s[i].tubeC) / dt);
    }
    const double k = SlopeThroughOrigin(X, Y);
    if (span >= cfg.minSpanSec && X.size() >= 5 && k > 0) {
        v.fitted = true;
        v.tauMin = 1.0 / k / 60.0;
        v.mirrorTauMin = v.tauMin * cfg.mirrorFactor;
    }
    const double airSlope = AirSlope(s, 1800.0);
    v.airRateCPerHour = airSlope * 3600.0;

    char buf[256];
    if (!v.fitted) {
        std::snprintf(buf, sizeof buf, "tube %+.1f C against the air; learning how fast it cools (needs 10 minutes and a difference)",
                      v.tubeDeltaC);
        v.ready = std::fabs(v.tubeDeltaC) <= cfg.readyDeltaC && span >= cfg.minSpanSec;
        if (v.ready)
            std::snprintf(buf, sizeof buf, "tube %+.1f C against the air for 10 minutes: ready", v.tubeDeltaC);
        v.text = buf;
        return v;
    }

    // The mirror, run forward from the first reading (it starts where the
    // tube air started: both came out of the same room).
    const double tauM = v.mirrorTauMin * 60.0;
    double m = s.front().tubeC;
    for (size_t i = 1; i < s.size(); ++i) {
        const double dt = s[i].tSec - s[i - 1].tSec;
        const double a = 0.5 * (s[i].airC + s[i - 1].airC);
        m = a + (m - a) * std::exp(-dt / tauM);
    }
    v.mirrorDeltaC = m - s.back().airC;
    v.steadyLagC = -airSlope * tauM;   // positive when the air falls
    v.ready = std::fabs(v.mirrorDeltaC) <= cfg.readyDeltaC;

    if (v.ready) {
        v.readyAtSec = s.back().tSec;
    } else if (std::fabs(v.steadyLagC) > cfg.readyDeltaC * 0.95) {
        v.neverAtThisRate = true;
    } else {
        // Forward, with the air on its recent trend.
        const double step = 30.0;
        double t = 0, a = s.back().airC;
        while (t < cfg.horizonSec) {
            const double a2 = a + airSlope * step;
            m = 0.5 * (a + a2) + (m - 0.5 * (a + a2)) * std::exp(-step / tauM);
            a = a2; t += step;
            if (std::fabs(m - a) <= cfg.readyDeltaC) { v.readyAtSec = s.back().tSec + t; break; }
        }
    }

    std::snprintf(buf, sizeof buf, "tube cools with tau %.0f min, mirror about %.0f min; mirror about %+.1f C against the air",
                  v.tauMin, v.mirrorTauMin, v.mirrorDeltaC);
    v.text = buf;
    if (v.ready) v.text += ": ready";
    else if (v.neverAtThisRate) {
        std::snprintf(buf, sizeof buf, "; the air is falling %.1f C an hour, so the mirror will trail it by about %.1f C while that lasts",
                      -v.airRateCPerHour, v.steadyLagC);
        v.text += buf;
    } else if (v.readyAtSec > 0) {
        std::snprintf(buf, sizeof buf, "; ready in about %.0f min", (v.readyAtSec - s.back().tSec) / 60.0);
        v.text += buf;
    }
    return v;
}

} // namespace raduk::core
