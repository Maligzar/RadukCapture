// alt_approach: a GoTo that ends with the altitude gears loaded the way the
// tube's weight pulls (phase 219.3; the owner's front-heavy 8SE, 2026-12-24).
//
//   1. The plan: up by default, down and off from rig.ini; the legs and
//      their time; how much of the weight's hold is left with altitude
//      (cos alt) and the warning above 70 deg; not done near the zenith or
//      where the first leg would go below 3 deg.
//   2. On the emulated 8SE (NexStar semantics): the last leg moves the tube
//      up, the mount ends where the GoTo put it, and tracking resumes.
//   3. Down, for a back-heavy tube: the mirror image.
//   4. STOP during the first leg: no second leg, the axis stopped.
//   5. An axis whose positive way is down (a mount wired the other way):
//      the first leg's reading gives it away, and the lift stops there.
#include "core/MountEmulator.h"
#include "core/AltApproach.h"
#include "core/SkyMath.h"

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <thread>
#include <vector>

using namespace raduk::core;

static int g_fail = 0;
static void Check(bool ok, const std::string& what, const std::string& detail = "") {
    printf("  [%s] %-62s %s\n", ok ? "PASS" : "FAIL", what.c_str(), detail.c_str());
    fflush(stdout);
    if (!ok) g_fail++;
}

// Altitude readings every 100 ms while the lift runs.
struct Trace {
    std::vector<double> alt;
};

static bool Sleeper(IMount& m, Trace& tr, int ms, int stopAfterMs, int& elapsed) {
    for (int t = 0; t < ms; t += 100) {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        elapsed += 100;
        double a = 0, z = 0;
        if (m.GetAltAz(a, z)) tr.alt.push_back(a);
        if (stopAfterMs > 0 && elapsed >= stopAfterMs) return false;
    }
    return true;
}

class ReversedAlt : public MountEmulator {
public:
    bool SlewVariable(int axis, int direction, double arcsecPerSec) override {
        if (axis == 1) direction = direction == 0 ? 1 : 0;
        return MountEmulator::SlewVariable(axis, direction, arcsecPerSec);
    }
};

