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
//    8. Home worked out from the hand control (199.2), for a mount
//       aligned before the app started: the short way to where it reads
//       alt 0 az 0, in counts, whichever way the counts run; refused when
//       the counts' direction is not known; always doubted.
//    7. The move log (199.1): a GoTo is one move with its cause, a 5 Hz
//       drive at its slowest is not cut into pieces, tracking is never a
//       move but its creep is logged, and a hand control slew with no
//       command is logged with no cause.
// ============================================================

#include "core/MountHome.h"

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

using raduk::core::HomeKeeper;
using raduk::core::MoveLog;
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

    printf("-- Home worked out from the hand control (199.2) --\n");
    {
        double hAz = 0, hAlt = 0;
        // Hand control at alt 40 az 120, counts at 1000.0 / 40.0, same direction.
        bool ok = mh::InferHome(1000.0, 40.0, 40.0, 120.0, 1.0, 1.0, hAz, hAlt);
        Check(ok && Near(hAz, 880.0) && Near(hAlt, 0.0), "same direction: 120 deg back in the count, 40 down",
              std::to_string(hAz) + " / " + std::to_string(hAlt));
        // Hand control az 300: home is 60 the other way, the short way.
        ok = mh::InferHome(1000.0, 40.0, 40.0, 300.0, 1.0, 1.0, hAz, hAlt);
        Check(ok && Near(hAz, 1060.0),
              "az 300: 60 deg forward, the short way", std::to_string(hAz));
        // Counts run against the hand control on azimuth.
        ok = mh::InferHome(1000.0, 40.0, 40.0, 120.0, -1.0, 1.0, hAz, hAlt);
        Check(ok && Near(hAz, 1120.0),
              "counts reversed: the count goes up 120 to get there", std::to_string(hAz));
        Check(!mh::InferHome(1000.0, 40.0, 40.0, 120.0, 0.0, 1.0, hAz, hAlt), "direction not known: refused");
        Check(!mh::InferHome(1000.0, 40.0, NAN, 120.0, 1.0, 1.0, hAz, hAlt), "no hand control reading: refused");

        HomeKeeper k;
        k.Sample(10.0, 40.0);
        Check(k.SetHomeAt(HomeKeeper::Source::Inferred, -110.0, 0.0, true, 0.0, 0.0, "worked out"),
              "SetHomeAt takes the worked-out home");
        Check(k.HasHome() && k.Doubtful() && Near(k.AzToHomeDeg(), -120.0) && Near(k.AltToHomeDeg(), -40.0),
              "home 120 back and 40 down, and doubted (HOME asks first)");
        Check(std::string(HomeKeeper::SourceName(k.GetSource())) == "inferred", "its source is 'inferred'");
        double za = 9, zz = 9;
        Check(k.HomeZ(za, zz) && Near(za, 0.0) && Near(zz, 0.0), "the hand control should read 0, 0 there");
        const std::string rec = k.Save();
        HomeKeeper r;
        std::string why;
        Check(r.Restore(rec, why) && r.Doubtful(), "saved and restored with its doubt", why);
        Check(!k.SetHomeAt(HomeKeeper::Source::Inferred, NAN, 0, true, 0, 0, "x"), "a home that is not a number: refused");
    }

    printf("-- The move log --\n");
    {
        // Drive a simulated axis through the log at a given poll rate.
        struct Run {
            MoveLog log;
            std::vector<MoveLog::Move> got;
            double t = 0, az = 100, alt = 30;
            void Hold(double secs, double dt, double rateAz = 0, double rateAlt = 0) {
                for (double e = 0; e < secs - 1e-9; e += dt) {
                    t += dt; az += rateAz * dt; alt += rateAlt * dt;
                    MoveLog::Move m;
                    if (log.Feed(t, az, alt, m)) got.push_back(m);
                }
            }
        };
        Run g;
        g.Hold(6, 2.0);                          // resting, 2 s poll
        g.log.SetCause("goto");
        g.Hold(40, 2.0, 4.0, 0.5);               // a GoTo: 160 deg in az, 20 in alt
        g.Hold(6, 2.0);                          // settled
        Check(g.got.size() == 1, "a GoTo, polled every 2 s: one move", std::to_string(g.got.size()));
        if (!g.got.empty()) {
            const auto& m = g.got[0];
            Check(m.kind == "move" && m.cause == "goto", "kind move, cause goto", m.kind + "/" + m.cause);
            Check(Near(m.fromAz, 100, 1e-9) && Near(m.toAz, 260, 1e-6), "from 100 to 260 in the count",
                  std::to_string(m.fromAz) + " -> " + std::to_string(m.toAz));
            Check(Near(m.toAlt - m.fromAlt, 20, 1e-6), "and 20 up in altitude");
        }
        Check(g.log.Cause().empty(), "the cause is used up by the move it named");

        Run h;   // HOME's drive at 5 Hz, slowing to its slowest rate near home
        h.Hold(3, 0.2);
        h.log.SetCause("home");
        h.Hold(20, 0.2, -4.0);
        h.Hold(6, 0.2, -60.0 / 3600.0);          // 60"/s, the drive's floor
        h.Hold(4, 0.2);
        Check(h.got.size() == 1 && h.got[0].cause == "home",
              "HOME at 5 Hz, its slow end included: one move", std::to_string(h.got.size()));
        if (!h.got.empty())
            Check(Near(h.got[0].toAz, 100 - 80 - 0.1, 1e-6), "and it ends where the slow part ends",
                  std::to_string(h.got[0].toAz));

        Run k;   // sidereal tracking for 10 minutes: no move, steps every 0.5 deg
        k.Hold(600, 2.0, 15.0 / 3600.0, 3.0 / 3600.0);
        int moves = 0, creep = 0;
        for (auto& m : k.got) (m.kind == "move" ? moves : creep)++;
        Check(moves == 0, "tracking is never a move", std::to_string(moves));
        Check(creep == 5, "its creep is logged every 0.5 deg (2.55 deg in 10 min: 5 steps)",
              std::to_string(creep));

        Run u;   // the hand control slews with nothing commanded
        u.Hold(4, 2.0);
        u.Hold(10, 2.0, 0.0, -3.0);
        u.Hold(4, 2.0);
        Check(u.got.size() == 1 && u.got[0].cause.empty(), "a slew the app did not command: logged, no cause");

        Run r;   // a jog that stops and goes again is two moves
        r.Hold(4, 0.5);
        r.log.SetCause("jog");
        r.Hold(3, 0.5, 2.0);
        r.Hold(3, 0.5);
        r.log.SetCause("jog");
        r.Hold(3, 0.5, -2.0);
        r.Hold(3, 0.5);
        Check(r.got.size() == 2, "a jog, a pause, a jog back: two moves", std::to_string(r.got.size()));
        double net = 0;
        for (auto& m : r.got) net += m.toAz - m.fromAz;
        Check(Near(net, 0, 1e-6), "and they add up to the net turn", std::to_string(net));
    }

    printf("\n%s: %d failure(s)\n", g_fail ? "FAILED" : "PASSED", g_fail);
    return g_fail ? 1 : 0;
}
