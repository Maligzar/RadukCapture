#pragma once
// ============================================================
// HandBackWatch.h -- phase 175.1: after a hand-back, does the mount hold?
// ============================================================
//
// When PLANET LOCK gives tracking back to the hand control, a mount that
// is really tracking holds its RA/Dec still: the hand control's own
// readout of where it points does not move. On 2026-11-24 it moved 6.4' of
// Dec in a few minutes while the panel said TRACKING. 175.1 fixed the
// order of commands that caused it; this checks, every time, that the
// hand-back worked, and says so when it did not.
//
// Watches for kWatchSec (60) after a hand-back. More than kLimitArcsec (30)
// of movement in that time is a mount that is not tracking, or is still
// being driven; a tracking mount moves a few arcseconds. The 2026-11-24
// walk, 1.6 "/s, is caught in about 19 s.
//
// Pure: positions and times in.
// ============================================================

#include <cmath>

namespace raduk::core {

class HandBackWatch {
public:
    static constexpr double kWatchSec    = 60.0;
    static constexpr double kLimitArcsec = 30.0;   // UNVERIFIED(item 67): RA/Dec held after a hand-back on the sky
    enum class Result { Idle, Watching, Held, Moving };

    void Start(double raHours, double decDeg, double nowSec) {
        m_on = true; m_ra0 = raHours; m_dec0 = decDeg; m_t0 = nowSec; m_moved = 0.0;
    }
    // Moving is returned once, the moment the limit is passed; Held once,
    // when the watch ends without it.
    Result Tick(double raHours, double decDeg, double nowSec) {
        if (!m_on) return Result::Idle;
        m_moved = SkyArcsec(m_ra0, m_dec0, raHours, decDeg);
        if (m_moved > kLimitArcsec) { m_on = false; return Result::Moving; }
        if (nowSec - m_t0 >= kWatchSec) { m_on = false; return Result::Held; }
        return Result::Watching;
    }
    double MovedArcsec() const { return m_moved; }
    bool   Watching() const    { return m_on; }

    // Separation on the sky between two RA/Dec positions, arcseconds.
    static double SkyArcsec(double ra1H, double dec1, double ra2H, double dec2) {
        const double D2R = 3.14159265358979323846 / 180.0;
        const double a1 = ra1H * 15.0 * D2R, a2 = ra2H * 15.0 * D2R, d1 = dec1 * D2R, d2 = dec2 * D2R;
        const double s = std::sin((d2 - d1) / 2), t = std::sin((a2 - a1) / 2);
        const double h = s * s + std::cos(d1) * std::cos(d2) * t * t;
        return 2.0 * std::asin(std::sqrt(h > 1.0 ? 1.0 : h)) / D2R * 3600.0;
    }

private:
    bool   m_on = false;
    double m_ra0 = 0, m_dec0 = 0, m_t0 = 0, m_moved = 0;
};

} // namespace raduk::core
