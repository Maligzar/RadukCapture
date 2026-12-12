// ============================================================
//  Phase 199.0: the home count (core/MountHome.h)
//
//    1. Unwrapping: the count keeps going past 360, both ways, and
//       180 out and 180 back leaves it where it started.
//    2. Home is a winding state: SET HOME after a turn keeps the turn.
//    3. To-go is the net turn negated, so it unwinds the long way when
//       the long way is the way it came.
//    4. A jump between readings is doubted, not silently charged.
//    5. Save and restore: carried over when the mount barely moved,
//       doubted after a real move, dropped when it is somewhere else,
//       refused across frames.
//    6. Quick Align position test and the daylight Sun band.
// ============================================================

#include "core/MountHome.h"

#include <cmath>
#include <cstdio>
#include <string>

using raduk::core::HomeKeeper;
namespace mh = raduk::core::mounthome;

static int g_fail = 0;
static void Check(bool ok, const std::string& what, const std::string& detail = "") {
    printf("  [%s] %-64s %s\n", ok ? "PASS" : "FAIL", what.c_str(), detail.c_str());
    if (!ok) g_fail++;
}
static bool Near(double a, double b, double tol = 1e-6) { return std::fabs(a - b) <= tol; }
static std::string F(double v) { char b[32]; std::snprintf(b, sizeof b, "%.3f", v); return b; }

// Turn the keeper's mount by `deg` in small steps, as a poll would see it.
static void Turn(HomeKeeper& k, double& az, double alt, double deg, double step = 5.0) {
    const int n = (int)std::ceil(std::fabs(deg) / step);
    for (int i = 0; i < n; ++i) {
        az += deg / n;
        k.Sample(az, alt);
    }
}

