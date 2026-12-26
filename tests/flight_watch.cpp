// ============================================================
//  Phase 204.1: each aircraft's path through this sky
//  (src/sky/AircraftSky.h's 204.1 part, src/net/FlightWatch.h)
//
//    1. A pressure altitude becomes a true height on the day's
//       sea-level pressure (about 27 ft per hPa), as an altimeter set
//       to that pressure reads; with no pressure it is used as it is.
//    2. The GNSS height wins over a corrected pressure altitude.
//    3. The angle between two points of the sky.
//    4. The closest pass to a point of the sky is found between the
//       track's points, not only at them: when, how close, how fast.
//    5. A dead-reckoned path from the feed: straight overhead reads 90
//       deg; 450 kt east at 35,000 ft is at 75.7 deg after 10 s; the
//       path stops where the fix can no longer be dead-reckoned; a
//       pressure-only aircraft is placed higher on a high-pressure day.
// ============================================================

#include "net/FlightWatch.h"

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

using namespace raduk::net;
using namespace raduk::sky;

static int g_fail = 0;
static void Check(bool ok, const std::string& what, const std::string& detail = "") {
    printf("  [%s] %-66s %s\n", ok ? "PASS" : "FAIL", what.c_str(), detail.c_str());
    if (!ok) g_fail++;
}
static bool Near(double a, double b, double tol) { return std::fabs(a - b) <= tol; }
static std::string D(double v) { char b[64]; snprintf(b, sizeof(b), "%.6g", v); return b; }

// A made-up site (not the owner's), high like a desert plateau.
static const FlightSite kSite{ 40.0, -105.0, 1600.0 };
static const double kNow = 1797685000.0;

static void TestPressure() {
    printf("\n1-2. Height from a pressure altitude\n");
    Check(Near(PressureAltToTrueFt(5000.0, 1013.25), 5000.0, 0.5), "on the standard day it is unchanged",
          D(PressureAltToTrueFt(5000.0, 1013.25)));
    const double hi = PressureAltToTrueFt(0.0, 1023.25);
    Check(Near(hi, 271.5, 3.0), "10 hPa above standard: about 270 ft higher at sea level", D(hi));
    const double lo = PressureAltToTrueFt(10000.0, 1003.25);
    Check(lo < 10000.0 - 230.0 && lo > 10000.0 - 290.0,
          "10 hPa below standard at 10,000 ft: lower by about the same, as an altimeter set to it reads", D(lo));
    Check(PressureAltToTrueFt(8000.0, NAN) == 8000.0, "no pressure: used as it is");
    Check(PressureAltToTrueFt(8000.0, 700.0) == 8000.0, "an impossible pressure: used as it is");
    Check(std::isnan(PressureAltToTrueFt(NAN, 1013.25)), "no altitude stays none");
    Check(AircraftHeightFt(31000.0, 30000.0, 1030.0) == 31000.0, "the GNSS height wins");
    Check(AircraftHeightFt(NAN, 30000.0, 1013.25) == PressureAltToTrueFt(30000.0, 1013.25),
          "with no GNSS height, the corrected pressure altitude");
}

static void TestSep() {
    printf("\n3. Angle between two points of the sky\n");
    Check(Near(SkySepDeg(0, 0, 0, 90), 90.0, 1e-9), "horizon north to horizon east is 90 deg");
    Check(Near(SkySepDeg(90, 10, 0, 250), 90.0, 1e-9), "zenith to any horizon point is 90 deg");
    Check(Near(SkySepDeg(45, 10, 45, 10), 0.0, 1e-6), "the same point is 0");
    Check(Near(SkySepDeg(10, 359.5, 10, 0.5), 0.985, 0.002), "across north, azimuth wraps", D(SkySepDeg(10, 359.5, 10, 0.5)));
}

static void TestApproach() {
    printf("\n4. The closest pass\n");
    std::vector<AirTrackPt> across;
    for (int i = 0; i <= 30; ++i) across.push_back({ (double)i, 30.0, 100.0 + i, 12.0 });
    const AirApproach a = ClosestApproach(across, 30.0, 115.3);
    Check(a.ok, "a path of 31 points is read");
    Check(a.minSepDeg < 0.01, "a path straight through the point comes within 0.01 deg", D(a.minSepDeg));
    Check(Near(a.tMinSec, 15.3, 0.05), "between the one-second points: at 15.3 s", D(a.tMinSec));
    Check(Near(a.rateDegPerSec, std::cos(30.0 * 3.14159265358979 / 180.0), 0.002),
          "1 deg of azimuth a second at 30 deg up is 0.866 deg/s across the sky", D(a.rateDegPerSec));
    Check(Near(a.sepNowDeg, SkySepDeg(30, 100, 30, 115.3), 1e-9), "where it is now, too");
    Check(Near(a.altAtMinDeg, 30.0, 1e-6) && Near(a.rangeAtMinKm, 12.0, 1e-6), "its altitude and range at the pass");

    std::vector<AirTrackPt> miss;
    for (int i = 0; i <= 30; ++i) miss.push_back({ (double)i, 32.0, 100.0 + i, 12.0 });
    const AirApproach m = ClosestApproach(miss, 30.0, 115.0);
    Check(Near(m.minSepDeg, 2.0, 0.05), "a path 2 deg above passes 2 deg off", D(m.minSepDeg));

    std::vector<AirTrackPt> away;
    for (int i = 0; i <= 10; ++i) away.push_back({ (double)i, 30.0, 100.0 + i, 12.0 });
    const AirApproach w = ClosestApproach(away, 30.0, 95.0);
    Check(Near(w.minSepDeg, w.sepNowDeg, 1e-9) && w.tMinSec == 0.0, "moving away: the closest is now");

    const AirApproach late = ClosestApproach(away, 30.0, 140.0);
    Check(Near(late.tMinSec, 10.0, 1e-9), "still closing at the end of the path: the end", D(late.tMinSec));

    Check(!ClosestApproach({}, 30.0, 100.0).ok && !ClosestApproach({ across[0] }, 30.0, 100.0).ok,
          "no path, or one point, is not a pass");
}

