// transit_desk: phase 190.1. The six bodies seen from the site, the list
// searched only where the satellite is up (and agreeing with a search of
// every 5 s), arming refused for the Sun and near it outside a solar
// session, and the countdown's point, lock and save in order.
#include "../src/core/TransitDesk.h"
#include <chrono>
#include <cmath>
#include <cstdio>

using namespace raduk::sky;
using namespace raduk::core;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

static const LunarObserver kPalomar = {33.354136, 243.1375, 1704.89, true};
static const char* kIss1 = "1 25544U 98067A   26305.53114906  .00006056  00000+0  11739-3 0  9995";
static const char* kIss2 = "2 25544  51.6332 340.4448 0007086 335.8887  24.1768 15.49140542593046";

static TransitBody Fixed(const char* name, double ra, double dec, double radius, bool sun = false) {
    TransitBody b;
    b.name = name;
    b.isSun = sun;
    b.where = [=](double, const LunarObserver&, double& r, double& d, double& rad) { r = ra; d = dec; rad = radius; return true; };
    return b;
}

static double SepArcsec(double ra1, double dec1, double ra2, double dec2) {
    const double k = 3.14159265358979323846 / 180.0;
    const double c = std::sin(dec1 * k) * std::sin(dec2 * k) +
                     std::cos(dec1 * k) * std::cos(dec2 * k) * std::cos((ra1 - ra2) * 15.0 * k);
    return std::acos(c > 1 ? 1 : (c < -1 ? -1 : c)) / k * 3600.0;
}

