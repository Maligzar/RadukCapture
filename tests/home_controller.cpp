// ============================================================
//  Phase 199.0: HOME, the way it came (app/HomeController.h)
//
//  A simulated alt-az mount with motor counts (wrapping at 360), a
//  command latency, a top speed and a sign convention, fed through the
//  real keeper (core/MountHome.h):
//    1. After 200 degrees clockwise, HOME goes 200 back, not 160 across
//       north, and the count never winds further than it started.
//    2. One and a quarter turns: all of it unwound.
//    3. Both axes arrive inside the tolerance without overshooting much.
//    4. Already home: nothing moves.
//    5. A mount whose sign is the other way: reversed once, still home,
//       and the wrong-way excursion is small.
//    6. A slipped clutch (motor turns, count does not): stall, failed,
//       axes stopped.
//    7. Readings lost for 2 s: failed, axes stopped.
//    8. Abort (STOP, a jog): stopped at once, no command after it.
//    9. Unreadable at the start: refused, nothing moves.
//   10. Debt M2: a jog the person makes while HOME drives. Unannounced,
//       HOME reads the jog as its own axis going the wrong way and flips
//       its direction (why every jog in the app must call Abort); after
//       Abort the jog flips nothing, and the next HOME starts clean.
// ============================================================

#include "app/HomeController.h"
#include "core/MountHome.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

using raduk::app::HomeController;
using raduk::app::HomeHooks;
using raduk::core::HomeKeeper;

static int g_fail = 0;
static void Check(bool ok, const std::string& what, const std::string& detail = "") {
    printf("  [%s] %-64s %s\n", ok ? "PASS" : "FAIL", what.c_str(), detail.c_str());
    if (!ok) g_fail++;
}
static std::string F(double v) { char b[32]; std::snprintf(b, sizeof b, "%.3f", v); return b; }

struct SimMount {
    // True axis angles, unwrapped (what the cable feels).
    double az = 0, alt = 0;
    int    sign[2] = { +1, +1 };      // +1: direction 0 increases the angle
    double pendRate[2] = { 0, 0 }, rate[2] = { 0, 0 };   // deg/s, signed
    bool   slipAz = false;            // motor runs, axis does not
    bool   readFail = false;
    int    stops = 0, drives = 0;
    double maxAbsAz = 0, minAz = 1e9, maxAz = -1e9;
    bool   commandAfterStop = false, stoppedFlag = false;

    void Step(double dt) {
        // One tick of latency: what was sent last tick takes effect now.
        for (int i = 0; i < 2; ++i) rate[i] = pendRate[i];
        if (!slipAz) az += rate[0] * dt;
        alt += rate[1] * dt;
        if (az < minAz) minAz = az;
        if (az > maxAz) maxAz = az;
    }
    bool Read(double& rawAz, double& rawAlt) const {
        if (readFail) return false;
        rawAz = std::fmod(az, 360.0); if (rawAz < 0) rawAz += 360.0;
        rawAlt = alt;
        return true;
    }
};

struct Rig {
    SimMount m;
    HomeKeeper k;
    std::vector<std::string> log;
    HomeHooks Hooks() {
        HomeHooks h;
        h.toGo = [this](double& az, double& alt) {
            double ra = 0, rl = 0;
            if (!m.Read(ra, rl)) return false;
            k.Sample(ra, rl);
            az = k.AzToHomeDeg(); alt = k.AltToHomeDeg();
            return true;
        };
        h.drive = [this](int axis, int dir, double asps) {
            if (m.stoppedFlag) m.commandAfterStop = true;
            m.drives++;
            double degps = asps / 3600.0;
            if (degps > 4.5) degps = 4.5;      // the mount's own top speed
            m.pendRate[axis] = (dir == 0 ? 1 : -1) * m.sign[axis] * degps;
            return true;
        };
        h.stopAxes = [this] { m.stops++; m.pendRate[0] = m.pendRate[1] = 0; m.rate[0] = m.rate[1] = 0; };
        h.log = [this](const std::string& s) { log.push_back(s); };
        return h;
    }
    // Move the mount by hand-control slews (not HOME), sampled as the poll would.
    void Slew(double dAz, double dAlt) {
        const int n = (int)std::ceil(std::max(std::fabs(dAz), std::fabs(dAlt)) / 4.0) + 1;
        for (int i = 0; i < n; ++i) {
            m.az += dAz / n; m.alt += dAlt / n;
            double ra = 0, rl = 0; m.Read(ra, rl); k.Sample(ra, rl);
        }
    }
    // Run HOME to the end. Returns seconds taken.
    double Run(HomeController& c, double limitS = 400) {
        double t = 0;
        std::string why;
        if (!c.Start(t, why)) { log.push_back("start refused: " + why); return -1; }
        while (c.moving() && t < limitS) {
            m.Step(0.2);
            t += 0.2;
            c.Tick(t);
        }
        return t;
    }
};

