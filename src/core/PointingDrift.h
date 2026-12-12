#pragma once
// ============================================================
// PointingDrift.h — Phase 201: where the scope points from Quick Align,
// and how far that has drifted
//
// The owner, in a REPORT on the night of 2026-12-05/06 (triage item 6):
// "Show at all times where the scope points, relative to north and level
// from Quick Align, to see drift."
//
// Three numbers, from three sources that fail in different ways:
//
//  1. WHERE IT POINTS. The motor controllers' counts since home (phase
//     199's HomeKeeper), added to the hand control's reading at home:
//     north and level after Quick Align, so the result is alt and az
//     from north and level. Counts do not move when the hand control is
//     synced or re-aligned, so this is the mount's own record of how far
//     it has turned. With no counts (another backend), it is the hand
//     control's own alt/az.
//
//  2. HAND CONTROL DRIFT. The hand control's alt/az now, against (1).
//     After Quick Align the two agree, because the hand control's model
//     is then the counts plus an offset. They part when the hand control
//     is synced, re-aligned, or loses its alignment: the night's other
//     report ("losing alignment all night", triage item 5) is exactly
//     this number growing.
//
//  3. SKY DRIFT. While PLANET LOCK holds a named target centred, where
//     the target really is (its catalog position now) against (1). The
//     first such fix after home says how far off Quick Align's own north
//     and level were; how much that offset CHANGES later is the drift no
//     count can see: a slipping clutch, a knock, the tripod settling.
//
// ── The counts' sign and scale are measured, not assumed ────
//
// Phase 199 takes a full turn as 2^24 counts and does not know which way
// each axis counts against the hand control's angle (recalled from the
// NexStar AUX protocol, not tested on this mount: CLEAR-NIGHT item 85).
// Here the ratio is measured: over moves, the hand control's change
// against the counts' change, axis by axis. Until 2 degrees of motion
// have been seen on an axis the counts are not used and the hand
// control's reading stands in. A ratio outside 0.9..1.1 in size means
// the counts are not degrees: they are then never used, and the log
// says what the ratio was, which answers item 85 either way.
//
// ── What a reading taken during a move is worth ─────────────
//
// The hand control and the counts are two serial round trips in one
// poll, tens of milliseconds apart; at the 4 deg/s slew rate that is a
// few tenths of a degree. Summed over a whole move from rest to rest
// the lag cancels, so the ratio is sound. A drift figure from a moving
// mount is not, so (2) is only taken when both axes are still (tracking
// creep is far under the threshold).
//
// ── With no counts ──────────────────────────────────────────
//
// A backend without motor counts has only the hand control, so where it
// points is the hand control's reading, hand-control drift cannot be
// measured, and a sync cannot be told from a short move: it shows in the
// sky figure as the change it made.
//
// Pure: no Windows, no mount, no clock. tests/pointing_drift.cpp.
// ============================================================

#include <cmath>
#include <cstdio>
#include <string>

namespace raduk::core {

namespace pointdrift {

// Signed short turn from a to b, -180..180.
inline double Turn(double a, double b) {
    double d = std::fmod(b - a, 360.0);
    if (d > 180.0) d -= 360.0;
    if (d < -180.0) d += 360.0;
    return d;
}
inline double Fold360(double a) {
    double d = std::fmod(a, 360.0);
    return d < 0 ? d + 360.0 : d;
}
// The angle between two alt/az directions, small-angle form: azimuth
// shrinks by cos(alt), so a degree of azimuth near the zenith is almost
// nothing on the sky.
inline double SkyDeg(double dAz, double dAlt, double altDeg) {
    const double c = std::cos(altDeg * 3.14159265358979323846 / 180.0);
    return std::sqrt(dAz * c * dAz * c + dAlt * dAlt);
}

} // namespace pointdrift

class PointingDrift {
public:
    // Motion needed on an axis before its ratio is trusted.
    static constexpr double kLearnDeg = 2.0;
    // A count step under this is "still" for the drift figure.
    static constexpr double kStillDeg = 0.02;
    // A hand-control step larger than this while the counts were still is
    // a sync or re-alignment, not motion; it is not learned from.
    static constexpr double kSyncJumpDeg = 0.5;
    // Size of a sound ratio.
    static constexpr double kRatioLo = 0.9, kRatioHi = 1.1;
    // Warnings, and where they clear again (hysteresis, so a value
    // hovering at the line does not say it twice a minute).
    static constexpr double kHcWarnDeg = 0.5, kHcClearDeg = 0.25;
    static constexpr double kSkyWarnDeg = 1.0, kSkyClearDeg = 0.5;