static void GoAltAz(IMount& m, double alt, double az) {
    double ra = 0, dec = 0;
    AltAzToRADecNow(alt, az, ra, dec);
    m.GoToRADec(ra, dec);
}
static void Settle(IMount& m) {
    for (int i = 0; i < 600 && m.IsSlewing(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(100));
    std::this_thread::sleep_for(std::chrono::milliseconds(1000));
}

int main() {
    printf("A GoTo ends with the altitude gears loaded the way the weight pulls (phase 219.3)\n");

    printf("  1. the plan\n");
    {
        Check(ParseAltApproach("") == AltApproachDir::Up && ParseAltApproach("UP") == AltApproachDir::Up &&
              ParseAltApproach(" down ") == AltApproachDir::Down && ParseAltApproach("off") == AltApproachDir::Off,
              "up by default; down and off from rig.ini");
        const auto p = PlanAltLift(AltApproachDir::Up, 45.0);
        Check(p.go && p.finalDir == +1 && p.legAs == 360.0f && p.legMs == 3000,
              "at 45 deg: down 360\" then up 360\" at 120 \"/s, 3 s a leg", p.why);
        Check(std::fabs(p.holdShare - 0.707) < 0.01 && !p.weak, "the weight holds 71% of its level hold there");
        const auto hi = PlanAltLift(AltApproachDir::Up, 75.0);
        Check(hi.go && hi.weak && hi.why.find("weak") != std::string::npos && std::fabs(hi.holdShare - 0.259) < 0.01,
              "at 75 deg it still lifts, says the hold is weak (26%)", hi.why);
        Check(!PlanAltLift(AltApproachDir::Up, 86.0).go, "above 85 deg it is not done (near the zenith)");
        Check(!PlanAltLift(AltApproachDir::Up, 3.05).go && PlanAltLift(AltApproachDir::Up, 3.2).go,
              "not where the first leg would go below 3 deg");
        Check(PlanAltLift(AltApproachDir::Down, 3.05).go, "a downward finish goes up first, so low is fine");
        Check(!PlanAltLift(AltApproachDir::Off, 45.0).go && !PlanAltLift(AltApproachDir::Up, std::nan("")).go,
              "off, or the altitude unknown: nothing");
    }

#ifdef _WIN32
    _putenv("RADUK_EMU_NEXSTAR=1");
#else
    setenv("RADUK_EMU_NEXSTAR", "1", 1);
#endif
    MountEmulator m;
    m.Connect("COM9");
    GoAltAz(m, 40.0, 150.0);
    Settle(m);
    m.SetTrackingMode(IMount::ALT_AZ);

    printf("  2. up, on the emulated 8SE\n");
    {
        double a0 = 0, z0 = 0;
        m.GetAltAz(a0, z0);
        const auto p = PlanAltLift(AltApproachDir::Up, a0);
        Trace tr; int el = 0;
        std::string why;
        const bool ok = RunAltLift(m, p, [&](int ms) { return Sleeper(m, tr, ms, 0, el); }, why);
        std::this_thread::sleep_for(std::chrono::milliseconds(300));
        double a1 = 0, z1 = 0;
        m.GetAltAz(a1, z1);
        Check(ok, "the lift finishes", why);
        const size_t n = tr.alt.size();
        double minA = 1e9; for (double v : tr.alt) minA = (std::min)(minA, v);
        char b[160];
        std::snprintf(b, sizeof b, "lowest %+.0f\", end %+.0f\" from the start", (minA - a0) * 3600.0, (a1 - a0) * 3600.0);
        Check(n > 10 && (minA - a0) * 3600.0 < -250.0, "the first leg went down about 360\"", b);
        Check(n > 10 && tr.alt[n - 1] > tr.alt[n - 5], "the last motion was upward", b);
        // The sky moves on while it runs (tracking resumes after): within 60".
        Check(std::fabs((a1 - a0) * 3600.0) < 60.0, "it ends where the GoTo put it (within 60\")", b);
        Check(m.GetTrackingMode() != IMount::OFF, "tracking is on after", IMount::TrackingModeName(m.GetTrackingMode()));
    }

    printf("  3. down, for a back-heavy tube\n");
    {
        double a0 = 0, z0 = 0;
        m.GetAltAz(a0, z0);
        const auto p = PlanAltLift(AltApproachDir::Down, a0);
        Trace tr; int el = 0;
        std::string why;
        const bool ok = RunAltLift(m, p, [&](int ms) { return Sleeper(m, tr, ms, 0, el); }, why);
        double maxA = -1e9; for (double v : tr.alt) maxA = (std::max)(maxA, v);
        const size_t n = tr.alt.size();
        Check(ok && (maxA - a0) * 3600.0 > 250.0 && n > 5 && tr.alt[n - 1] < tr.alt[n - 5],
              "up first, the last motion downward", why);
    }

    printf("  4. STOP during the first leg\n");
    {
        double a0 = 0, z0 = 0;
        m.GetAltAz(a0, z0);
        const auto p = PlanAltLift(AltApproachDir::Up, a0);
        Trace tr; int el = 0;
        std::string why;
        const bool ok = RunAltLift(m, p, [&](int ms) { return Sleeper(m, tr, ms, 1000, el); }, why);
        std::this_thread::sleep_for(std::chrono::milliseconds(300));
        double a1 = 0, z1 = 0; m.GetAltAz(a1, z1);
        std::this_thread::sleep_for(std::chrono::milliseconds(1000));
        double a2 = 0, z2 = 0; m.GetAltAz(a2, z2);
        char b[120];
        std::snprintf(b, sizeof b, "%+.0f\" from the start, %+.0f\" in the next second", (a1 - a0) * 3600.0, (a2 - a1) * 3600.0);
        Check(!ok && why.find("first leg") != std::string::npos, "it says it stopped in the first leg", why);
        Check((a1 - a0) * 3600.0 < -60.0 && std::fabs((a2 - a1) * 3600.0) < 30.0,
              "the axis stopped where it was; no second leg", b);
    }

    printf("  5. an axis whose positive way is down\n");
    {
        ReversedAlt r;
        r.Connect("COM8");
        GoAltAz(r, 40.0, 150.0);
        Settle(r);
        r.SetTrackingMode(IMount::ALT_AZ);
        double a0 = 0, z0 = 0; r.GetAltAz(a0, z0);
        const auto p = PlanAltLift(AltApproachDir::Up, a0);
        Trace tr; int el = 0;
        std::string why;
        const bool ok = RunAltLift(r, p, [&](int ms) { return Sleeper(r, tr, ms, 0, el); }, why);
        Check(!ok && why.find("not trusting") != std::string::npos, "the first leg's reading stops it", why);
        Check(el <= p.legMs + 100, "no second leg was run", std::to_string(el) + " ms");
        r.Disconnect();
    }

    m.Disconnect();
    printf("\n%s (%d failed)\n", g_fail ? "FAIL" : "PASS", g_fail);
    return g_fail ? 1 : 0;
}
