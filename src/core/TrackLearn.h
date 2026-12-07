#pragma once
// ============================================================
// TrackLearn.h -- the pointing model learns along a held lock (2026-12-06)
//
// The owner, after a night on Jupiter: "When I track an object across the
// sky it should serve to make slewing to other objects even more
// accurate." The alt-az pointing model (AltAzPointingModel.h) took a point
// only at the moment PLANET LOCK locked after a GoTo, so hours of tracking
// one planet were one point. While a lock is held and centred the tube is
// on the target, and the mount's readout against where the target really
// is, is a fresh measurement of the pointing error wherever the target
// has got to.
//
// The rule: while locked and centred on a target a GoTo named, take a
// point each time the target has moved kSpacingDeg across the sky since
// the last one. AddMerging replaces any point within a degree, so a point
// never stacks on another. A planet's arc over a night spans tens of
// degrees of azimuth and altitude: the spread the tilt and collimation
// terms need (kAzSpreadDeg, kAltSpreadDeg there).
//
// What it cannot do: a single arc pins the model down near that arc, and
// a target far from it is still an extrapolation. Locks on two or three
// targets spread over the sky fix that.
//
// Pure: tests/track_learn.cpp.
// ============================================================

#include <cmath>

namespace raduk::core {

class TrackLearner {
public:
    static constexpr double kSpacingDeg = 3.0;    // sky degrees between points
    static constexpr double kMinGapSec  = 120.0;  // and never more often than this

    // Call often. `held`: locked, centred, on a target a GoTo named.
    // alt/az: where that target is now (degrees). Returns true when a
    // point should be taken now; the caller calls Took() once it is.
    bool Due(bool held, double altDeg, double azDeg, double nowSec) {
        if (!held) { m_have = false; return false; }   // a new lock starts afresh
        if (!m_have) {                                  // the lock took its own point: start from here
            m_have = true; m_alt = altDeg; m_az = azDeg; m_t = nowSec;
            return false;
        }
        if (nowSec - m_t < kMinGapSec) return false;
        return Sep(altDeg, azDeg, m_alt, m_az) >= kSpacingDeg;
    }
    void Took(double altDeg, double azDeg, double nowSec) {
        m_have = true; m_alt = altDeg; m_az = azDeg; m_t = nowSec; ++m_count;
    }
    bool Holding() const { return m_have; }
    int  Count() const { return m_count; }

    static double Sep(double alt1, double az1, double alt2, double az2) {
        const double d = 3.14159265358979323846 / 180.0;
        const double c = std::sin(alt1 * d) * std::sin(alt2 * d)
                       + std::cos(alt1 * d) * std::cos(alt2 * d) * std::cos((az1 - az2) * d);
        return std::acos(c > 1 ? 1 : (c < -1 ? -1 : c)) / d;
    }

private:
    bool   m_have = false;
    double m_alt = 0, m_az = 0, m_t = 0;
    int    m_count = 0;
};

}  // namespace raduk::core
