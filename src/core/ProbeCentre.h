#pragma once
// ============================================================
// ProbeCentre.h -- phase 208.2: a planet LOCATE finds at the edge of the
// frame, with no lock calibration this session, centred by two probe
// moves (2026-12-23).
//
// Why: on 2026-12-11 LOCATE "found" Saturn twice at the edge of the full
// frame (274, 1986 px) and PLANET LOCK's calibration refused to start so
// near the edge, so to the owner it found nothing. 208.0 centres a find
// by the session's last lock calibration; before the first lock of the
// night there is none, and that is when a missed GoTo is likeliest.
//
// Two small GoTos measure which way the planet moves in the frame for
// each axis, then a third puts it in the middle:
//
//   1. ALTITUDE. The step is half the planet's distance to the nearest
//      edge, 30" at least: a planet found at the edge is cut off by it,
//      and the centroid of a cut-off disc is off its middle by tens of
//      pixels, so a smaller step measures the cut, not the move (the
//      emulator, 2026-12-23: Saturn 82 px from the edge, a 7" probe, the
//      axes read 48 deg from square). Its sign is the one rig.ini
//      CameraZenithAngleDeg says moves it toward the middle (a jog up
//      moves a target away from the zenith); the wrong one may lose it.
//   2. AZIMUTH, the same size. Which way it turns in the frame is not
//      known until it is measured (a diagonal mirrors), so its sign
//      assumes no mirror; the measurement settles it.
//   A probe that loses the planet goes back and tries the other sign,
//   once per axis.
//   3. CENTRE. The two measured directions, at the plate scale, give the
//      move that puts it in the middle. Still off the middle (a find cut
//      off by the edge skews the first probe: the emulator, 2026-12-23,
//      300 px off), the centring move's larger axis gives its direction
//      again, and it centres again, twice at most.
//
// Only directions are taken from the probes. The size of a move comes
// from the plate scale, which is measured (the focal length from
// Jupiter's disc, phase 107 / item 107), because a small hand-control
// GoTo can lose part of itself in the gears' slack (item 170). A probe
// that moved the planet under a quarter of what was asked is an axis that
// did not follow: the probe gives up and PLANET LOCK starts where the
// planet is, as before.
//
// Pure: positions in, moves out. main.cpp makes the moves through
// LocateSearch's moveTo and feeds back the settled frames.
// tests/probe_centre.cpp drives it on a simulated sky.
// ============================================================

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

namespace raduk::core {

class ProbeCentre {
public:
    struct Config {
        double plateAsPx = 0.203;          // arcseconds a pixel (RigConfig plateScaleArcsecPx)
        float halfW = 1920, halfH = 1080;  // half the frame the planet is measured in, px
        double zenithAngleDeg = 180.0;     // RigConfig cameraZenithAngleDeg
        double edgeFraction = 0.5;         // a probe moves it this fraction of the way to the nearest edge
        double minStepAs = 30.0, maxStepAs = 90.0;
        double minFollow = 0.25;           // a probe that moved it less than this of the ask: the axis did not follow
        double maxSkewDeg = 45.0;          // the two directions this far from square: not believed (a cut-off find skews them up to ~37)
        double middleFraction = 0.25;      // within this of the half-frame of the middle: centred already
        double againFraction = 0.10;       // after a centring move, outside this: centre again
    };
    struct Move {
        double azAs = 0, altAs = 0;        // on-sky arcseconds from where the planet was found
    };
    enum class Stage { Idle, Alt, Az, Centre, Done, Failed };

    explicit ProbeCentre(const Config& c = Config()) : m_c(c) {}

    // Off the middle quarter? (208.0's rule, kept.)
    bool OffMiddle(float dx, float dy) const {
        return std::fabs(dx) > m_c.middleFraction * m_c.halfW || std::fabs(dy) > m_c.middleFraction * m_c.halfH;
    }

    // The planet found at (dx, dy) px from the frame's middle. Returns the
    // first move (absolute, from the find).
    Move Begin(float dx, float dy) {
        m_said.clear();
        m_stage = Stage::Alt;
        m_p0x = dx; m_p0y = dy;
        m_retried = false;
        m_why.clear();
        m_step = StepFor(dx, dy);
        // A jog up moves a target away from the zenith: the zenith's way in
        // the frame, (sin t, -cos t) for t clockwise from the top.
        const double t = m_c.zenithAngleDeg * kPi / 180.0;
        const double hx = -std::sin(t), hy = std::cos(t);   // the planet's way for +altitude
        m_sign = (hx * dx + hy * dy) > 0 ? -1.0 : 1.0;      // toward the middle
        m_at = Move{0.0, m_sign * m_step};
        m_from = Move{};
        m_fromX = dx; m_fromY = dy;
        Say("probe 1, altitude %+.0f\" (the planet at %.0f, %.0f px, %.0f px from the edge)",
            m_at.altAs, dx, dy, EdgePx(dx, dy));
        return m_at;
    }

