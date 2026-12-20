#pragma once
// ============================================================
// PointingOffset.h -- Phase 208.1: where the hand control says it points,
// against where the planet really is, from every centred lock
// ============================================================
//
// 2026-12-19, 20:38 (the owner's night, checked end to end by his
// StarMachine session): a GoTo to Saturn sent exactly the right alt 50.55
// az 218.00, the hand control said it arrived (alt 50.54 az 218.04), and
// Saturn was not in the frame. Each time the altitude axis whipped that
// night, the gap between where the hand control thought it pointed and
// where the tube pointed grew by about 0.09 deg; by then it was about
// 0.4 deg, and the frame spans +-3.7 arcmin in altitude. On 2026-12-11
// LOCATE twice found Saturn 0.35 deg from where the GoTo put the mount.
// The owner, offered this: "Add it to CHASE".
//
// A held, centred PLANET LOCK on a named target measures that gap:
// the hand control's alt/az minus the target's computed alt/az. This
// keeps the newest such measurement, so
//   - the next GoTo (and LOCATE's search centre) can aim by it, and
//   - a gap that jumps by more than kStepWarnDeg between two measurements
//     on the same part of the sky says the drive slipped: ALIGN on a star.
// A sync or an ALIGN moves the hand control's frame, so it starts again.
//
// Pure: offsets and times in. main.cpp measures every 30 s while a lock
// holds (GuideErrArcsec under 5"), and applies it where a GoTo is aimed.
//
// UNVERIFIED(item 146): a GoTo aimed by the last centred lock's offset lands the planet in the frame
// ============================================================

#include <cmath>
#include <string>

namespace raduk::core {

struct PointingOffsetSample {
    double t = 0.0;            // seconds (wall clock is fine: minutes matter, not ms)
    double dAltDeg = 0.0;      // hand control minus sky, degrees
    double dAzDeg = 0.0;       // hand control minus sky, degrees of azimuth (not on the sky)
    double altDeg = 0.0, azDeg = 0.0;   // where on the sky (the target's computed position)
    std::string target;

    double OnSkyDeg() const {
        return std::hypot(dAltDeg, dAzDeg * std::cos(altDeg * 3.14159265358979 / 180.0));
    }
};

class PointingOffsetKeeper {
public:
    static constexpr double kStepWarnDeg   = 0.05;   // a jump this size between two locks is a slip, not noise
    static constexpr double kSameSkyDeg    = 5.0;    // compared only this close together on the sky
    static constexpr double kCompareMaxSec = 3600.0; // ... and this close in time
    static constexpr double kMaxOffsetDeg  = 5.0;    // past this it is the wrong target, not pointing
    static constexpr double kApplyMaxDeg   = 2.0;    // a GoTo is aimed by at most this much

    enum class Note { Refused, First, Same, Stepped };

    // A new measurement. Stepped comes with the jump's size (on the sky).
    Note Add(const PointingOffsetSample& s, double* stepDeg = nullptr) {
        if (!(s.OnSkyDeg() <= kMaxOffsetDeg)) return Note::Refused;
        Note n = Note::First;
        if (m_have) {
            const double sep = SkyDeg(m_last.altDeg, m_last.azDeg, s.altDeg, s.azDeg);
            if (s.target == m_last.target && sep <= kSameSkyDeg && s.t - m_last.t <= kCompareMaxSec) {
                const double ddAlt = s.dAltDeg - m_last.dAltDeg;
                const double ddAz  = Wrap180(s.dAzDeg - m_last.dAzDeg) * std::cos(s.altDeg * 3.14159265358979 / 180.0);
                const double step = std::hypot(ddAlt, ddAz);
                if (stepDeg) *stepDeg = step;
                n = step > kStepWarnDeg ? Note::Stepped : Note::Same;
            }
        }
        m_last = s; m_have = true;
        if (n == Note::Stepped) ++m_steps;
        return n;
    }
    // The newest measurement, if it is no older than maxAgeSec.
    bool Current(double now, double maxAgeSec, PointingOffsetSample& out) const {
        if (!m_have || now - m_last.t > maxAgeSec || now < m_last.t - 60.0) return false;
        out = m_last; return true;
    }
    // A GoTo aimed by it: the hand control alt/az for a sky alt/az, when
    // the offset is fresh and small enough to trust.
    bool Aim(double now, double maxAgeSec, double skyAlt, double skyAz, double& hcAlt, double& hcAz) const {
        PointingOffsetSample s;
        if (!Current(now, maxAgeSec, s) || s.OnSkyDeg() > kApplyMaxDeg) return false;
        hcAlt = skyAlt + s.dAltDeg;
        hcAz  = Wrap360(skyAz + s.dAzDeg);
        return true;
    }
    void Reset() { m_have = false; }
    bool Have() const { return m_have; }
    int  Steps() const { return m_steps; }

    static double Wrap180(double d) { while (d > 180.0) d -= 360.0; while (d <= -180.0) d += 360.0; return d; }
    static double Wrap360(double d) { while (d >= 360.0) d -= 360.0; while (d < 0.0) d += 360.0; return d; }
    static double SkyDeg(double alt1, double az1, double alt2, double az2) {
        const double r = 3.14159265358979 / 180.0;
        const double s = std::sin((alt2 - alt1) * r / 2), t = std::sin((az2 - az1) * r / 2);
        const double h = s * s + std::cos(alt1 * r) * std::cos(alt2 * r) * t * t;
        return 2.0 * std::asin(std::sqrt(h > 1.0 ? 1.0 : h)) / r;
    }

private:
    PointingOffsetSample m_last;
    bool m_have = false;
    int  m_steps = 0;
};

} // namespace raduk::core
