#pragma once
// HomeController.h - Phase 199.0: drive the mount home the way it came.
//
// The owner's request (2026-12-11): HOME returns the mount to where Quick
// Align left it, unwinding the cables rather than taking the short way.
// core/MountHome.h keeps the count; this drives the axes to it.
//
// ── Why the app drives the axes, not a GoTo ─────────────────
//
// A GoTo sends coordinates, and the hand control picks the direction:
// the short way, or whatever its own cord-wrap setting says. Neither
// knows how far the cables are wound. So HOME drives each axis at a
// variable rate in the direction that shrinks the unwrapped count, and
// reads the position back five times a second until it is there:
//
//   rate = |error| / kTauS, held between kMinRate and kMaxRate.
//
// Far out that is the mount's top speed; inside the last few degrees it
// slows in proportion, so it arrives without overshooting. Both axes move
// at once. Each moves monotonically from where it is to home, so the
// tube only passes altitudes between the two, both of which it has
// already been at: no new collision with the fork, the tripod or the
// camera behind the tube.
//
// ── What stops it ──────────────────────────────────────────
//
//   STOP / ESC / a jog / a GoTo   Abort(): both axes stopped, Stopped.
//   no position for kReadFailS    Failed: it cannot see where it is.
//   an axis not closing           Failed: kStallS without kStallGainDeg
//                                 of progress while more than a degree
//                                 out (a clutch, a snag, a cable).
//   an axis going the wrong way   the first time, its direction is
//                                 flipped (the mount's sign convention
//                                 was not what this assumed) and the
//                                 move goes on; a second time, Failed.
//   too long                      Failed at 60 s plus a second per two
//                                 degrees of travel.
//
// Pure: the mount is hooks, the clock is the caller's.
// tests/home_controller.cpp drives it against a simulated mount.

#include <cmath>
#include <cstdio>
#include <functional>
#include <string>

namespace raduk::app {

struct HomeHooks {
    // Signed degrees each axis must still turn to reach home (azimuth
    // unwrapped). False when the position could not be read.
    std::function<bool(double& azToGo, double& altToGo)> toGo;
    // Drive one axis (0 azimuth, 1 altitude): direction 0 increases the
    // axis angle, 1 decreases it; a zero rate stops that axis.
    std::function<bool(int axis, int direction, double arcsecPerSec)> drive;
    std::function<void()> stopAxes;                // both, and wait
    std::function<void(const std::string&)> log;   // "[HOME] ..."
};

class HomeController {
public:
    enum class State { Idle, Moving, AtHome, Stopped, Failed };

    // UNVERIFIED(item 85): arrival tolerance, rates and the stall and wrong-way limits, on the real mount
    static constexpr double kTolDeg        = 0.02;   // arrived, per axis (72")
    static constexpr double kResumeDeg     = 0.05;   // an arrived axis drifting this far moves again
    static constexpr double kMaxRate       = 14400;  // arcsec/s: 4 deg/s, near NexStar's top
    static constexpr double kMinRate       = 60;     // arcsec/s: 4x sidereal, so the last arcminutes finish
    static constexpr double kTauS          = 1.5;    // slows in proportion inside the last 6 degrees
    static constexpr double kReadFailS     = 2.0;
    static constexpr double kStallS        = 6.0;
    static constexpr double kStallGainDeg  = 0.2;
    static constexpr double kWrongWayDeg   = 1.0;
    static constexpr int    kSettleTicks   = 2;

    explicit HomeController(HomeHooks h) : m_h(std::move(h)) {}

    // Start. False, with why, when it cannot; nothing moves then. Already
    // home is a success that moves nothing.
    bool Start(double now, std::string& why) {
        why.clear();
        if (m_state == State::Moving) { why = "HOME is already under way"; return false; }
        double az = 0, alt = 0;
        if (!m_h.toGo || !m_h.toGo(az, alt)) {
            why = "the mount's position could not be read";
            Log("refused: " + why);
            return false;
        }
        m_reason.clear();
        m_startNow = now;
        m_lastRead = now;
        m_settle = 0;
        m_startAz = az; m_startAlt = alt;
        m_deadline = now + 60.0 + (std::fabs(az) + std::fabs(alt)) / 2.0;
        for (int i = 0; i < 2; ++i) m_ax[i] = Axis{};
        char b[160];
        std::snprintf(b, sizeof b, "start: azimuth %+.2f deg and altitude %+.2f deg to go, the way it came",
                      az, alt);
        Log(b);
        if (std::fabs(az) <= kTolDeg && std::fabs(alt) <= kTolDeg) {
            m_state = State::AtHome;
            Log("already home");
            return true;
        }
        m_state = State::Moving;
        Step(now, az, alt);
        return true;
    }

    void Tick(double now) {
        if (m_state != State::Moving) return;
        double az = 0, alt = 0;
        if (!m_h.toGo || !m_h.toGo(az, alt)) {
            if (now - m_lastRead > kReadFailS) Fail("the mount's position could not be read for 2 s");
            return;
        }
        m_lastRead = now;
        if (now > m_deadline) { Fail("HOME took too long, so it was stopped"); return; }
        Step(now, az, alt);
    }

