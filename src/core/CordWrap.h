#pragma once
// ============================================================
// CordWrap.h — Phase 67: how far has the mount actually turned?
//
// An alt-az fork rotates in azimuth with the USB3 camera cable, the
// EAF cable, power and serial all hanging off the moving part.
// Enough rotation in one direction strains connectors and can pull
// the camera out mid-capture. Nothing tracked this before.
//
// The quantity that matters is CUMULATIVE TRAVEL, not azimuth. 350
// and 10 degrees are adjacent on a compass but 340 degrees apart in
// travel if the mount went the long way round. A cable does not care
// where the tube points; it cares how many turns have accumulated
// since it was last dressed.
//
// A useful consequence: this needs no alignment. Absolute azimuth is
// meaningless until the mount is aligned, but the DIFFERENCE between
// consecutive readings is valid from the moment it connects — which
// is exactly when people slew around hunting for a target.
// ============================================================

#include <cmath>
#include <cstdio>
#include "SkyMath.h"   // ShortestTurnDeg
#include "CoreLog.h"

namespace raduk::core {

class CordWrapTracker {
public:
    // Degrees of travel in one direction before the caller should warn.
    // Overridden from RigConfig at construction by the owner.
    static constexpr double DEFAULT_LIMIT_DEG = 360.0;

    // A jump larger than this between samples means the samples were
    // not continuous: polls arrive every couple of seconds and even a
    // fast 4 deg/s slew covers under 10 deg in that time, so a gap this
    // big is a GoTo seen across a stalled poll (a dialog, a busy serial
    // line) or a reconnect.
    //
    // Debt M4 (2026-12-15): such a jump used to be dropped outright, so
    // a GoTo seen across a gap added nothing to the cable count, and a
    // GoTo that went the long way round was charged the short way. Now
    // a jump is charged when the app knows the mount was moving: a GoTo
    // it noted with NoteSlewTo, or motion in the samples just before.
    // The direction comes from what the mount was seen doing, so a
    // long-way slew is charged the long way. Only a jump with neither
    // (a reconnect, a mount moved by hand while the link was down) is
    // still dropped, because then nothing says which way it went.
    static constexpr double MAX_STEP_DEG = 90.0;

    // Below this a step is jitter, not motion, and says nothing about
    // which way the mount is turning.
    static constexpr double MOTION_DEG = 0.5;

    // A noted GoTo that has shown no motion after this many samples
    // (about half a minute of polls) did not happen -- refused, or the
    // mount never took it -- and stops colouring later jumps.
    static constexpr int SLEW_NO_MOTION_SAMPLES = 15;
    // A noted GoTo is over once a sample lands this close to its target,
    // or after this many samples whatever happened.
    static constexpr double SLEW_ARRIVED_DEG = 3.0;
    static constexpr int SLEW_MAX_SAMPLES = 300;
    // Motion counts as recent for this many samples after the last step
    // that moved.
    static constexpr int RECENT_MOTION_SAMPLES = 2;

    void SetLimit(double deg) { if (deg > 10.0) m_limitDeg = deg; }
    double Limit() const      { return m_limitDeg; }

    // Feed every azimuth reading. Out-of-range values are ignored.
    void Sample(double azDeg) {
        if (azDeg < 0.0 || azDeg > 360.0) return;
        if (!m_have) { m_lastAz = azDeg; m_have = true; return; }

        // Shortest signed path between two compass bearings. Between
        // consecutive polls that is the path the mount took: it cannot
        // turn half a circle in two seconds.
        double d = azDeg - m_lastAz;
        while (d >  180.0) d -= 360.0;
        while (d < -180.0) d += 360.0;

        if (std::fabs(d) > MAX_STEP_DEG) {
            const int dir = JumpDirection();
            if (dir == 0) {
                // Nothing says the mount was moving or which way: a
                // reconnect, or a mount turned by hand while the link
                // was down. Re-seed rather than guess.
                m_lastAz = azDeg;
                m_skipped++;
                SlewTick(azDeg);
                return;
            }
            // Charge the jump the way the mount was going. If that is
            // against the short way, the mount went the long way round.
            if (dir > 0 && d < 0) d += 360.0;
            if (dir < 0 && d > 0) d -= 360.0;
            m_charged++;
            m_lastDir = dir;
            m_sinceMotion = 0;
            raduk::core::CoreLog("[CordWrap] Charged a %+.0f deg jump across a gap (%s)\n",
                   d, m_slewPending ? "noted GoTo" : "recent motion");
        } else if (std::fabs(d) >= MOTION_DEG) {
            m_lastDir = d > 0 ? 1 : -1;
            m_sinceMotion = 0;
            if (m_slewPending && m_slewDir == 0) {
                m_slewDir = m_lastDir;
                if (m_slewDir * m_slewShortDir < 0)
                    raduk::core::CoreLog("[CordWrap] The GoTo is turning the long way round (%+.0f deg short way)\n",
                           m_slewShortTurn);
            }
        } else if (m_sinceMotion < 1000000) {
            m_sinceMotion++;
        }
        m_cumulativeDeg += d;
        m_lastAz = azDeg;
        SlewTick(azDeg);
    }

    // Debt M4: tell the tracker a GoTo is about to start, toward this
    // azimuth. It lets a jump seen across a stalled poll be charged
    // rather than dropped. The mount chooses its own path, so until it
    // is seen moving the short way is assumed; the first motion seen
    // settles which way it really went.
    void NoteSlewTo(double targetAzDeg) {
        if (!m_have || targetAzDeg < 0.0 || targetAzDeg > 360.0) return;
        m_slewPending   = true;
        m_slewTargetAz  = targetAzDeg;
        m_slewShortTurn = ShortestTurnDeg(m_lastAz, targetAzDeg);
        m_slewShortDir  = m_slewShortTurn >= 0 ? 1 : -1;
        m_slewDir       = 0;
        m_slewSamples   = 0;
    }
    bool SlewPending() const { return m_slewPending; }
    // Signed: positive is one direction, negative the other. The sign
    // matters — 180 one way then 180 back leaves the cable slack, and
    // a model that summed magnitudes would wrongly report a full turn.
    double CumulativeDeg() const { return m_cumulativeDeg; }
    double AbsCumulativeDeg() const {
        return m_cumulativeDeg < 0 ? -m_cumulativeDeg : m_cumulativeDeg;
    }

