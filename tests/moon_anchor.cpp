// ============================================================
//  moon_anchor -- phase 212: the Moon map as an absolute reference
//
//  app/MoonAnchor.h on frames from the made-up Moon (MoonFixtures.h),
//  matching on the caller's thread:
//    1. one good answer is not trusted; two that agree are, and the
//       mount's error comes out right;
//    2. a held place off the middle moves the lock's aim by where it is,
//       walking there at the ramp, never in a jump;
//    3. a frame with nothing to match changes nothing;
//    4. the aim is zeroed when the lock lets go;
//    5. a measured footprint is the frame's rectangle, and says so in the
//       record, which reads back.
// ============================================================

#include "app/MoonAnchor.h"
#include "MoonFixtures.h"

#include <cstdio>

static int g_fail = 0;
static void Check(bool ok, const char* what) {
    printf("  [%s] %s\n", ok ? " ok " : "FAIL", what);
    if (!ok) ++g_fail;
}

int main() {
    printf("Moon anchor: the Moon map as an absolute reference (phase 212)\n");
    MakeMap();
    LunarObserver o;
    o.latDeg = 33.87; o.lonDeg = -112.14; o.elevM = 550.0; o.set = true;
    const double jd = 2461394.730556;
    const LunarView v = LunarViewAt(jd, o);
    const moonreg::SkyPlane p = moonreg::PlaneOf(v);
    std::mt19937 rng(9);
    const double plate = 0.203;

    raduk::app::MoonAnchor a;
    raduk::app::MoonAnchor::Config c;
    c.synchronous = true;
    a.SetConfig(c);
    a.SetAlbedo(AW, AH, g_map);

    // The frame is at (fE, fN); the mount says 5' east and 3' south of it.
    const double fE = -520.0, fN = 210.0, ang = 70.0;
    const auto f = Frame(v, fE, fN, ang, false, 0.0, rng);
    // A J2000 RA/Dec for "the mount says": the sky plane's point there.
    auto raDecAt = [&](double e, double n, double& ra, double& dec) {
        const LVec d = (p.c + p.east * (e / ARCSEC_PER_RAD) + p.north * (n / ARCSEC_PER_RAD)).Unit();
        VecToRaDec(d, ra, dec);
    };
    double mRa = 0, mDec = 0;
    raDecAt(fE + 300.0, fN - 180.0, mRa, mDec);

    printf("\n1. Trust takes two answers that agree\n");
    raduk::app::MoonAnchor::Solve s1, s2;
    a.Step(0.0, true);
    a.Offer(f.data(), 3840, 2160, 8, plate, jd, o, true, mRa, mDec, 0.0);
    Check(a.Poll(s1), "an answer comes back");
    printf("    first: %s score %.2f at (%.1f, %.1f)\"\n", s1.reg.ok ? "ok" : s1.reg.why.c_str(),
           s1.reg.score, s1.reg.eastArcsec, s1.reg.northArcsec);
    Check(s1.reg.ok && !s1.trusted && !a.HaveTrusted(), "one good answer is not trusted yet");
    Check(!a.Due(5.0) && a.Due(15.0), "the next is due after MoonAnchorEverySec");
    a.Offer(f.data(), 3840, 2160, 8, plate, jd, o, true, mRa, mDec, 15.0);
    Check(a.Poll(s2) && s2.trusted && a.HaveTrusted(), "a second that agrees is");
    printf("    mount error (%.1f, %.1f)\", expected (-300, +180)\n", s2.offEastAs, s2.offNorthAs);
    Check(std::fabs(s2.offEastAs + 300.0) < 3.0 && std::fabs(s2.offNorthAs - 180.0) < 3.0,
          "the mount's error comes out within 3\"");

    printf("\n2. A held place 40\" off the middle moves the aim, at the ramp\n");
    {
        // A place on the Moon 40" from the frame centre on the sky.
        double la = 0, lo = 0;
        moonreg::SkyBrightness(v, p, fE + 30.0, fN + 26.0, Albedo, nullptr, &la, &lo);
        a.SetHold(la, lo, "Test crater");
        double ex = 0, ey = 0;
        SkyToFrame(fE + 30.0, fN + 26.0, fE, fN, ang, false, plate, ex, ey);
        raduk::app::MoonAnchor::Solve s3;
        a.Offer(f.data(), 3840, 2160, 8, plate, jd, o, true, mRa, mDec, 30.0);
        Check(a.Poll(s3) && s3.trusted, "a trusted answer");
        printf("    %s\n", s3.holdNote.c_str());
        // The aim walks: 25 px/s.
        a.Step(30.0, true);
        const double zero = std::hypot(a.ShiftX(), a.ShiftY());
        a.Step(31.0, true);
        const double one = std::hypot(a.ShiftX(), a.ShiftY()) - zero;
        for (double t = 32.0; t < 60.0; t += 0.5) a.Step(t, true);
        printf("    after 1 s %.1f px; after 30 s (%.1f, %.1f), the place was at (%.1f, %.1f)\n",
               one, a.ShiftX(), a.ShiftY(), ex, ey);
        Check(std::fabs(one - 25.0) < 0.5, "it walks at 25 px/s, not a jump");
        Check(std::hypot(a.ShiftX() - ex, a.ShiftY() - ey) < 5.0, "and arrives where the place was");
        Check(!a.Moving(), "then stops");
    }

    printf("\n3. Nothing to match changes nothing\n");
    {
        std::vector<uint8_t> flat((size_t)3840 * 2160, 150);
        const double sx = a.ShiftX(), sy = a.ShiftY();
        raduk::app::MoonAnchor::Solve s4;
        a.Offer(flat.data(), 3840, 2160, 8, plate, jd, o, true, mRa, mDec, 60.0);
        Check(a.Poll(s4) && !s4.reg.ok && !s4.trusted, "refused, not trusted");
        a.Step(61.0, true);
        Check(a.ShiftX() == sx && a.ShiftY() == sy, "and the aim did not move");
    }

    printf("\n4. The lock lets go\n");
    a.Step(62.0, false);
    Check(a.ShiftX() == 0.0 && a.ShiftY() == 0.0, "the aim is zeroed");

    printf("\n5. A measured footprint\n");
    {
        LunarFootprint fp = FootprintAt(jd, o, mRa, mDec, FrameFov(3840, 2160, plate), plate);
        Check(fp.valid && !fp.measured, "from the mount: an estimate");
        const auto& r = s2.reg;
        MeasureFootprint(fp, o, r.eastArcsec, r.northArcsec, r.angleDeg, r.mirrored, r.score);
        Check(fp.measured && std::fabs(fp.centreEastArcmin * 60.0 - fE) < 3.0, "measured, centred where the frame is");
        Check(fp.edge.size() == (size_t)LUNAR_FOOTPRINT_POINTS, "the frame's rectangle, 24 points");
        const std::string lines = FootprintLines(fp);
        Check(lines.find("moon_pointing_source = image") != std::string::npos &&
              lines.find("moon_rotation = unknown") == std::string::npos, "the record says image, with the angle");
        LunarFootprint back;
        Check(ParseFootprintLines(lines, back) && back.measured &&
              std::fabs(back.frameAngleDeg - fp.frameAngleDeg) < 0.01, "and reads back");
    }

    printf("\n%s\n", g_fail ? "FAILED" : "PASS");
    return g_fail ? 1 : 0;
}
