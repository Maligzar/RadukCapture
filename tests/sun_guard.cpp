// sun_guard: phase 184.0. No slew ends near the Sun, or passes it on the
// way, while the Sun is up -- and the mount layer refuses it whichever
// panel or thread sent the GoTo.
#include "core/SunGuard.h"
#include "core/MountProxy.h"
#include <cmath>
#include <cstdio>
#include <memory>

using namespace raduk::core;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

// The least mount that counts GoTos.
class CountingMount : public IMount {
public:
    int gotos = 0;
    bool Connect(const std::string&, int) override { return true; }
    void Disconnect() override {}
    bool IsConnected() const override { return true; }
    bool GetRADec(double& r, double& d) override { r = 0; d = 0; return true; }
    bool GetAltAz(double& a, double& z) override { a = 0; z = 0; return true; }
    bool GoToRADec(double, double) override { ++gotos; return true; }
    bool IsSlewing() override { return false; }
    void CancelGoTo() override {}
    bool SetTrackingMode(TrackingMode) override { return true; }
    TrackingMode GetTrackingMode() override { return OFF; }
    bool SlewFixed(int, int, int) override { return true; }
    void StopSlew(int) override {}
    bool SyncRADec(double, double) override { return true; }
    bool IsAligned() override { return true; }
    bool PulseGuide(GuideDirection, int) override { return true; }
    bool IsPulseGuiding() override { return false; }
    bool GetVersion(int& a, int& b) override { a = b = 0; return true; }
    const std::string& ConnectionId() const override { return id; }
    std::string id;
};

// A Sun up in the south and a target, both given in alt/az; RA/Dec are
// filled so the end check sees the same geometry (any consistent frame
// works for a separation, so alt/az doubles as dec/RA*15 here).
static SunGuardInput Horiz(double sunAlt, double sunAz, double toAlt, double toAz,
                           bool from, double fromAlt = 0, double fromAz = 0) {
    SunGuardInput in;
    in.sunKnown = true;
    in.sunDecDeg = sunAlt; in.sunRaH = sunAz / 15.0;
    in.targetDecDeg = toAlt; in.targetRaH = toAz / 15.0;
    in.horizKnown = true;
    in.sunAltDeg = sunAlt; in.sunAzDeg = sunAz;
    in.targetAltDeg = toAlt; in.targetAzDeg = toAz;
    in.fromKnown = from; in.fromAltDeg = fromAlt; in.fromAzDeg = fromAz;
    return in;
}