    // STOP, a jog, a GoTo: anything that means the person has taken over.
    void Abort(const std::string& why) {
        if (m_state != State::Moving) return;
        Halt();
        m_state = State::Stopped;
        m_reason = why;
        Log("stopped: " + why);
    }

    State state() const { return m_state; }
    bool moving() const { return m_state == State::Moving; }
    const std::string& reason() const { return m_reason; }
    double StartAz() const { return m_startAz; }
    int Flipped(int axis) const { return m_ax[axis & 1].flipped ? 1 : 0; }

    static const char* Name(State s) {
        switch (s) {
        case State::Idle:    return "idle";
        case State::Moving:  return "moving";
        case State::AtHome:  return "at home";
        case State::Stopped: return "stopped";
        case State::Failed:  return "failed";
        }
        return "?";
    }

private:
    struct Axis {
        bool   flipped = false;    // sign learned the hard way
        double best = 1e9;         // smallest |error| since motion (re)started
        double cpT = -1, cpErr = 0;// stall checkpoint
        bool   done = false;
        int    lastDir = -1;
        double lastRate = -1;
    };

    void Step(double now, double azErr, double altErr) {
        const double err[2] = { azErr, altErr };
        static const char* kName[2] = { "azimuth", "altitude" };
        for (int i = 0; i < 2; ++i) {
            Axis& a = m_ax[i];
            const double e = std::fabs(err[i]);
            if (a.done) {
                if (e <= kResumeDeg) continue;
                a.done = false; a.best = e; a.cpT = -1;
            }
            if (e <= kTolDeg) {
                Send(i, 0, 0.0);
                a.done = true;
                continue;
            }
            // Wrong way: the error grew well past the best it has been.
            if (e > a.best + kWrongWayDeg) {
                if (a.flipped) {
                    char b[160];
                    std::snprintf(b, sizeof b, "the %s axis went the wrong way twice (%.1f deg from home, "
                                  "best %.1f)", kName[i], e, a.best);
                    Fail(b);
                    return;
                }
                Send(i, 0, 0.0);
                a.flipped = true;
                a.best = e;
                a.cpT = -1;
                char b[160];
                std::snprintf(b, sizeof b, "%s moved away from home; reversing its direction and going on",
                              kName[i]);
                Log(b);
            }
            if (e < a.best) a.best = e;
            // Stall: more than a degree out and not closing.
            if (e > 1.0) {
                if (a.cpT < 0) { a.cpT = now; a.cpErr = e; }
                else if (now - a.cpT >= kStallS) {
                    if (a.cpErr - e < kStallGainDeg) {
                        char b[160];
                        std::snprintf(b, sizeof b, "the %s axis is not moving (%.1f deg from home); "
                                      "check the clutch and the cables", kName[i], e);
                        Fail(b);
                        return;
                    }
                    a.cpT = now; a.cpErr = e;
                }
            } else {
                a.cpT = -1;
            }
            double rate = e * 3600.0 / kTauS;
            if (rate > kMaxRate) rate = kMaxRate;
            if (rate < kMinRate) rate = kMinRate;
            // To shrink a positive to-go the angle must increase.
            const bool increase = (err[i] > 0) != a.flipped;
            Send(i, increase ? 0 : 1, rate);
        }
        if (m_ax[0].done && m_ax[1].done) {
            if (++m_settle >= kSettleTicks) {
                Halt();
                m_state = State::AtHome;
                char b[160];
                std::snprintf(b, sizeof b, "at home: azimuth %+.3f, altitude %+.3f deg off, in %.0f s",
                              azErr, altErr, now - m_startNow);
                Log(b);
            }
        } else {
            m_settle = 0;
        }
    }

    // A command only when it changes by more than 10%, so the serial line
    // and the log are not flooded five times a second.
    void Send(int axis, int dir, double rate) {
        Axis& a = m_ax[axis];
        if (rate <= 0.0) {
            if (a.lastRate == 0.0) return;
            a.lastRate = 0.0; a.lastDir = -1;
            if (m_h.drive) m_h.drive(axis, 0, 0.0);
            return;
        }
        if (dir == a.lastDir && a.lastRate > 0 &&
            std::fabs(rate - a.lastRate) <= 0.1 * a.lastRate) return;
        a.lastDir = dir; a.lastRate = rate;
        if (m_h.drive) m_h.drive(axis, dir, rate);
    }

    void Halt() {
        if (m_h.stopAxes) m_h.stopAxes();
        for (auto& a : m_ax) { a.lastRate = 0.0; a.lastDir = -1; }
    }

    void Fail(const std::string& w) {
        Halt();
        m_state = State::Failed;
        m_reason = w;
        Log("failed: " + w);
    }
    void Log(const std::string& s) { if (m_h.log) m_h.log("[HOME] " + s); }

    HomeHooks m_h;
    State  m_state = State::Idle;
    std::string m_reason;
    Axis   m_ax[2];
    double m_startNow = 0, m_lastRead = 0, m_deadline = 0;
    double m_startAz = 0, m_startAlt = 0;
    int    m_settle = 0;
};

} // namespace raduk::app