    enum class Axis { Az = 0, Alt = 1 };
    enum class Ratio { Learning, Sound, NotDegrees };

    struct Sample {
        bool countsOk = false;      // the counts, unwrapped az and alt (phase 199)
        double countAz = 0, countAlt = 0;
        bool hcOk = false;          // the hand control's alt/az
        double hcAlt = 0, hcAz = 0;
        // Home, in the counts, and the hand control's reading there.
        bool homeSet = false;
        double homeAz = 0, homeAlt = 0;
        bool homeHcOk = false;
        double homeHcAlt = 0, homeHcAz = 0;
    };

    // A count frame change (encoder to altaz, a new mount) starts over.
    void Reset() { *this = PointingDrift(); }

    // Every poll. Returns true when a warning edge was crossed; Warning()
    // then says which, once.
    bool Update(const Sample& s) {
        m_warn.clear();
        // A new home is a new reference: the sky record was relative to the
        // old one. The learned ratio belongs to the mount and is kept.
        const bool newRef = s.homeSet != m_homeSet ||
            (s.homeSet && (std::fabs(s.homeAz - m_homeAz) > 1e-6 || std::fabs(s.homeAlt - m_homeAlt) > 1e-6 ||
                           s.homeHcOk != m_homeHcOk ||
                           std::fabs(s.homeHcAlt - m_homeHcAlt) > 1e-6 || std::fabs(s.homeHcAz - m_homeHcAz) > 1e-6));
        if (newRef) {
            m_homeSet = s.homeSet;
            m_homeAz = s.homeAz; m_homeAlt = s.homeAlt;
            m_homeHcOk = s.homeHcOk; m_homeHcAlt = s.homeHcAlt; m_homeHcAz = s.homeHcAz;
            m_skyFirst = m_skyLast = false;
            m_skyWarned = false;
            m_hcWarned = false;
            m_hcKnown = false;
        }
        m_hcOk = s.hcOk; m_hcAlt = s.hcAlt; m_hcAz = s.hcAz;
        m_countsOk = s.countsOk; m_cAz = s.countAz; m_cAlt = s.countAlt;

        // Still: the counts did not move since the last poll, so the mount was
        // at rest for that interval and the hand control's reading is level
        // with them. Moves are learned whole, from one rest to the next, so
        // the lag between the two reads during a slew cancels exactly.
        bool still = false;
        if (s.countsOk && m_havePrev) {
            const double dEAz = s.countAz - m_prevCAz;            // unwrapped already
            const double dEAlt = pointdrift::Turn(m_prevCAlt, s.countAlt);
            still = std::fabs(dEAz) < kStillDeg && std::fabs(dEAlt) < kStillDeg;
        }
        if (!s.countsOk || !s.hcOk) {
            m_restOk = false;                 // a gap: the next rest starts afresh
        } else if (still) {
            if (m_restOk && m_movedSinceRest) {
                Learn(Axis::Az, s.countAz - m_restCAz, pointdrift::Turn(m_restHcAz, s.hcAz));
                Learn(Axis::Alt, pointdrift::Turn(m_restCAlt, s.countAlt), pointdrift::Turn(m_restHcAlt, s.hcAlt));
            } else if (m_restOk &&
                       (std::fabs(pointdrift::Turn(m_restHcAz, s.hcAz)) > kSyncJumpDeg ||
                        std::fabs(pointdrift::Turn(m_restHcAlt, s.hcAlt)) > kSyncJumpDeg)) {
                m_syncs++;                    // the hand control moved its frame; nothing to learn
            }
            m_restOk = true; m_movedSinceRest = false;
            m_restCAz = s.countAz; m_restCAlt = s.countAlt;
            m_restHcAz = s.hcAz; m_restHcAlt = s.hcAlt;
        } else if (m_havePrev) {
            m_movedSinceRest = true;
        }
        if (s.countsOk) { m_havePrev = true; m_prevCAz = s.countAz; m_prevCAlt = s.countAlt; }
        else m_havePrev = false;

        // Hand control drift: only from a still mount, only from the counts.
        if (still && s.hcOk && FromCounts()) {
            double az = 0, alt = 0;
            Position(alt, az);
            m_hcDAz = pointdrift::Turn(az, s.hcAz);
            m_hcDAlt = s.hcAlt - alt;
            m_hcKnown = true;
            const double d = pointdrift::SkyDeg(m_hcDAz, m_hcDAlt, alt);
            if (!m_hcWarned && d > kHcWarnDeg) {
                m_hcWarned = true;
                char b[260];
                std::snprintf(b, sizeof b,
                    "the hand control's position is now %.1f degrees from the motor counts "
                    "(azimuth %+.1f, altitude %+.1f): it was synced, re-aligned, or lost its alignment",
                    d, m_hcDAz, m_hcDAlt);
                m_warn = b;
            } else if (m_hcWarned && d < kHcClearDeg) {
                m_hcWarned = false;
            }
        }
        return !m_warn.empty();
    }