int main() {
    printf("=== mount_home (phase 199.0) ===\n");

    printf("-- unwrapping --\n");
    {
        HomeKeeper k; double az = 350, alt = 0;
        k.Sample(az, alt);
        Turn(k, az, alt, 400);
        Check(Near(k.UnwrappedAz(), 750, 1e-6), "400 clockwise from 350: count 750, past a full turn", F(k.UnwrappedAz()));
        Turn(k, az, alt, -900);
        Check(Near(k.UnwrappedAz(), -150, 1e-6), "then 900 back: count -150", F(k.UnwrappedAz()));
        HomeKeeper k2; double a2 = 10;
        k2.Sample(a2, 0); Turn(k2, a2, 0, 180); Turn(k2, a2, 0, -180);
        Check(Near(k2.UnwrappedAz(), 10), "180 out and 180 back: where it started", F(k2.UnwrappedAz()));
        Check(!k2.Doubtful() && k2.Jumps() == 0, "continuous motion raises no doubt");
        Check(!k.Sample(NAN, 0), "a NaN reading is refused");
    }

    printf("-- home and to-go --\n");
    {
        HomeKeeper k; double az = 0, alt = 0;
        k.Sample(az, alt);
        Check(k.SetHome(HomeKeeper::Source::QuickAlign, true, 0, 0), "home set at the Quick Align position");
        Turn(k, az, alt, 200);   // the short way back across north would be +160
        Check(Near(k.AzToHomeDeg(), -200), "after 200 clockwise, to-go is -200 (the way it came), not +160",
              F(k.AzToHomeDeg()));
        Turn(k, az, alt, 250);   // now 450, i.e. 90 on the compass
        Check(Near(k.AzToHomeDeg(), -450), "after 450 in all, to-go is -450: one and a quarter turns back",
              F(k.AzToHomeDeg()));
        k.Sample(az, 35.0);
        Check(Near(k.AltToHomeDeg(), -35), "altitude to-go is the plain difference", F(k.AltToHomeDeg()));
        Check(!k.SetHome(HomeKeeper::Source::Restored), "SET HOME refuses the Restored source");

        HomeKeeper h; double a = 0;
        h.Sample(a, 0); Turn(h, a, 0, 360);   // a full turn the long way round
        h.SetHome(HomeKeeper::Source::SetByHand);
        Turn(h, a, 0, -30);
        Check(Near(h.AzToHomeDeg(), 30), "SET HOME after a full turn keeps the turn: to-go +30, not -330",
              F(h.AzToHomeDeg()));
        Check(Near(h.UnwrappedAz(), 330), "the count itself is not reset by SET HOME", F(h.UnwrappedAz()));
    }

    printf("-- a jump between readings --\n");
    {
        HomeKeeper k; k.Sample(0, 0); k.SetHome(HomeKeeper::Source::QuickAlign);
        k.Sample(150, 0);
        Check(k.Doubtful(), "a 150-degree jump is doubted", k.Doubt());
        Check(Near(k.UnwrappedAz(), 150), "and the short way is still assumed", F(k.UnwrappedAz()));
        k.ConfirmCount();
        Check(!k.Doubtful(), "ConfirmCount clears the doubt");
        k.ClearHome("alignment lost");
        Check(!k.HasHome() && k.Dropped() == "alignment lost", "ClearHome drops home and says why");
    }

    printf("-- save and restore --\n");
    {
        HomeKeeper k; double az = 20, alt = 0;
        k.Sample(az, alt); k.SetHome(HomeKeeper::Source::QuickAlign, true, 0.1, 359.9);
        Turn(k, az, 45, 300);
        const std::string rec = k.Save();
        Check(rec.find("frame=encoder") != std::string::npos && rec.find("home=1") != std::string::npos,
              "the record names its frame and that home is set");

        HomeKeeper r1; std::string why;
        Check(r1.Restore(rec, why), "restore a good record", why);
        Check(r1.GetSource() == HomeKeeper::Source::Restored, "its source is Restored");
        r1.Sample(az + 2.0, 45);   // tracking drift while closed
        Check(r1.HasHome() && !r1.Doubtful() && Near(r1.AzToHomeDeg(), -302),
              "moved 2 degrees while closed: carried over, trusted, count continues", F(r1.AzToHomeDeg()));
        double za = 0, zz = 0;
        Check(r1.HomeZ(za, zz) && Near(za, 0.1) && Near(zz, 359.9), "the hand control's reading at home survives");

        HomeKeeper r2; r2.Restore(rec, why); r2.Sample(az + 25.0, 45);
        Check(r2.HasHome() && r2.Doubtful(), "moved 25 degrees while closed: kept but doubted", r2.Doubt());

        HomeKeeper r3; r3.Restore(rec, why); r3.Sample(az + 120.0, 45);
        Check(!r3.HasHome() && !r3.Dropped().empty(), "120 degrees away: another setup, dropped", r3.Dropped());

        HomeKeeper r4; r4.SetFrame("altaz");
        Check(!r4.Restore(rec, why) && why.find("frame") != std::string::npos,
              "an encoder record is refused in the alt/az frame", why);
        HomeKeeper r5;
        Check(!r5.Restore("v=1\nframe=encoder\nunwrapped=1\nlastAz=1\nlastAlt=0\nhome=0\n", why),
              "a record with no home set restores nothing", why);
        Check(!r5.Restore("rubbish", why), "rubbish restores nothing", why);
        Check(!r5.HasHome() && !r5.HasSample(), "and leaves the keeper untouched");
    }

    printf("-- Quick Align position and the Sun --\n");
    {
        Check(mh::AtQuickAlignPosition(0.4, 359.2), "alt 0.4, az 359.2: at the Quick Align position");
        Check(!mh::AtQuickAlignPosition(0.0, 12.0), "az 12: not (the mount moved first)");
        Check(!mh::AtQuickAlignPosition(40.0, 0.0), "alt 40: not (aligned on a star)");
        Check(!mh::SunRisk(false, 10, 30, 0, 20), "Sun down: no risk");
        Check(mh::SunRisk(true, 25, 60, 0, 20), "Sun at 25 inside the 0..60 band: risk");
        Check(mh::SunRisk(true, 75, 60, 0, 20), "Sun at 75, within 20 of the band's top: risk");
        Check(!mh::SunRisk(true, 85, 60, 0, 20), "Sun at 85, clear of the band: no risk");
    }

    printf("\n%s: %d failure(s)\n", g_fail ? "FAILED" : "PASSED", g_fail);
    return g_fail ? 1 : 0;
}
