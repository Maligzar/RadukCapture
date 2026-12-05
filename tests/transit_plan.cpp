// transit_plan: phase 190.0. A body placed on the satellite's own path is
// found as a crossing at the right moment; one placed to the side is a
// near miss, and driving the solved distance puts the observer on the line.
#include "../src/sky/TransitPlan.h"
#include <cmath>
#include <cstdio>

using namespace raduk::sky;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

static const LunarObserver kPalomar = {33.354136, 243.1375, 1704.89, true};
static const char* kIss1 = "1 25544U 98067A   26305.53114906  .00006056  00000+0  11739-3 0  9995";
static const char* kIss2 = "2 25544  51.6332 340.4448 0007086 335.8887  24.1768 15.49140542593046";

// A distant body fixed on the sky (parallax-free, like the Sun).
static TransitBody Fixed(const char* name, double ra, double dec, double radius) {
    TransitBody b;
    b.name = name;
    b.where = [=](double, const LunarObserver&, double& r, double& d, double& rad) { r = ra; d = dec; rad = radius; return true; };
    return b;
}

int main() {
    const Tle tle = ParseTle("ISS (ZARYA)", kIss1, kIss2);
    CHECK(tle.valid);
    Sgp4 s;
    CHECK(s.Init(tle));
    SatPassLimits lim;
    auto passes = FindPasses(s, kPalomar, tle.epochJd, 24.0, lim, 40.0);
    CHECK(!passes.empty());
    if (passes.empty()) { std::printf("transit_plan: no pass\n"); return 1; }
    const auto& p = passes.front();
    const double t0 = p.peakJd - 30.0 / 86400.0;   // a little before the peak
    const SatLook at = SatLookAt(s, t0, kPalomar);
    std::printf("pass peak alt %.0f; target placed at alt %.0f az %.0f\n", p.peakAlt, at.altDeg, at.azDeg);

    // 1. On the path: a crossing at t0.
    {
        auto ev = FindTransits(s, tle, kPalomar, {Fixed("Sun", at.raHours, at.decDeg, 960.0)}, t0 - 0.02, 0.96);
        CHECK(ev.size() == 1);
        if (!ev.empty()) {
            std::printf("on path: %s\n", DescribeTransit("ISS", ev[0]).c_str());
            CHECK(ev[0].crossing);
            CHECK(std::fabs(ev[0].jd - t0) * 86400.0 < 0.05);
            CHECK(ev[0].sepArcsec < 5.0);
            CHECK(ev[0].durationSec > 0.2 && ev[0].durationSec < 5.0);
            CHECK(ev[0].driveSolved && ev[0].driveKm < 0.2);
            CHECK(ev[0].bandHalfWidthKm > 0.5);
        }
    }
    // 2. To the side: a near miss; driving the solved distance makes it central.
    {
        // Shift the target across the track by 0.15 deg.
        double e1, n1, e2, n2, r;
        TransitBody probe = Fixed("x", at.raHours, at.decDeg, 1.0);
        transit_detail::Offset(s, probe, t0 - 0.1 / 86400.0, kPalomar, e1, n1, r);
        transit_detail::Offset(s, probe, t0 + 0.1 / 86400.0, kPalomar, e2, n2, r);
        const double L = std::hypot(e2 - e1, n2 - n1);
        const double pe = -(n2 - n1) / L, pn = (e2 - e1) / L;   // across the track
        const double shift = 540.0;   // arcsec
        const double dec = at.decDeg + pn * shift / 3600.0;
        const double ra = at.raHours + pe * shift / 3600.0 / std::cos(at.decDeg * 0.017453292519943295) / 15.0;
        const auto body = Fixed("Moon", ra, dec, 930.0 / 2.0 * 0.5);   // radius 232"
        auto ev = FindTransits(s, tle, kPalomar, {body}, t0 - 0.02, 0.96);
        CHECK(ev.size() == 1);
        if (!ev.empty()) {
            std::printf("to the side: %s\n", DescribeTransit("ISS", ev[0]).c_str());
            CHECK(!ev[0].crossing);
            CHECK(std::fabs(ev[0].sepArcsec - shift) < 40.0);
            CHECK(ev[0].driveSolved);
            const LunarObserver moved = transit_detail::Moved(kPalomar, ev[0].driveNorthKm, ev[0].driveEastKm);
            auto ev2 = FindTransits(s, tle, moved, {body}, t0 - 0.02, 0.96);
            CHECK(ev2.size() == 1);
            if (!ev2.empty()) {
                std::printf("after the drive: %s\n", DescribeTransit("ISS", ev2[0]).c_str());
                CHECK(ev2[0].crossing);
                CHECK(ev2[0].sepArcsec < 0.15 * ev2[0].radiusArcsec);
            }
        }
    }
    // 3. Far off the path: nothing. Below the horizon: nothing.
    {
        auto ev = FindTransits(s, tle, kPalomar, {Fixed("Jupiter", at.raHours, at.decDeg + 10.0, 20.0)}, t0 - 0.02, 0.96);
        CHECK(ev.empty());
        TransitSearch hi; hi.minAltDeg = 89.0;
        CHECK(FindTransits(s, tle, kPalomar, {Fixed("Sun", at.raHours, at.decDeg, 960.0)}, t0 - 0.02, 0.96, hi).empty());
    }
    // 4. The Sun is marked; stale elements are said.
    {
        TransitEvent e; e.body = "Sun"; e.isSun = true; e.crossing = true; e.elementsAgeDays = 3.0;
        const std::string d = DescribeTransit("ISS", e);
        CHECK(d.find("solar session") != std::string::npos);
        CHECK(d.find("stale") != std::string::npos);
    }
    if (fails) { std::printf("transit_plan: %d failure(s)\n", fails); return 1; }
    std::printf("transit_plan: all passed\n");
    return 0;
}