static Aircraft Jet(double posUnix) {
    Aircraft a;
    a.hex = "a1b2c3"; a.callsign = "TST123"; a.type = "B738";
    a.latDeg = kSite.latDeg; a.lonDeg = kSite.lonDeg;
    a.altGeomFt = 35000.0; a.altBaroFt = 34500.0;
    a.gsKts = 450.0; a.trackDeg = 90.0; a.vertRateFpm = 0.0;
    a.posUnix = posUnix;
    return a;
}

static void TestTrack() {
    printf("\n5. A path from the feed\n");
    const Aircraft a = Jet(kNow);
    const auto t = AircraftSkyTrack(a, kNow, kSite, NAN);
    Check(t.size() == 31, "a fresh fix: 31 points over 30 s", std::to_string(t.size()));
    if (t.size() == 31) {
        Check(Near(t[0].altDeg, 90.0, 0.01), "straight overhead now: 90 deg", D(t[0].altDeg));
        const double h = 35000.0 * 0.3048 - kSite.elevM;
        const double want = std::atan2(h, 2315.0) * 180.0 / 3.14159265358979;
        Check(Near(t[10].altDeg, want, 0.15), "450 kt east for 10 s: 2.3 km east, about 75.7 deg up", D(t[10].altDeg));
        Check(Near(t[10].azDeg, 90.0, 0.5), "and due east", D(t[10].azDeg));
        const AirApproach z = ClosestApproach(t, 90.0, 0.0);
        Check(z.minSepDeg < 0.01 && z.tMinSec < 0.05, "closest to the zenith now");
        Check(Near(z.rateDegPerSec, 231.5 / h * 180.0 / 3.14159265358979, 0.03),
              "crossing the zenith at speed over height: about 1.46 deg/s", D(z.rateDegPerSec));
    }

    const auto old = AircraftSkyTrack(Jet(kNow - 20.0), kNow, kSite, NAN);
    Check(old.size() == 11, "a fix 20 s old: the path stops 30 s after it, 10 s from now", std::to_string(old.size()));

    Aircraft parked = Jet(kNow); parked.onGround = true;
    Check(AircraftSkyTrack(parked, kNow, kSite, NAN).empty(), "on the ground: no path");
    Aircraft noAlt = Jet(kNow); noAlt.altGeomFt = NAN; noAlt.altBaroFt = NAN;
    Check(AircraftSkyTrack(noAlt, kNow, kSite, NAN).empty(), "no height: no path");

    // Pressure only, 10 km north: a high-pressure day puts it higher.
    Aircraft p = Jet(kNow);
    p.altGeomFt = NAN; p.altBaroFt = 10000.0; p.latDeg = kSite.latDeg + 0.09; p.gsKts = NAN; p.trackDeg = NAN;
    const auto pStd = AircraftSkyTrack(p, kNow, kSite, NAN);
    const auto pHigh = AircraftSkyTrack(p, kNow, kSite, 1033.25);
    Check(!pStd.empty() && !pHigh.empty() && pHigh[0].altDeg > pStd[0].altDeg + 0.2,
          "pressure only: 20 hPa above standard places it higher",
          pStd.empty() || pHigh.empty() ? "" : D(pStd[0].altDeg) + " -> " + D(pHigh[0].altDeg));
    Check(pStd.size() == 3, "no speed or track: held only 2 s past the fix", std::to_string(pStd.size()));
    Check(Near(PredictedHeightFt(Jet(kNow), PredictAircraft(Jet(kNow), kNow), 990.0), 35000.0, 1e-6),
          "a GNSS height is never pressure-corrected");
}

int main() {
    printf("Flight watch (phase 204.1)\n");
    TestPressure();
    TestSep();
    TestApproach();
    TestTrack();
    printf("\n%s\n", g_fail ? "FAILED" : "All flight watch checks passed");
    return g_fail ? 1 : 0;
}
