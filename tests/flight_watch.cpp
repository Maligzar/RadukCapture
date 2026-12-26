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
//    6. Phase 204.2, the camera's field: its size from the plate scale
//       and the frame; which aircraft are in it, will cross it, or pass
//       within one field of it, in that order; the preview's line.
//    7. Phase 204.3, what a recording keeps: each aircraft within 2 deg
//       of the field over the next moment, its closest, when, and
//       whether inside the frame; caught between two looks.
//    8. Phase 204.4, the warning before a crossing: a countdown each
//       second and one cue; "in the field now" once; the same aircraft
//       not warned of again within a minute of its pass.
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

static void TestField() {
    printf("\n6. The camera's field (204.2)\n");
    const ScopeField f0 = FieldFromOptics(40.0, 120.0, 0.5, 1920, 1080);
    Check(f0.valid && Near(f0.radiusDeg, 0.15297, 1e-4) && Near(f0.widthDeg, 0.26667, 1e-4),
          "0.5\"/px over 1920x1080: 0.153 deg centre to corner, 0.267 deg wide",
          D(f0.radiusDeg) + " " + D(f0.widthDeg));
    Check(!FieldFromOptics(40, 120, 0.0, 1920, 1080).valid && !FieldFromOptics(40, 120, 0.5, 0, 1080).valid &&
          !FieldFromOptics(NAN, 120, 0.5, 640, 480).valid, "no plate scale, no frame or no pointing: no field");

    const std::vector<Aircraft> one{ Jet(kNow) };
    const auto at10 = AircraftSkyTrack(Jet(kNow), kNow, kSite, NAN)[10];
    const ScopeField ahead = FieldFromOptics(at10.altDeg, at10.azDeg, 0.5, 1920, 1080);
    auto r = PassesNearField(one, kNow, kSite, NAN, ahead);
    Check(r.size() == 1 && r[0].crossesField && !r[0].inFieldNow && Near(r[0].pass.tMinSec, 10.0, 0.1),
          "where it will be in 10 s: crosses the field in 10 s",
          r.empty() ? "none" : D(r[0].pass.tMinSec));
    if (!r.empty()) {
        Check(FieldPassText(r[0]) == "TST123 B738 35,000 ft, 9 km - crosses in 10 s", "the preview's line", FieldPassText(r[0]));
        Check(Near(r[0].heightFt, 35000.0, 1e-6) && r[0].label == "TST123", "its height and name");
    }

    const ScopeField zen = FieldFromOptics(90.0, 0.0, 0.5, 1920, 1080);
    r = PassesNearField(one, kNow, kSite, NAN, zen);
    Check(r.size() == 1 && r[0].inFieldNow && FieldPassText(r[0]).find(" - in the field") != std::string::npos,
          "straight up with the scope at the zenith: in the field now", r.empty() ? "none" : FieldPassText(r[0]));

    // Its path runs down the azimuth-90 line, so a step in azimuth is beside it.
    const double perDegAz = std::cos(at10.altDeg * 3.14159265358979 / 180.0);
    const ScopeField off = FieldFromOptics(at10.altDeg, at10.azDeg + 0.30 / perDegAz, 0.5, 1920, 1080);
    r = PassesNearField(one, kNow, kSite, NAN, off);
    Check(r.size() == 1 && !r[0].crossesField && Near(r[0].pass.minSepDeg, 0.30, 0.03)
          && FieldPassText(r[0]).find("passes 0.3 deg off in") != std::string::npos,
          "0.3 deg beside its path: within one field, a near miss", r.empty() ? "none" : FieldPassText(r[0]));

    const ScopeField far = FieldFromOptics(at10.altDeg, at10.azDeg + 1.0 / perDegAz, 0.5, 1920, 1080);
    Check(PassesNearField(one, kNow, kSite, NAN, far).empty(), "1 deg beside it, more than a field away: not listed");
    Check(PassesNearField(one, kNow, kSite, NAN, FieldFromOptics(30, 270, 0.5, 1920, 1080)).empty(),
          "the other side of the sky: not listed");
    Check(PassesNearField(one, kNow, kSite, NAN, FieldFromOptics(-5, 90, 0.5, 1920, 1080)).empty(),
          "the scope below the horizon: nothing");
    Check(PassesNearField(one, kNow, kSite, NAN, ScopeField{}).empty(), "no field: nothing");

    // Order: the one in the field now before the one that will cross.
    Aircraft other = Jet(kNow + 5.0); other.hex = "c0ffee"; other.callsign = "LATE1";   // overhead in 5 s
    std::vector<Aircraft> two{ other, Jet(kNow) };
    r = PassesNearField(two, kNow, kSite, NAN, zen);
    Check(r.size() == 2 && r[0].label == "TST123" && r[0].inFieldNow && r[1].label == "LATE1" && r[1].crossesField
          && Near(r[1].pass.tMinSec, 5.0, 0.1),
          "the one in the field now comes first, then the one crossing in 5 s",
          r.empty() ? "none" : r[0].label + " of " + std::to_string(r.size()));
}