    // While a lock holds a named target centred: where it really is.
    // Returns true when a warning edge was crossed.
    bool AddSkyFix(double trueAlt, double trueAz, double tS, const std::string& name) {
        m_warn.clear();
        double alt = 0, az = 0;
        if (!Position(alt, az)) return false;
        Fix f;
        f.t = tS; f.name = name; f.alt = trueAlt;
        f.dAz = pointdrift::Turn(az, trueAz);
        f.dAlt = trueAlt - alt;
        f.fromCounts = FromCounts();
        f.syncs = m_syncs;
        // The first fix must be in the same terms as this one: a reference
        // that moved from the hand control to the counts, or a hand control
        // synced since while it is the reference, starts the record over.
        if (m_skyFirst && (m_first.fromCounts != f.fromCounts || (!f.fromCounts && m_first.syncs != f.syncs))) {
            m_skyFirst = false;
            m_skyWarned = false;
        }
        if (!m_skyFirst) { m_first = f; m_skyFirst = true; }
        m_last = f; m_skyLast = true;
        const double ch = SkyChangeDeg();
        if (!m_skyWarned && ch > kSkyWarnDeg) {
            m_skyWarned = true;
            char b[300];
            std::snprintf(b, sizeof b,
                "the pointing has moved %.1f degrees on the sky since the first lock after home "
                "(%s, %.0f min ago): azimuth %+.1f, altitude %+.1f. The counts did not see it, so the "
                "tube moved on its own (a slipping clutch, a knock, the tripod settling)",
                ch, m_first.name.c_str(), (tS - m_first.t) / 60.0,
                m_last.dAz - m_first.dAz, m_last.dAlt - m_first.dAlt);
            m_warn = b;
        } else if (m_skyWarned && ch < kSkyClearDeg) {
            m_skyWarned = false;
        }
        return !m_warn.empty();
    }

    // Where the scope points from north and level: from the counts once
    // both axes' ratios are sound, else the hand control's own reading.
    // False when there is neither.
    bool Position(double& alt, double& az) const {
        if (FromCounts()) {
            az = pointdrift::Fold360(m_homeHcAz + m_sign[0] * (m_cAz - m_homeAz));
            alt = m_homeHcAlt + m_sign[1] * pointdrift::Turn(m_homeAlt, m_cAlt);
            return true;
        }
        if (m_hcOk) { alt = m_hcAlt; az = pointdrift::Fold360(m_hcAz); return true; }
        return false;
    }
    bool FromCounts() const {
        // Without the hand control's reading at home, the counts say how far
        // the mount turned but not from where, so they cannot give north.
        return m_homeSet && m_homeHcOk && m_countsOk &&
               m_ratio[0] == Ratio::Sound && m_ratio[1] == Ratio::Sound;
    }
    // Net azimuth turns since home, signed (+ is the hand control's
    // increasing azimuth, clockwise from above). Only from the counts.
    bool Turns(double& turns) const {
        if (!FromCounts()) return false;
        turns = m_sign[0] * (m_cAz - m_homeAz) / 360.0;
        return true;
    }