    // The settled frame after the last move: whether the planet was in it
    // and where. Returns the next move; Stage() says what it is for (Done
    // after the centring move has settled, Failed with Why()).
    Move OnSettled(bool seen, float dx, float dy) {
        m_said.clear();
        switch (m_stage) {
            case Stage::Alt:
            case Stage::Az: {
                const bool alt = m_stage == Stage::Alt;
                if (!seen) {
                    if (m_retried) return Fail(std::string(alt ? "altitude" : "azimuth") +
                                               " probe lost the planet both ways");
                    // Back, and the other way: from where it was seen last.
                    m_retried = true;
                    m_sign = -m_sign;
                    m_at = alt ? Move{m_from.azAs, m_from.altAs + m_sign * m_step}
                               : Move{m_from.azAs + m_sign * m_step, m_from.altAs};
                    Say("probe lost it: %s the other way, %+.0f\"", alt ? "altitude" : "azimuth", m_sign * m_step);
                    return m_at;
                }
                const double askAs = alt ? m_at.altAs - m_from.altAs : m_at.azAs - m_from.azAs;
                const double mx = dx - m_fromX, my = dy - m_fromY;
                const double movedAs = std::hypot(mx, my) * m_c.plateAsPx;
                const double follow = movedAs / std::fabs(askAs);
                if (follow < m_c.minFollow) {
                    char b[160];
                    snprintf(b, sizeof b, "%s probe moved it %.0f\" of %.0f\" asked: the axis did not follow",
                             alt ? "altitude" : "azimuth", movedAs, std::fabs(askAs));
                    return Fail(b);
                }
                // The planet's way in the frame for +1" of this axis.
                const double ux = mx / askAs, uy = my / askAs, n = std::hypot(ux, uy);
                Say("%s probe: %+.0f\" moved it %.0f, %.0f px (%.0f%% of the ask)",
                    alt ? "altitude" : "azimuth", askAs, mx, my, follow * 100.0);
                if (alt) {
                    m_altX = ux / n; m_altY = uy / n; m_altFollow = follow;
                    m_from = m_at; m_fromX = dx; m_fromY = dy;
                    m_stage = Stage::Az;
                    m_retried = false;
                    m_step = StepFor(dx, dy);
                    // Assume no mirror: azimuth +, a quarter turn clockwise
                    // of altitude + on the screen (x right, y down).
                    const double ax = -m_altY, ay = m_altX;
                    m_sign = (ax * dx + ay * dy) > 0 ? -1.0 : 1.0;
                    m_at = Move{m_from.azAs + m_sign * m_step, m_from.altAs};
                    Say("probe 2, azimuth %+.0f\"", m_sign * m_step);
                    return m_at;
                }
                m_azX = ux / n; m_azY = uy / n; m_azFollow = follow;
                const double cross = m_altX * m_azY - m_altY * m_azX;   // sin of the angle between them
                const double skew = std::fabs(90.0 - std::acos(std::clamp(m_altX * m_azX + m_altY * m_azY, -1.0, 1.0)) * 180.0 / kPi);
                if (skew > m_c.maxSkewDeg) {
                    char b[160];
                    snprintf(b, sizeof b, "the axes moved it %.0f deg from square: not believed", skew);
                    return Fail(b);
                }
                m_mirrored = cross < 0;
                m_passes = 0;
                double az = 0, alt2 = 0;
                if (!Solve(dx, dy, az, alt2)) return Fail("the two directions are the same");
                m_from = m_at; m_fromX = dx; m_fromY = dy;
                m_at = Move{m_at.azAs + az, m_at.altAs + alt2};
                m_stage = Stage::Centre;
                Say("centring by %+.0f\" azimuth, %+.0f\" altitude (%s; %.0f deg from square)",
                    az, alt2, m_mirrored ? "the frame is mirrored" : "not mirrored", skew);
                return m_at;
            }
            case Stage::Centre:
                if (seen && (std::fabs(dx) > m_c.againFraction * m_c.halfW || std::fabs(dy) > m_c.againFraction * m_c.halfH)
                    && m_passes < kMaxPasses) {
                    // The centring move is large and starts from a planet
                    // clear of the edge, where a probe from a find cut off
                    // by the edge was not: the direction of its larger
                    // axis is taken again from it, and it centres again.
                    const double maz = m_at.azAs - m_from.azAs, malt = m_at.altAs - m_from.altAs;
                    const double mx = dx - m_fromX, my = dy - m_fromY;
                    const bool byAlt = std::fabs(malt) >= std::fabs(maz);
                    const double mainAs = byAlt ? malt : maz, otherAs = byAlt ? maz : malt;
                    if (std::fabs(mainAs) >= m_c.minStepAs) {
                        const double s = 1.0 / m_c.plateAsPx;
                        const double ox = byAlt ? m_azX : m_altX, oy = byAlt ? m_azY : m_altY;
                        double ux = (mx - otherAs * ox * s) / mainAs, uy = (my - otherAs * oy * s) / mainAs;
                        const double n = std::hypot(ux, uy);
                        if (n > 1e-9) {
                            ux /= n; uy /= n;
                            double& rx = byAlt ? m_altX : m_azX;
                            double& ry = byAlt ? m_altY : m_azY;
                            const double turn = std::acos(std::clamp(ux * rx + uy * ry, -1.0, 1.0)) * 180.0 / kPi;
                            rx = ux; ry = uy;
                            double az = 0, alt2 = 0;
                            if (Solve(dx, dy, az, alt2)) {
                                ++m_passes;
                                m_from = m_at; m_fromX = dx; m_fromY = dy;
                                m_at = Move{m_at.azAs + az, m_at.altAs + alt2};
                                Say("off the middle at %.0f, %.0f px: the %s direction, from the centring move, is %.0f deg from the probe's; centring again by %+.0f\" azimuth, %+.0f\" altitude",
                                    dx, dy, byAlt ? "altitude" : "azimuth", turn, az, alt2);
                                return m_at;
                            }
                        }
                    }
                }
                m_stage = Stage::Done;
                if (seen) Say("centred: the planet at %.0f, %.0f px%s", dx, dy,
                              OffMiddle(dx, dy) ? ", still off the middle" : "");
                else Say("the centring move lost it: PLANET LOCK starts on what it sees");
                m_centred = seen && !OffMiddle(dx, dy);
                return m_at;
            default:
                return m_at;
        }
    }

