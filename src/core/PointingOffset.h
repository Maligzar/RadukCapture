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
// 2026-12-19, 21:18-21:49 (the StarMachine session's reading of the good
// Saturn lock): besides the slips, the azimuth offset crept about -0.015 deg
// a minute all evening, so a GoTo an hour after a sync missed by ~0.9 deg.
// So the creep is fitted from the measurements on one target since the last
// step (at least kRateMinSec apart), carried forward when aiming (at most
// kRateCarrySec), and a jump is measured against where the creep says the
// offset should be now, not against the last measurement: an hour of creep
// is not a slip, and a 0.09 deg step on top of it still is.
//
// Pure: offsets and times in. main.cpp measures every 30 s while a lock
// holds (GuideErrArcsec under 5"), and applies it where a GoTo is aimed.
//
// UNVERIFIED(item 146): a GoTo aimed by the last centred lock's offset lands the planet in the frame
// ============================================================

#include <cmath>
#include <algorithm>
#include <string>
#include <vector>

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
    static constexpr double kRateMinSec    = 300.0;  // a creep is fitted over at least this long
    static constexpr double kRateCarrySec  = 3600.0; // and carried forward at most this long
    static constexpr double kRateMaxDegMin = 0.05;   // a faster "creep" is not one: not carried
    static constexpr int    kKeep          = 24;

    enum class Note { Refused, First, Same, Stepped };

    // A new measurement. Stepped comes with the jump's size (on the sky).
    Note Add(const PointingOffsetSample& s, double* stepDeg = nullptr) {
        if (!(s.OnSkyDeg() <= kMaxOffsetDeg)) return Note::Refused;
        Note n = Note::First;
        if (m_have) {
            const double sep = SkyDeg(m_last.altDeg, m_last.azDeg, s.altDeg, s.azDeg);
            if (s.target == m_last.target && sep <= kSameSkyDeg && s.t - m_last.t <= kCompareMaxSec) {
                // Against where the creep says it should be by now.
                double eAlt = m_last.dAltDeg, eAz = m_last.dAzDeg;
                double rAlt = 0, rAz = 0;
                if (Rate(rAlt, rAz)) {
                    const double dt = (std::min)(s.t - m_last.t, kRateCarrySec) / 60.0;
                    eAlt += rAlt * dt; eAz += rAz * dt;
                }
                const double ddAlt = s.dAltDeg - eAlt;
                const double ddAz  = Wrap180(s.dAzDeg - eAz) * std::cos(s.altDeg * 3.14159265358979 / 180.0);
                const double step = std::hypot(ddAlt, ddAz);
                if (stepDeg) *stepDeg = step;
                n = step > kStepWarnDeg ? Note::Stepped : Note::Same;
            }
        }
        // A new target, or a step, starts the creep's measurements again.
        if (n != Note::Same) m_hist.clear();
        m_hist.push_back(s);
        if ((int)m_hist.size() > kKeep) m_hist.erase(m_hist.begin());
        m_last = s; m_have = true;
        if (n == Note::Stepped) ++m_steps;
        return n;
    }
    // The creep, degrees a minute (azimuth in degrees of azimuth), fitted
    // over the measurements since the last step; false until they span
    // kRateMinSec, or when it is too fast to be a creep.
    bool Rate(double& altDegMin, double& azDegMin) const {
        if (m_hist.size() < 3 || m_hist.back().t - m_hist.front().t < kRateMinSec) return false;
        const double t0 = m_hist.front().t, az0 = m_hist.front().dAzDeg;
        double st = 0, stt = 0, sa = 0, sta = 0, sz = 0, stz = 0; const double n = (double)m_hist.size();
        for (const auto& h : m_hist) {
            const double t = (h.t - t0) / 60.0, z = az0 + Wrap180(h.dAzDeg - az0);
            st += t; stt += t * t; sa += h.dAltDeg; sta += t * h.dAltDeg; sz += z; stz += t * z;
        }
        const double d = n * stt - st * st;
        if (std::fabs(d) < 1e-12) return false;
        altDegMin = (n * sta - st * sa) / d;
        azDegMin  = (n * stz - st * sz) / d;
        return std::hypot(altDegMin, azDegMin) <= kRateMaxDegMin;
    }
    // The newest measurement, if it is no older than maxAgeSec.
    bool Current(double now, double maxAgeSec, PointingOffsetSample& out) const {
        if (!m_have || now - m_last.t > maxAgeSec || now < m_last.t - 60.0) return false;
        out = m_last; return true;
    }
    // A GoTo aimed by it: the hand control alt/az for a sky alt/az, when
    // the offset is fresh and small enough to trust.
    // With a creep fitted, carried forward to now (at most kRateCarrySec).
    bool Aim(double now, double maxAgeSec, double skyAlt, double skyAz, double& hcAlt, double& hcAz) const {
        PointingOffsetSample s;
        if (!Current(now, maxAgeSec, s) || s.OnSkyDeg() > kApplyMaxDeg) return false;
        double dAlt = s.dAltDeg, dAz = s.dAzDeg, rAlt = 0, rAz = 0;
        if (Rate(rAlt, rAz)) {
            const double dt = (std::min)((std::max)(now - s.t, 0.0), kRateCarrySec) / 60.0;
            dAlt += rAlt * dt; dAz += rAz * dt;
        }
        hcAlt = skyAlt + dAlt;
        hcAz  = Wrap360(skyAz + dAz);
        return true;
    }
    void Reset() { m_have = false; m_hist.clear(); }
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
    std::vector<PointingOffsetSample> m_hist;   // since the last step, one target
    bool m_have = false;
    int  m_steps = 0;
};

} // namespace raduk::core