int main() {
    // 1. Unknown Sun: refused, never waved through.
    {
        SunGuardInput in;
        const auto v = CheckSunGuard(in);
        CHECK(!v.allowed && v.why.find("not known") != std::string::npos);
    }
    // 2. The threshold, on the equator with no site: 19.9 deg refused, 20.1 allowed.
    {
        SunGuardInput in; in.sunKnown = true; in.sunRaH = 0; in.sunDecDeg = 0;
        in.targetDecDeg = 0; in.targetRaH = 19.9 / 15.0;
        auto v = CheckSunGuard(in);
        CHECK(!v.allowed && std::fabs(v.endSepDeg - 19.9) < 1e-6);
        CHECK(v.why.find("no site set") != std::string::npos);   // the Sun taken as up
        in.targetRaH = 20.1 / 15.0;
        v = CheckSunGuard(in);
        CHECK(v.allowed && !v.routeChecked);
    }
    // 3. Sun below the horizon: even the Sun's own position is allowed.
    {
        const auto v = CheckSunGuard(Horiz(-12.0, 300.0, -12.0, 300.0, false));
        CHECK(v.allowed && !v.sunUp);
    }
    // ...but a Sun just at the horizon still counts as up.
    {
        const auto v = CheckSunGuard(Horiz(-0.5, 270.0, 5.0, 275.0, false));
        CHECK(!v.allowed && v.sunUp);
    }
    // 4. The way there: both ends 26 deg clear, the route straight through the Sun.
    {
        const auto v = CheckSunGuard(Horiz(30.0, 180.0, 30.0, 210.0, true, 30.0, 150.0));
        CHECK(v.endSepDeg > 25.0 && v.endSepDeg < 27.0);
        CHECK(!v.allowed && v.routeChecked && v.routeMinSepDeg < 1.0);
        CHECK(v.why.find("on the way") != std::string::npos);
    }
    // The same slew with no current position. Until 2026-12-15 only the
    // end was judged and it went; the route through the Sun was never seen.
    // Now the Sun is up and the way cannot be checked, so it is refused.
    {
        const auto v = CheckSunGuard(Horiz(30.0, 180.0, 30.0, 210.0, false));
        CHECK(!v.allowed && !v.routeChecked && v.sunUp);
        CHECK(v.why.find("could not be read") != std::string::npos);
        // Not only the hidden-route case: any slew, however clear its end.
        const auto far = CheckSunGuard(Horiz(30.0, 180.0, 40.0, 0.0, false));
        CHECK(far.endSepDeg > 100.0 && !far.allowed);
        // With the Sun down the Earth is in the way: allowed with no position.
        const auto night = CheckSunGuard(Horiz(-5.0, 300.0, 30.0, 210.0, false));
        CHECK(night.allowed && !night.sunUp);
        // Sun exactly at the threshold (-1.0) is not up; a hair above is.
        CHECK(CheckSunGuard(Horiz(-1.0, 300.0, 30.0, 210.0, false)).allowed);
        CHECK(!CheckSunGuard(Horiz(-0.99, 300.0, 30.0, 210.0, false)).allowed);
        // A position known: the route is checked and this one is clear.
        const auto known = CheckSunGuard(Horiz(30.0, 180.0, 40.0, 0.0, true, 40.0, 20.0));
        CHECK(known.allowed && known.routeChecked);
    }
    // 5. Short way round in azimuth: 330 -> 30 crosses north, not south.
    {
        const auto north = CheckSunGuard(Horiz(10.0,   0.0, 10.0, 30.0, true, 10.0, 330.0));
        const auto south = CheckSunGuard(Horiz(10.0, 180.0, 10.0, 30.0, true, 10.0, 330.0));
        CHECK(!north.allowed);
        CHECK(south.allowed && south.routeChecked && south.routeMinSepDeg > 100.0);
    }
    // 6. The dog-leg, not a great circle: both axes at one rate, the
    // longer one finishing alone. From (10, 100) to (50, 200): diagonal to
    // (50, 140), then along altitude 50 to az 200. A Sun at (25, 150) is
    // 19.7 deg from the great circle between the ends (worked out by
    // hand) but 22.5 deg from the route the mount actually drives.
    {
        const double dogleg = SlewRouteMinSunSepDeg(10, 100, 50, 200, 25, 150);
        CHECK(dogleg > 22.0 && dogleg < 23.0);
        // And a Sun on the leg itself is found: (50, 170) is on the second part.
        CHECK(SlewRouteMinSunSepDeg(10, 100, 50, 200, 50, 170) < 0.6);
        // Diagonal part: at t = 20 the tube is at (30, 120).
        CHECK(SlewRouteMinSunSepDeg(10, 100, 50, 200, 30, 120) < 0.6);
    }
    // 7. Clear on both counts: allowed, and says so in numbers.
    {
        const auto v = CheckSunGuard(Horiz(20.0, 240.0, 40.0, 100.0, true, 30.0, 60.0));
        CHECK(v.allowed && v.routeChecked && v.routeMinSepDeg >= 20.0 && v.why.empty());
    }

    // 8. The mount layer. A refused GoTo never reaches the backend, never
    // makes the tracker yield, and is counted once with its reason.
    {
        MountProxy proxy;
        auto* m = static_cast<CountingMount*>(proxy.SetBackend(std::make_unique<CountingMount>()));
        int yields = 0;
        proxy.SetBeforeGoTo([&] { ++yields; });
        // Unset guard: allowed, as before this phase.
        CHECK(proxy.GoToRADec(1.0, 10.0) && m->gotos == 1 && yields == 1);
        proxy.SetGoToGuard([](double ra, double, std::string& why) {
            if (ra < 2.0) { why = "the target is 5 deg from the Sun"; return false; }
            return true;
        });
        const unsigned before = proxy.GoToRefusals();
        CHECK(!proxy.GoToRADec(1.0, 10.0));
        CHECK(m->gotos == 1 && yields == 1);
        CHECK(proxy.GoToRefusals() == before + 1);
        CHECK(proxy.LastGoToRefusal().find("5 deg") != std::string::npos);
        CHECK(proxy.GoToRADec(5.0, 10.0) && m->gotos == 2 && yields == 2);
        CHECK(proxy.GoToRefusals() == before + 1);   // an allowed GoTo is not a refusal
        // A disconnected proxy still answers "no" without asking the guard.
        proxy.ClearBackend();
        CHECK(!proxy.GoToRADec(1.0, 10.0) && proxy.GoToRefusals() == before + 1);
    }

    // 9. Phase 184.1: manual motion is warned once on entry, re-armed only
    // after leaving by the margin, and quiet with the Sun down or in a
    // solar session.
    {
        SunProximityWatch w;
        CHECK(w.Tick(40.0, true, false).empty());
        const std::string m = w.Tick(19.0, true, false);
        CHECK(m.find("19 deg") != std::string::npos && w.Inside());
        CHECK(w.Tick(15.0, true, false).empty());        // once
        CHECK(w.Tick(21.0, true, false).empty() && w.Inside());   // inside the margin
        CHECK(w.Tick(22.5, true, false).empty() && !w.Inside());  // left
        CHECK(!w.Tick(18.0, true, false).empty());       // re-armed
        SunProximityWatch d;
        CHECK(d.Tick(5.0, false, false).empty());        // Sun down
        CHECK(d.Tick(5.0, true, true).empty());          // solar session
        CHECK(!d.Tick(5.0, true, false).empty());        // session over: warned
    }

    // Debt S4. A solar session lifted the guard until the app closed: one
    // started at noon still had it off at midnight, filter long off.
    {
        const double noon = 2461346.0;            // any JD; only differences count
        const double hour = 1.0 / 24.0;
        SolarSession ss;
        CHECK(!ss.Active());
        CHECK(ss.Tick(noon, true, 40.0).empty());          // none running: nothing to say
        ss.Start(noon);
        CHECK(ss.Active());
        CHECK(ss.Tick(noon + 1 * hour, true, 35.0).empty() && ss.Active());   // Sun up: runs
        CHECK(ss.Tick(noon + 5 * hour, true, 0.5).empty() && ss.Active());    // on the horizon: still up
        const std::string why = ss.Tick(noon + 6 * hour, true, -1.5);         // set
        CHECK(why.find("set") != std::string::npos && !ss.Active());
        CHECK(ss.Tick(noon + 6.1 * hour, true, -3.0).empty());                // said once
        std::printf("  solar session at sunset: %s\n", why.c_str());

        // And the guard comes back on with it: the GoTo it allowed is refused.
        MountProxy p;
        auto* m = static_cast<CountingMount*>(p.SetBackend(std::make_unique<CountingMount>()));
        p.SetGoToGuard([&](double, double, std::string& w) {
            if (ss.Active()) return true;
            w = "the target is 3 deg from the Sun";
            return false;
        });
        ss.Start(noon);
        CHECK(p.GoToRADec(1.0, 2.0) && m->gotos == 1);
        ss.Tick(noon + 7 * hour, true, -5.0);
        CHECK(!p.GoToRADec(1.0, 2.0) && m->gotos == 1);

        // Ended by the person.
        ss.Start(noon);
        CHECK(ss.End() && !ss.Active());
        CHECK(!ss.End());                                   // a second end changes nothing

        // No site: sunset unknowable, so 12 hours.
        ss.Start(noon);
        CHECK(ss.Tick(noon + 11.9 * hour, false, 0.0).empty() && ss.Active());
        const std::string why2 = ss.Tick(noon + 12.0 * hour, false, 0.0);
        CHECK(why2.find("12 hours") != std::string::npos && !ss.Active());

        // A site set later, after dark: ends at the next tick.
        ss.Start(noon);
        CHECK(ss.Tick(noon + 1 * hour, false, 0.0).empty() && ss.Active());
        CHECK(!ss.Tick(noon + 2 * hour, true, -20.0).empty() && !ss.Active());
    }

    if (fails) { std::printf("sun_guard: %d failure(s)\n", fails); return 1; }
    std::printf("sun_guard: all passed\n");
    return 0;
}