static void Home0(Rig& r) {
    double ra = 0, rl = 0; r.m.Read(ra, rl); r.k.Sample(ra, rl);
    r.k.SetHome(HomeKeeper::Source::QuickAlign, true, 0, 0);
}

int main() {
    printf("=== home_controller (phase 199.0) ===\n");

    printf("-- 200 clockwise: home goes 200 back, not 160 across north --\n");
    {
        Rig r; Home0(r);
        r.Slew(200, 40);
        HomeController c(r.Hooks());
        r.m.minAz = 1e9; r.m.maxAz = -1e9;
        const double t = r.Run(c);
        Check(c.state() == HomeController::State::AtHome, "arrived", HomeController::Name(c.state()));
        Check(std::fabs(r.m.az) <= HomeController::kTolDeg + 1e-9, "azimuth back to 0 by the cable's count, not 360",
              F(r.m.az));
        Check(r.m.maxAz <= 200.0 + 1e-6, "never wound further than where it started", F(r.m.maxAz));
        Check(r.m.minAz >= -0.1, "and overshot home by under 0.1 degree", F(r.m.minAz));
        Check(std::fabs(r.m.alt) <= HomeController::kTolDeg + 1e-9, "altitude back to level", F(r.m.alt));
        Check(t > 40 && t < 80, "about 200 deg at 4 deg/s plus the slow finish", F(t));
        Check(r.m.stops >= 1, "the axes were stopped at the end");
    }

    printf("-- one and a quarter turns --\n");
    {
        Rig r; Home0(r);
        r.Slew(300, 10); r.Slew(-90, 0); r.Slew(240, 0);   // net +450, compass 90
        HomeController c(r.Hooks());
        r.m.minAz = 1e9; r.m.maxAz = -1e9;
        r.Run(c);
        Check(c.state() == HomeController::State::AtHome && std::fabs(r.m.az) <= 0.021,
              "all 450 degrees unwound, not the 90 the compass suggests", F(r.m.az));
        Check(r.m.maxAz <= 450.0 + 1e-6, "never wound past 450", F(r.m.maxAz));
    }

    printf("-- already home --\n");
    {
        Rig r; Home0(r);
        HomeController c(r.Hooks());
        std::string why;
        Check(c.Start(0, why) && c.state() == HomeController::State::AtHome && r.m.drives == 0,
              "at home: AtHome at once, nothing driven");
    }

    printf("-- a mount whose azimuth sign is the other way --\n");
    {
        Rig r; Home0(r);
        r.m.sign[0] = -1;
        r.Slew(120, 0);
        HomeController c(r.Hooks());
        r.m.minAz = 1e9; r.m.maxAz = -1e9;
        r.Run(c);
        Check(c.state() == HomeController::State::AtHome && std::fabs(r.m.az) <= 0.021,
              "reversed once and still arrived", F(r.m.az));
        Check(c.Flipped(0) == 1 && c.Flipped(1) == 0, "only the azimuth was reversed");
        Check(r.m.maxAz - 120.0 < 4.0, "the wrong-way excursion stayed under 4 degrees", F(r.m.maxAz - 120.0));
        bool said = false;
        for (auto& l : r.log) if (l.find("reversing") != std::string::npos) said = true;
        Check(said, "and the log says so");
    }

    printf("-- a slipped clutch --\n");
    {
        Rig r; Home0(r);
        r.Slew(90, 0);
        r.m.slipAz = true;
        HomeController c(r.Hooks());
        r.Run(c);
        Check(c.state() == HomeController::State::Failed &&
              c.reason().find("not moving") != std::string::npos, "failed: the azimuth is not moving", c.reason());
        Check(r.m.pendRate[0] == 0 && r.m.pendRate[1] == 0, "both axes stopped");
    }

    printf("-- readings lost --\n");
    {
        Rig r; Home0(r);
        r.Slew(90, 20);
        HomeController c(r.Hooks());
        std::string why;
        c.Start(0, why);
        double t = 0;
        for (int i = 0; i < 10; ++i) { r.m.Step(0.2); t += 0.2; c.Tick(t); }
        r.m.readFail = true;
        for (int i = 0; i < 20 && c.moving(); ++i) { r.m.Step(0.2); t += 0.2; c.Tick(t); }
        Check(c.state() == HomeController::State::Failed &&
              c.reason().find("could not be read") != std::string::npos, "failed after 2 s blind", c.reason());
        Check(r.m.pendRate[0] == 0 && r.m.pendRate[1] == 0, "both axes stopped");
    }

    printf("-- abort --\n");
    {
        Rig r; Home0(r);
        r.Slew(180, 30);
        HomeController c(r.Hooks());
        std::string why;
        c.Start(0, why);
        double t = 0;
        for (int i = 0; i < 15; ++i) { r.m.Step(0.2); t += 0.2; c.Tick(t); }
        c.Abort("STOP pressed");
        r.m.stoppedFlag = true;
        for (int i = 0; i < 10; ++i) { r.m.Step(0.2); t += 0.2; c.Tick(t); }
        Check(c.state() == HomeController::State::Stopped && c.reason() == "STOP pressed", "stopped, with the reason");
        Check(!r.m.commandAfterStop && r.m.pendRate[0] == 0 && r.m.pendRate[1] == 0,
              "no motion command after the stop");
        std::string w2;
        Check(c.Start(t, w2), "HOME can be pressed again after a stop");
    }

    printf("-- unreadable at the start --\n");
    {
        Rig r; Home0(r);
        r.Slew(50, 0);
        r.m.readFail = true;
        HomeController c(r.Hooks());
        std::string why;
        Check(!c.Start(0, why) && r.m.drives == 0 && c.state() == HomeController::State::Idle,
              "refused, nothing driven", why);
    }

    printf("-- a jog while HOME drives (debt M2) --\n");
    {
        // Unannounced: the jog drives azimuth away from home on top of HOME.
        Rig r; Home0(r);
        r.Slew(180, 0);
        HomeController c(r.Hooks());
        std::string why;
        c.Start(0, why);
        double t = 0;
        for (int i = 0; i < 10; ++i) { r.m.Step(0.2); t += 0.2; c.Tick(t); }
        for (int i = 0; i < 10 && c.Flipped(0) == 0; ++i) {
            r.m.pendRate[0] = +4.0;          // the person's jog, away from home
            r.m.Step(0.2); t += 0.2; c.Tick(t);
        }
        Check(c.Flipped(0) == 1, "an unannounced jog makes HOME flip the azimuth (the bug)");
    }
    {
        // Announced: Abort first, as the arrow keys and remote jog now do.
        Rig r; Home0(r);
        r.Slew(180, 0);
        HomeController c(r.Hooks());
        std::string why;
        c.Start(0, why);
        double t = 0;
        for (int i = 0; i < 10; ++i) { r.m.Step(0.2); t += 0.2; c.Tick(t); }
        c.Abort("an arrow-key jog");
        r.m.stoppedFlag = true;
        for (int i = 0; i < 10; ++i) { r.m.pendRate[0] = +4.0; r.m.Step(0.2); t += 0.2; c.Tick(t); }
        Check(c.state() == HomeController::State::Stopped && c.Flipped(0) == 0,
              "after Abort the jog flips nothing", HomeController::Name(c.state()));
        Check(!r.m.commandAfterStop, "and HOME sends nothing under the jog");
        r.m.pendRate[0] = 0; r.m.stoppedFlag = false;
        const double t2 = r.Run(c);
        Check(c.state() == HomeController::State::AtHome && c.Flipped(0) == 0 &&
              std::fabs(r.m.az) <= HomeController::kTolDeg + 1e-9,
              "HOME pressed again arrives without a flip", F(t2));
    }

    printf("\n%s: %d failure(s)\n", g_fail ? "FAILED" : "PASSED", g_fail);
    return g_fail ? 1 : 0;
}