    Stage GetStage() const { return m_stage; }
    bool Active() const { return m_stage == Stage::Alt || m_stage == Stage::Az || m_stage == Stage::Centre; }
    bool Centred() const { return m_centred; }
    bool Mirrored() const { return m_mirrored; }
    const std::string& Why() const { return m_why; }
    // What the last call said, for the log ("[LOCATE] " + it).
    // What the last Begin or OnSettled did, a line or two ('\n' between).
    const std::string& Said() const { return m_said; }
    void Reset() { m_stage = Stage::Idle; m_centred = false; }
    double StepAs() const { return m_step; }
    // The measured follow (moved / asked) of each axis.
    double AltFollow() const { return m_altFollow; }
    double AzFollow() const { return m_azFollow; }

private:
    static constexpr double kPi = 3.14159265358979;
    double EdgePx(float dx, float dy) const {
        return std::max(0.0, std::min((double)m_c.halfW - std::fabs(dx), (double)m_c.halfH - std::fabs(dy)));
    }
    double StepFor(float dx, float dy) const {
        return std::clamp(m_c.edgeFraction * EdgePx(dx, dy) * m_c.plateAsPx, m_c.minStepAs, m_c.maxStepAs);
    }
    // Solve d + (az * A + alt * L) / plate = 0 for az and alt.
    bool Solve(double dx, double dy, double& az, double& alt) const {
        const double s = 1.0 / m_c.plateAsPx;
        const double a11 = m_azX * s, a12 = m_altX * s, a21 = m_azY * s, a22 = m_altY * s;
        const double det = a11 * a22 - a12 * a21;
        if (std::fabs(det) < 1e-9) return false;
        az  = (-dx * a22 + dy * a12) / det;
        alt = (-dy * a11 + dx * a21) / det;
        return true;
    }

    Move Fail(const std::string& why) {
        m_stage = Stage::Failed;
        m_why = why;
        Say("probe gave up: %s; PLANET LOCK starts where the planet is", why.c_str());
        return m_at;
    }
    template <class... A> void Say(const char* fmt, A... a) {
        char b[256];
        snprintf(b, sizeof b, fmt, a...);
        if (!m_said.empty()) m_said += '\n';
        m_said += b;
    }

    Config m_c;
    Stage m_stage = Stage::Idle;
    float m_p0x = 0, m_p0y = 0;
    float m_fromX = 0, m_fromY = 0;
    Move m_at, m_from;
    double m_step = 0, m_sign = 1;
    bool m_retried = false;
    static constexpr int kMaxPasses = 2;   // centring moves after the first
    int m_passes = 0;
    double m_altX = 0, m_altY = 0, m_azX = 0, m_azY = 0;
    double m_altFollow = 0, m_azFollow = 0;
    bool m_mirrored = false, m_centred = false;
    std::string m_why, m_said;
};

} // namespace raduk::core