int main() {
    // 1. The catalog list from rig.ini.
    {
        const auto c = ParseTransitCatalogs(" 25544, 48274;20580  x  25544 -3 0 12a");
        CHECK(c.size() == 3);
        if (c.size() == 3) CHECK(c[0] == 25544 && c[1] == 48274 && c[2] == 20580);
        CHECK(ParseTransitCatalogs(kTransitDefaultSatellites).size() == 3);
        CHECK(ParseTransitCatalogs("").empty());
        CHECK(ClampTransitDays(0) == kTransitDefaultDays);
        CHECK(ClampTransitDays(30) == kTransitMaxDays);
        CHECK(ClampTransitDays(2) == 2.0);
    }

    const Tle tle = ParseTle("ISS (ZARYA)", kIss1, kIss2);
    CHECK(tle.valid);
    const double t0 = tle.epochJd;

    // 2. The bodies from the site: the parallax is applied, the radii are discs.
    {
        double r = 0, d = 0, rad = 0, rg = 0, dg = 0, radg = 0;
        CHECK(TransitMoonAt(t0, kPalomar, r, d, rad));
        CHECK(TransitMoonAt(t0, LunarObserver{}, rg, dg, radg));
        const double moonPar = SepArcsec(r, d, rg, dg);
        std::printf("Moon: radius %.0f\", parallax %.0f\"\n", rad, moonPar);
        CHECK(rad > 850 && rad < 1030);
        CHECK(moonPar < 3700.0);
        CHECK(TransitSunAt(t0, kPalomar, r, d, rad));
        CHECK(TransitSunAt(t0, LunarObserver{}, rg, dg, radg));
        std::printf("Sun: radius %.0f\", parallax %.1f\"\n", rad, SepArcsec(r, d, rg, dg));
        CHECK(rad > 940 && rad < 985);
        CHECK(SepArcsec(r, d, rg, dg) < 9.5);
        double sr = 0, sd = 0;
        SunRADec(t0, sr, sd);
        CHECK(SepArcsec(rg, dg, sr, sd) < 1.0);   // the geocentre gives back the geocentric place
        for (const char* p : { "Venus", "Mars", "Jupiter", "Saturn" }) {
            CHECK(TransitPlanetAt(p, t0, kPalomar, r, d, rad));
            CHECK(TransitPlanetAt(p, t0, LunarObserver{}, rg, dg, radg));
            const auto sz = PlanetApparentSizeAt(p, t0);
            std::printf("%s: radius %.1f\" (disc %.1f\"), parallax %.1f\"\n", p, rad, sz.discArcsec / 2, SepArcsec(r, d, rg, dg));
            CHECK(std::fabs(rad - sz.discArcsec / 2) < 0.1 * rad + 0.2);
            CHECK(SepArcsec(r, d, rg, dg) < 40.0);
        }
        CHECK(!TransitPlanetAt("Pluto", t0, kPalomar, r, d, rad));
        const auto bodies = StandardTransitBodies();
        CHECK(bodies.size() == 6);
        int suns = 0;
        for (const auto& b : bodies) if (b.isSun) { ++suns; CHECK(b.name == "Sun"); }
        CHECK(suns == 1);
    }

    // 3. A body on the ISS's path is found; the newest elements are used;
    //    a catalog not in the file is said.
    Sgp4 s;
    CHECK(s.Init(tle));
    SatPassLimits lim;
    const auto passes = FindPasses(s, kPalomar, tle.epochJd, 24.0, lim, 40.0);
    CHECK(!passes.empty());
    if (passes.empty()) { std::printf("transit_desk: no pass\n"); return 1; }
    const double tc = passes.front().peakJd - 30.0 / 86400.0;
    const SatLook at = SatLookAt(s, tc, kPalomar);
    {
        Tle old = tle;
        old.epochJd -= 3.0;          // an older set of the same satellite
        old.name = "ISS (OLD)";
        const std::vector<Tle> els = { old, tle };
        const auto r = PlanTransits(els, {25544, 99999}, kPalomar, tle.epochJd, 1.0,
                                    {Fixed("Sun", at.raHours, at.decDeg, 960.0, true)});
        CHECK(r.searched == 1);
        CHECK(r.missing.size() == 1 && r.missing[0] == 99999);
        CHECK(r.rows.size() == 1);
        if (!r.rows.empty()) {
            CHECK(r.rows[0].sat == "ISS (ZARYA)");
            CHECK(std::fabs(r.rows[0].ev.jd - tc) * 86400.0 < 0.05);
            CHECK(r.rows[0].ev.crossing && r.rows[0].ev.isSun);
        }
    }

    // 4. The real bodies over a day: the search over the stretches the ISS
    //    is up finds exactly what a 5 s search of the whole day finds.
    {
        const auto bodies = StandardTransitBodies();
        TransitSearch cfg;
        cfg.nearMissRadii = 1e6;     // every closest approach, so a day has events to compare
        // 80, not 90 (2026-12-19): Offset's flat-sky separation is a
        // small-angle formula, and near 90 deg its kinks make dips a few
        // seconds wide, narrower than the 5 s grid, so which of the two
        // searches lands on one is chance. With Planet94's Saturn one fell
        // at 85 deg on the window grid and not the day grid. Nothing that
        // far off is a transit; the comparison stays wide.
        cfg.refineWithinDeg = 80.0;
        const auto t1 = std::chrono::steady_clock::now();
        const auto r = PlanTransits({tle}, {25544}, kPalomar, tle.epochJd, 1.0, bodies, cfg);
        const auto t2 = std::chrono::steady_clock::now();
        const auto all = FindTransits(s, tle, kPalomar, bodies, tle.epochJd, 24.0, cfg);
        const auto t3 = std::chrono::steady_clock::now();
        const double msWin = std::chrono::duration<double, std::milli>(t2 - t1).count();
        const double msAll = std::chrono::duration<double, std::milli>(t3 - t2).count();
        std::printf("one day, wide: %zu by windows (%.0f ms), %zu by the whole day (%.0f ms)\n",
                    r.rows.size(), msWin, all.size(), msAll);
        CHECK(!all.empty());
        CHECK(r.rows.size() == all.size());
        for (size_t i = 0; i < r.rows.size() && i < all.size(); ++i) {
            CHECK(r.rows[i].ev.body == all[i].body);
            // A close approach is a sharp minimum and agrees to the
            // millisecond; one tens of degrees off is broad, and the grid's
            // phase moves it by tenths of a second.
            const double tol = all[i].sepArcsec < 3.0 * 3600.0 ? 0.01 : 0.5;
            const double dt = (r.rows[i].ev.jd - all[i].jd) * 86400.0;
            if (std::fabs(dt) >= 0.01) std::printf("  %s %.0f deg off: %.3f s apart\n", all[i].body.c_str(), all[i].sepArcsec / 3600.0, dt);
            CHECK(std::fabs(dt) < tol);
        }
        CHECK(msWin < msAll);
        // The default settings over three days of three satellites (one
        // here) finish in moments.
        const auto t4 = std::chrono::steady_clock::now();
        const auto r3 = PlanTransits({tle}, ParseTransitCatalogs(kTransitDefaultSatellites), kPalomar,
                                     tle.epochJd, kTransitDefaultDays, bodies);
        const double ms3 = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t4).count();
        std::printf("three days, defaults: %zu events, %d searched, %zu missing, %.0f ms\n",
                    r3.rows.size(), r3.searched, r3.missing.size(), ms3);
        CHECK(r3.searched == 1 && r3.missing.size() == 2);
        CHECK(ms3 < 20000.0);
        for (const auto& row : r3.rows) std::printf("  %s\n", DescribeTransit(row.sat.c_str(), row.ev).c_str());
    }

    // 5. Arming.
    {
        TransitRow row;
        row.sat = "ISS";
        row.ev.body = "Moon";
        row.ev.jd = tc;
        row.ev.altDeg = at.altDeg; row.ev.azDeg = at.azDeg;
        const double now = tc - 600.0 / 86400.0;
        // At night (whatever the Sun is doing at tc, place the body far
        // from it by using the anti-solar point when the Sun is up).
        double sAlt = 0, sAz = 0;
        SunAltAzAt(tc, kPalomar, sAlt, sAz);
        std::printf("Sun at the test transit: alt %.0f az %.0f\n", sAlt, sAz);
        if (sAlt > -1.0) { row.ev.altDeg = 45.0; row.ev.azDeg = std::fmod(sAz + 180.0, 360.0); }
        CHECK(TransitArmWhyNot(row, now, kPalomar, true).empty());
        CHECK(!TransitArmWhyNot(row, tc + 1.0 / 86400.0, kPalomar, true).empty());
        CHECK(TransitArmWhyNot(row, tc - 10.0 / 86400.0, kPalomar, true).find("too late") != std::string::npos);
        CHECK(TransitArmWhyNot(row, now, LunarObserver{}, true).find("site") != std::string::npos);
        // The Sun: refused outside a solar session, allowed inside one.
        TransitRow sun = row;
        sun.ev.body = "Sun"; sun.ev.isSun = true;
        CHECK(TransitArmWhyNot(sun, now, kPalomar, true).find("solar session") != std::string::npos);
        CHECK(TransitArmWhyNot(sun, now, kPalomar, false).empty());
        // Near the Sun while it is up: find a daytime moment and put the
        // body 10 deg from it.
        double day = tc;
        for (int i = 0; i < 48; ++i) {
            SunAltAzAt(day, kPalomar, sAlt, sAz);
            if (sAlt > 30.0) break;
            day += 1.0 / 48.0;
        }
        CHECK(sAlt > 30.0);
        TransitRow venus = row;
        venus.ev.body = "Venus";
        venus.ev.jd = day;
        venus.ev.altDeg = sAlt - 10.0; venus.ev.azDeg = sAz;
        const std::string why = TransitArmWhyNot(venus, day - 600.0 / 86400.0, kPalomar, true);
        std::printf("near the Sun: %s\n", why.c_str());
        CHECK(why.find("from the Sun") != std::string::npos);
        CHECK(TransitArmWhyNot(venus, day - 600.0 / 86400.0, kPalomar, false).empty());
        venus.ev.altDeg = sAlt - 40.0;
        if (venus.ev.altDeg > 5.0) CHECK(TransitArmWhyNot(venus, day - 600.0 / 86400.0, kPalomar, true).empty());
    }

    // 6. The countdown: point a minute before, lock 15 s before, save 5 s after.
    {
        const double ev = 2461000.5;
        auto at = [&](double sec) { return ev + sec / 86400.0; };
        TransitCountdown c;
        CHECK(!c.Active());
        CHECK(c.Tick(at(-30)) == TransitAction::None);   // not armed
        c.Arm(ev);
        CHECK(c.Active());
        CHECK(c.Tick(at(-120)) == TransitAction::None);
        CHECK(c.Tick(at(-60.5)) == TransitAction::None);
        CHECK(c.Tick(at(-60)) == TransitAction::Point);
        CHECK(c.Tick(at(-59)) == TransitAction::None);
        CHECK(c.Tick(at(-15)) == TransitAction::Lock);
        CHECK(c.Tick(at(0)) == TransitAction::None);
        CHECK(c.Tick(at(4.9)) == TransitAction::None);
        CHECK(c.Tick(at(5)) == TransitAction::Save);
        CHECK(!c.Active());
        CHECK(c.Tick(at(6)) == TransitAction::None);
        // Armed late: point and lock come one after the other.
        TransitCountdown late;
        late.Arm(ev);
        CHECK(late.Tick(at(-12)) == TransitAction::Point);
        CHECK(late.Tick(at(-12)) == TransitAction::Lock);
        CHECK(late.Tick(at(-12)) == TransitAction::None);
        // The PC slept through it: nothing is moved.
        TransitCountdown slept;
        slept.Arm(ev);
        CHECK(slept.Tick(at(30)) == TransitAction::Missed);
        CHECK(!slept.Active());
        // Cancelled.
        TransitCountdown cx;
        cx.Arm(ev);
        cx.Cancel();
        CHECK(!cx.Active());
        CHECK(cx.Tick(at(-60)) == TransitAction::None);
    }

    // 7. What is said, and the ring.
    {
        CHECK(TransitRetroSeconds(0.0f) == kTransitRetroMinSec);
        CHECK(TransitRetroSeconds(60.0f) == 60.0f);
        CHECK(TransitCountdownText(83.2) == "T-01:24");
        CHECK(TransitCountdownText(0.0) == "T-00:00");
        CHECK(TransitCountdownText(-4.5) == "T+00:04");
        CHECK(TransitCountdownText(3725) == "T-1:02:05");
        TransitEvent e;
        e.driveSolved = true; e.driveNorthKm = -1.2; e.driveEastKm = 0.5;
        e.driveKm = std::hypot(-1.2, 0.5); e.bandHalfWidthKm = 3.4;
        CHECK(TransitDriveText(e) == "1.3 km SE (+/-3.4)");
        const std::string url = TransitMapUrl(kPalomar, e);
        std::printf("map: %s\n", url.c_str());
        CHECK(url.rfind("https://www.openstreetmap.org/?mlat=33.34334&mlon=-116.85", 0) == 0);
        TransitEvent none;
        CHECK(TransitDriveText(none) == "-");
        CHECK(TransitMapUrl(kPalomar, none).find("mlat=33.35414") != std::string::npos);
        TransitRow r; r.ev.body = "Sun"; r.ev.isSun = true; r.ev.crossing = true;
        CHECK(TransitWhatText(r) == "crosses Sun (solar session)");
        r.ev.body = "Moon"; r.ev.isSun = false; r.ev.crossing = false;
        CHECK(TransitWhatText(r) == "misses Moon");
    }

    if (fails) { std::printf("transit_desk: %d failure(s)\n", fails); return 1; }
    std::printf("transit_desk: all passed\n");
    return 0;
}