    Ratio AxisRatio(Axis a) const { return m_ratio[(int)a]; }
    double AxisRatioValue(Axis a) const {
        const int i = (int)a;
        if (m_ratio[i] == Ratio::NotDegrees) return m_badAbs[i] > 0 ? m_badSum[i] / m_badAbs[i] : 0.0;
        return m_learnAbs[i] > 0 ? m_learnSum[i] / m_learnAbs[i] : 0.0;
    }
    double LearnedDeg(Axis a) const { return m_learnAbs[(int)a]; }
    int Syncs() const { return m_syncs; }

    bool HcDrift(double& dAz, double& dAlt) const { dAz = m_hcDAz; dAlt = m_hcDAlt; return m_hcKnown && FromCounts(); }

    bool HasSkyFix() const { return m_skyLast; }
    // How far the latest fix's offset has moved from the first one's.
    double SkyChangeDeg() const {
        if (!m_skyFirst || !m_skyLast) return 0;
        return pointdrift::SkyDeg(m_last.dAz - m_first.dAz, m_last.dAlt - m_first.dAlt, m_last.alt);
    }
    double SkyOffsetDeg() const {
        return m_skyLast ? pointdrift::SkyDeg(m_last.dAz, m_last.dAlt, m_last.alt) : 0;
    }
    double SkyMinutesSpanned() const { return m_skyLast ? (m_last.t - m_first.t) / 60.0 : 0; }
    const std::string& SkyTarget() const { return m_last.name; }

    // The edge Update() or AddSkyFix() just crossed, if any.
    const std::string& Warning() const { return m_warn; }
    // A one-off note for the log: an axis's ratio was just settled.
    std::string TakeRatioNote() { std::string n; n.swap(m_ratioNote); return n; }

    // ── Text ────────────────────────────────────────────────
    // "ALT 34.2°  AZ 181.5°  +0.4 turn", with "(hand control)" when the
    // counts are not in use. Wide, for the panels.
    std::wstring PositionLine() const {
        double alt = 0, az = 0;
        if (!Position(alt, az)) return L"ALT --°  AZ --°";
        wchar_t b[96];
        double t = 0;
        if (Turns(t) && std::fabs(t) >= 0.05)
            std::swprintf(b, 96, L"ALT %.1f°  AZ %.1f°  %+.1f turn", alt, az, t);
        else
            std::swprintf(b, 96, L"ALT %.1f°  AZ %.1f°%ls", alt, az,
                          FromCounts() ? L"" : L"  (HC)");
        return b;
    }
    // "Drift: HC 0.1°  sky +0.3°", or what each is waiting for.
    std::wstring DriftLine() const {
        std::wstring hc, sky;
        wchar_t b[48];
        if (!m_homeSet) return L"Drift: no home yet";
        double dAz = 0, dAlt = 0, alt = 0, az = 0;
        if (HcDrift(dAz, dAlt) && Position(alt, az)) {
            std::swprintf(b, 48, L"HC %.1f°", pointdrift::SkyDeg(dAz, dAlt, alt));
            hc = b;
        } else if (!m_countsOk) {
            hc = L"HC n/a";               // no counts: the hand control is the position
        } else if (!m_homeHcOk) {
            hc = L"HC n/a (home)";        // home has no hand-control reading to start from
        } else if (m_ratio[0] == Ratio::NotDegrees || m_ratio[1] == Ratio::NotDegrees) {
            hc = L"HC n/a (counts)";
        } else if (!FromCounts()) {
            hc = L"HC after a move";       // learning the counts' sign
        } else {
            hc = L"HC --";
        }
        if (m_skyLast) {
            std::swprintf(b, 48, L"sky %.1f°", SkyChangeDeg());
            sky = b;
        } else {
            sky = L"sky after a lock";
        }
        return L"Drift: " + hc + L"  " + sky;
    }
    // Whether the drift line should be drawn as a warning.
    bool Warned() const { return m_hcWarned || m_skyWarned; }

private:
    struct Fix {
        double t = 0; std::string name; double alt = 0, dAz = 0, dAlt = 0;
        bool fromCounts = false; int syncs = 0;
    };