static void TestRunSightings() {
    printf("\n7. What a recording keeps (204.3)\n");
    const std::vector<Aircraft> one{ Jet(kNow) };
    // Overhead at kNow + 10.7 s, between two looks a second apart.
    const std::vector<Aircraft> later{ Jet(kNow + 10.7) };
    const ScopeField zen = FieldFromOptics(90.0, 0.0, 0.5, 1920, 1080);
    auto s = RunSightings(later, kNow + 10.0, kSite, NAN, zen);
    Check(s.size() == 1 && s[0].inField && s[0].sepDeg < 0.02 && std::fabs(s[0].atUnix - (kNow + 10.7)) < 0.05,
          "a crossing 0.7 s after a look is caught at its closest, inside the frame",
          s.empty() ? "none" : D(s[0].sepDeg) + " at +" + D(s[0].atUnix - kNow));
    if (!s.empty())
        Check(s[0].label == "TST123" && s[0].type == "B738" && std::fabs(s[0].heightFt - 35000.0) < 1e-6
              && s[0].nowUnix == kNow + 10.0, "with its name, type, height and the look's time");
    s = RunSightings(later, kNow + 8.0, kSite, NAN, zen);
    Check(s.size() == 1 && !s[0].inField && s[0].sepDeg < 2.0, "2.7 s before: near, not yet in the frame",
          s.empty() ? "none" : D(s[0].sepDeg));
    s = RunSightings(later, kNow + 4.0, kSite, NAN, zen);
    Check(s.empty(), "6.7 s before, over 2 deg away: not kept");
    Check(RunSightings(one, kNow, kSite, NAN, FieldFromOptics(-3, 90, 0.5, 1920, 1080)).empty(),
          "the scope below the horizon: nothing");
}

static void TestWarner() {
    printf("\n8. The warning before a crossing (204.4)\n");
    using K = CrossingWarner::Kind;
    CrossingWarner w;
    const ScopeField zen = FieldFromOptics(90.0, 0.0, 0.5, 1920, 1080);
    const std::vector<Aircraft> one{ Jet(kNow + 12.0) };   // overhead at kNow + 12 s
    auto at = [&](double t) { return w.Tick(PassesNearField(one, kNow + t, kSite, NAN, zen), kNow + t); };
    auto s = at(0.0);
    Check(s.kind == K::First && s.cue && s.text == "Aircraft: TST123 B738 at 35,000 ft crosses the field in 12 s",
          "12 s out: the first warning, with the cue", s.text);
    s = at(1.0);
    Check(s.kind == K::Update && !s.cue && s.text.find("in 11 s") != std::string::npos,
          "a second later: the countdown, no cue", s.text);
    s = at(12.0);
    Check(s.kind == K::Now && s.text == "Aircraft: TST123 B738 at 35,000 ft in the field now", "at the pass: in the field now", s.text);
    s = at(12.05);
    Check(s.kind == K::None, "said once");
    s = at(20.0);
    Check(s.kind == K::Clear, "past and gone: cleared");
    s = at(21.0);
    Check(s.kind == K::None, "then quiet");

    // The same aircraft back on another pass inside a minute: not again.
    const std::vector<Aircraft> again{ Jet(kNow + 50.0) };
    s = w.Tick(PassesNearField(again, kNow + 40.0, kSite, NAN, zen), kNow + 40.0);
    Check(s.kind == K::None, "the same aircraft within a minute of its pass: not warned again");
    const std::vector<Aircraft> later{ Jet(kNow + 100.0) };
    s = w.Tick(PassesNearField(later, kNow + 90.0, kSite, NAN, zen), kNow + 90.0);
    Check(s.kind == K::First && s.cue, "over a minute later: warned again", s.text);
    CrossingWarner w2;
    s = w2.Tick({}, kNow);
    Check(s.kind == K::None, "nothing near, nothing warned of: quiet");
    // A near miss is never warned of.
    const auto at10 = AircraftSkyTrack(Jet(kNow), kNow, kSite, NAN)[10];
    const double c = std::cos(at10.altDeg * 3.14159265358979 / 180.0);
    const ScopeField off = FieldFromOptics(at10.altDeg, at10.azDeg + 0.30 / c, 0.5, 1920, 1080);
    s = w2.Tick(PassesNearField({ Jet(kNow) }, kNow, kSite, NAN, off), kNow);
    Check(s.kind == K::None, "a near miss, 0.3 deg off: no warning");
}

int main() {
    printf("Flight watch (phases 204.1 to 204.4)\n");
    TestPressure();
    TestSep();
    TestApproach();
    TestTrack();
    TestField();
    TestRunSightings();
    TestWarner();
    printf("\n%s\n", g_fail ? "FAILED" : "All flight watch checks passed");
    return g_fail ? 1 : 0;
}
