#pragma once
// ============================================================
// FocusTone.h -- phase 194.0: focus by ear
//
// Focusing by hand means turning a knob while watching a number, and the
// eyes cannot be on the knob, the image and the number at once. A tone
// whose pitch rises as the image sharpens frees them: turn until the
// pitch peaks, then a little back.
//
// The mapping. Pitch follows sharpness on a log scale, because the edge
// metric spans a wide range and the ear hears pitch ratios: one octave
// for each tenfold change, anchored where the session started (330 Hz)
// and held between 165 and 1760 Hz. Anchored, not relative to the best
// so far: relative to the best, every step of an approach is a new best
// and the pitch would sit at the top all the way in. The input is
// smoothed (an exponential average over about 0.3 s) so seeing flicker
// does not warble, and the pitch moves at most half an octave per second
// so the change is heard as a slide, not a jump.
//
// Two cues ride on the tone: a short high tick when a new best is set,
// and a low double tick when sharpness has fallen 15% below the best
// after rising (INFERRED threshold): "you have gone past it".
//
// Off by default; the owner turns it on (194.1 wires the sound and a key
// or the gamepad, phase 172). Pure here: it computes what to play, the
// sound itself is the caller's.
//
// tests/focus_tone.cpp walks a knob through focus with seeing noise.
// ============================================================

#include <algorithm>
#include <cmath>

namespace raduk::core {

struct FocusToneConfig {
    double startHz = 330.0;      // where the session's first sample plays
    double octPerDecade = 1.0;
    double minHz = 165.0, maxHz = 1760.0;
    double smoothSec = 0.3;
    double maxOctPerSec = 0.5;
    double passedFraction = 0.85;
    double newBestMargin = 1.02; // a new best must beat the old by 2%
    double minTickSec = 0.5;     // and ticks come no closer than this
};

struct FocusToneOut {
    double hz = 0.0;             // 0 = silent
    bool   tickNewBest = false;
    bool   tickPassed = false;
};

class FocusTone {
public:
    explicit FocusTone(FocusToneConfig c = {}) : m_cfg(c) {}

    void Reset() { m_have = false; m_best = 0; m_smooth = 0; m_anchor = 0; m_hz = 0; m_lastT = 0; m_lastTick = -1e9; m_passedArmed = false; }

    // One sharpness sample at time t (seconds). Non-positive sharpness
    // (no target) silences the tone and keeps the session's best.
    FocusToneOut Push(double t, double sharpness) {
        FocusToneOut o;
        if (!(sharpness > 0)) { m_hz = 0; m_lastT = t; return o; }
        if (!m_have) {
            m_have = true; m_smooth = sharpness; m_best = sharpness; m_anchor = sharpness; m_lastT = t;
            m_hz = TargetHz();
            o.hz = m_hz;
            return o;
        }
        const double dt = (std::max)(0.0, t - m_lastT);
        m_lastT = t;
        const double a = 1.0 - std::exp(-dt / m_cfg.smoothSec);
        m_smooth += a * (sharpness - m_smooth);

        if (m_smooth > m_best * m_cfg.newBestMargin && t - m_lastTick >= m_cfg.minTickSec) {
            m_best = m_smooth;
            o.tickNewBest = true;
            m_lastTick = t;
            m_passedArmed = true;
        } else if (m_smooth > m_best) {
            m_best = m_smooth;
        }
        if (m_passedArmed && m_smooth < m_best * m_cfg.passedFraction) {
            o.tickPassed = true;
            m_passedArmed = false;   // once per pass
        }

        // Slide toward the target pitch, rate-limited in octaves.
        const double target = TargetHz();
        if (m_hz <= 0) m_hz = target;
        else {
            const double maxStep = m_cfg.maxOctPerSec * dt;
            double oct = std::log2(target / m_hz);
            oct = std::clamp(oct, -maxStep, maxStep);
            m_hz *= std::pow(2.0, oct);
        }
        o.hz = m_hz;
        return o;
    }

    double Best() const { return m_best; }

private:
    double TargetHz() const {
        if (m_anchor <= 0 || m_smooth <= 0) return 0;
        const double hz = m_cfg.startHz * std::pow(2.0, m_cfg.octPerDecade * std::log10(m_smooth / m_anchor));
        return std::clamp(hz, m_cfg.minHz, m_cfg.maxHz);
    }

    FocusToneConfig m_cfg;
    bool   m_have = false;
    double m_best = 0, m_smooth = 0, m_anchor = 0, m_hz = 0, m_lastT = 0, m_lastTick = -1e9;
    bool   m_passedArmed = false;
};

} // namespace raduk::core