    // One whole move on one axis. A move whose own ratio is sound counts
    // toward Sound; one that is not counts toward NotDegrees. A single bad
    // move (a sync during a slew) cannot settle it alone: NotDegrees needs
    // three times the motion, all of it off, before any sound move.
    void Learn(Axis a, double dE, double dZ) {
        const int i = (int)a;
        if (std::fabs(dE) < kStillDeg) return;
        if (m_ratio[i] != Ratio::Learning) return;
        const double r = dZ / dE;
        const double ar = std::fabs(r);
        if (ar >= kRatioLo && ar <= kRatioHi) {
            m_learnSum[i] += dE > 0 ? dZ : -dZ;
            m_learnAbs[i] += std::fabs(dE);
        } else {
            m_badSum[i] += dE > 0 ? dZ : -dZ;
            m_badAbs[i] += std::fabs(dE);
        }
        char b[220];
        const char* name = a == Axis::Az ? "azimuth" : "altitude";
        if (m_learnAbs[i] >= kLearnDeg) {
            const double rr = m_learnSum[i] / m_learnAbs[i];
            m_ratio[i] = Ratio::Sound;
            m_sign[i] = rr > 0 ? 1.0 : -1.0;
            std::snprintf(b, sizeof b,
                "%s motor counts follow the hand control at %.3f degrees per degree (over %.1f degrees)",
                name, rr, m_learnAbs[i]);
        } else if (m_badAbs[i] >= 3 * kLearnDeg && m_learnAbs[i] == 0) {
            m_ratio[i] = Ratio::NotDegrees;
            std::snprintf(b, sizeof b,
                "%s motor counts move %.3f hand-control degrees per counted degree (over %.1f degrees), "
                "so they are not degrees and are not used",
                name, m_badSum[i] / m_badAbs[i], m_badAbs[i]);
        } else {
            return;
        }
        m_ratioNote += (m_ratioNote.empty() ? "" : "; ") + std::string(b);
    }

    // Reference
    bool m_homeSet = false;
    double m_homeAz = 0, m_homeAlt = 0;
    bool m_homeHcOk = false;
    double m_homeHcAlt = 0, m_homeHcAz = 0;
    // Latest
    bool m_countsOk = false, m_hcOk = false;
    double m_cAz = 0, m_cAlt = 0, m_hcAlt = 0, m_hcAz = 0;
    // Previous, for deltas
    bool m_havePrev = false;
    double m_prevCAz = 0, m_prevCAlt = 0;
    // The last rest, for whole moves
    bool m_restOk = false, m_movedSinceRest = false;
    double m_restCAz = 0, m_restCAlt = 0, m_restHcAz = 0, m_restHcAlt = 0;
    // Ratio learning, per axis
    Ratio m_ratio[2] = { Ratio::Learning, Ratio::Learning };
    double m_sign[2] = { 1.0, 1.0 };
    double m_learnSum[2] = { 0, 0 }, m_learnAbs[2] = { 0, 0 };
    double m_badSum[2] = { 0, 0 }, m_badAbs[2] = { 0, 0 };
    std::string m_ratioNote;
    int m_syncs = 0;
    // Hand control drift
    bool m_hcKnown = false, m_hcWarned = false;
    double m_hcDAz = 0, m_hcDAlt = 0;
    // Sky
    bool m_skyFirst = false, m_skyLast = false, m_skyWarned = false;
    Fix m_first, m_last;
    std::string m_warn;
};

} // namespace raduk::core