    bool OverLimit() const { return AbsCumulativeDeg() >= m_limitDeg; }

    // Fraction of the limit used, clamped to [0,1] for a gauge.
    double Fraction() const {
        double f = AbsCumulativeDeg() / (m_limitDeg > 0 ? m_limitDeg : 1.0);
        return f < 0 ? 0 : (f > 1 ? 1 : f);
    }

    // Below this the readout is noise and should stay hidden rather
    // than adding a number to the panel that never means anything.
    bool WorthShowing() const { return AbsCumulativeDeg() >= 30.0; }

    // Call when the cables have been physically freed. This is the
    // only thing that legitimately zeroes the count — it cannot be
    // inferred, because the app has no way to see a cable.
    void CablesDressed() {
        raduk::core::CoreLog("[CordWrap] Reset - was %+.0f deg (%d gaps charged, %d ignored)\n",
               m_cumulativeDeg, m_charged, m_skipped);
        m_cumulativeDeg = 0.0;
        m_skipped       = 0;
        m_charged       = 0;
        m_have          = false;
        m_slewPending   = false;
        m_lastDir       = 0;
        m_sinceMotion   = 1000000;
    }

    // Last azimuth seen, or -1 before the first sample.
    double LastAz() const { return m_have ? m_lastAz : -1.0; }

    // -- Phase 67 step 5: what a slew would cost --------------
    struct SlewForecast {
        bool   usable        = false;  // false if the current az is unknown
        double targetAzDeg   = 0.0;
        double turnDeg       = 0.0;    // shortest signed path to get there
        double predictedDeg  = 0.0;    // cumulative travel afterwards
        bool   wouldExceed   = false;
        bool   alreadyOver   = false;  // over the limit before slewing
        double unwindDeg     = 0.0;    // travel to shed to get back inside
        // Debt M4: the same slew the long way round, which the mount may
        // choose. Not part of wouldExceed; for the log and the caller.
        double longTurnDeg      = 0.0;
        double longPredictedDeg = 0.0;
        bool   longWouldExceed  = false;
    };

    // The mount picks its own path for a GoTo -- the protocol sends
    // coordinates, not a direction -- so wouldExceed assumes the
    // shortest turn, the usual choice. That is not always the safe
    // case: when the short way unwinds the cable, the long way winds it
    // further. So the long way is reported beside it (debt M4), and the
    // tracker charges whatever path the mount is then seen to take.
    SlewForecast ForecastSlewTo(double targetAzDeg) const {
        SlewForecast f;
        if (!m_have) return f;              // nothing to measure from
        f.usable       = true;
        f.targetAzDeg  = targetAzDeg;
        f.turnDeg      = ShortestTurnDeg(m_lastAz, targetAzDeg);
        f.predictedDeg = m_cumulativeDeg + f.turnDeg;
        double after   = f.predictedDeg < 0 ? -f.predictedDeg : f.predictedDeg;
        f.alreadyOver  = OverLimit();
        f.wouldExceed  = after >= m_limitDeg;
        f.unwindDeg    = after > m_limitDeg ? (after - m_limitDeg) : 0.0;
        f.longTurnDeg  = f.turnDeg >= 0 ? f.turnDeg - 360.0 : f.turnDeg + 360.0;
        f.longPredictedDeg = m_cumulativeDeg + f.longTurnDeg;
        f.longWouldExceed  = std::fabs(f.longPredictedDeg) >= m_limitDeg;
        return f;
    }

    int SkippedJumps() const { return m_skipped; }
    int ChargedJumps() const { return m_charged; }

private:
    // Which way to charge a jump: the noted GoTo's seen direction, else
    // its short way while it is still fresh, else motion seen in the
    // last couple of samples. 0 when nothing says.
    int JumpDirection() const {
        if (m_slewPending)
            return m_slewDir != 0 ? m_slewDir : m_slewShortDir;
        if (m_lastDir != 0 && m_sinceMotion <= RECENT_MOTION_SAMPLES)
            return m_lastDir;
        return 0;
    }

    void SlewTick(double azDeg) {
        if (!m_slewPending) return;
        m_slewSamples++;
        if (std::fabs(ShortestTurnDeg(azDeg, m_slewTargetAz)) <= SLEW_ARRIVED_DEG
            || m_slewSamples >= SLEW_MAX_SAMPLES
            || (m_slewDir == 0 && m_slewSamples >= SLEW_NO_MOTION_SAMPLES))
            m_slewPending = false;
    }

    double m_cumulativeDeg = 0.0;
    double m_lastAz        = 0.0;
    double m_limitDeg      = DEFAULT_LIMIT_DEG;
    bool   m_have          = false;
    int    m_skipped       = 0;
    int    m_charged       = 0;

    int    m_lastDir       = 0;        // sign of the last step that moved
    int    m_sinceMotion   = 1000000;  // samples since that step

    bool   m_slewPending   = false;
    double m_slewTargetAz  = 0.0;
    double m_slewShortTurn = 0.0;
    int    m_slewShortDir  = 0;
    int    m_slewDir       = 0;        // seen direction, 0 until it moves
    int    m_slewSamples   = 0;
};

} // namespace raduk::core
