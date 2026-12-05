#pragma once
// ============================================================
//  The busy glow: how strong the red edge glow is while autofocus runs
//
//  The owner asked (2026-12-05) for a slight red glow around the app
//  while autofocus is running, pulsing so it feels alive. This is the
//  timing only, so it can be tested without Direct2D: PreviewRenderer
//  draws the edges with whatever Level() returns.
//
//  A slow breath, not a blink: one cycle every 2.4 s, between 35% and
//  100% of the peak, so the edge never goes fully dark mid-run. It fades
//  in over 0.4 s when autofocus starts and out over 0.8 s when it ends,
//  so a start or a stop doesn't snap; the fade-out holds the breath where
//  it was, so it only dims.
// ============================================================

#include <algorithm>
#include <cmath>

namespace raduk::core {

class BusyGlow {
public:
    static constexpr double kPeriodSec  = 2.4;
    static constexpr double kFloor      = 0.35;   // share of peak at the dip
    static constexpr double kFadeInSec  = 0.4;
    static constexpr double kFadeOutSec = 0.8;

    // Call once per rendered frame with whether autofocus is busy and a
    // monotonic time in seconds. Returns 0 (nothing drawn) to 1 (peak).
    double Level(bool busy, double tSec) {
        const double dt = m_haveLast ? std::clamp(tSec - m_last, 0.0, 0.5) : 0.0;
        m_haveLast = true;
        m_last = tSec;
        if (busy) {
            if (m_envelope <= 0.0) m_phase0 = tSec;    // breathe from the dip
            m_envelope = (std::min)(1.0, m_envelope + dt / kFadeInSec);
            if (m_envelope == 0.0) m_envelope = 1e-6;  // first frame: started
        } else {
            m_envelope = (std::max)(0.0, m_envelope - dt / kFadeOutSec);
        }
        if (m_envelope <= 0.0) return 0.0;
        // While fading out the breath is held where it was when autofocus
        // ended, so the glow only dims: a breath still rising under the
        // fade would brighten after the run is over.
        if (busy) m_held = Breath(tSec - m_phase0);
        return m_envelope * m_held;
    }

    // The breath alone: kFloor at t = 0, 1 at half a period.
    static double Breath(double t) {
        const double c = 0.5 - 0.5 * std::cos(2.0 * 3.14159265358979 * t / kPeriodSec);
        return kFloor + (1.0 - kFloor) * c;
    }

private:
    double m_envelope = 0.0;
    double m_phase0   = 0.0;
    double m_held     = kFloor;
    double m_last     = 0.0;
    bool   m_haveLast = false;
};

} // namespace raduk::core
