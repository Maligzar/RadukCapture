// ============================================================
//  Which part of the Moon a frame was looking at (phase 162h)
//
//  src/sky/LunarFootprint.h turns the mount's pointing, the time and
//  the frame's size into a footprint fixed to the surface, writes it as
//  moon_* lines for the capture's companion file, and reads it back.
//  The Moon map lights a section yellow or green from it.
//
//  THE ONES THAT MATTER:
//
//   2. A frame pointed at a crater must say that crater. The pointing
//      here goes through the same LunarSpotAt the GoTo uses, so a sign
//      or frame error on either side shows as a miss.
//   5. The covered circle is what any camera angle sees, and no more,
//      so a section is "held" only when all of it is inside.
//   7. A whole-disc frame shows where it was but completes nothing, or
//      one low-resolution snap would turn the whole map green.
//   8. What is written reads back the same, because a map rebuilt later
//      from the files is only as good as this round trip.
// ============================================================

#include "sky/LunarFootprint.h"

#include <cmath>
#include <cstdio>
#include <string>

using namespace raduk::sky;

static int g_fail = 0;
static void Check(bool ok, const std::string& what, const std::string& detail = "") {
    printf("  [%s] %-66s %s\n", ok ? "PASS" : "FAIL", what.c_str(), detail.c_str());
    if (!ok) ++g_fail;
}
static std::string N(double v) { char b[32]; snprintf(b, sizeof(b), "%.4f", v); return b; }

static double SkyDistArcmin(double ra1, double dec1, double ra2, double dec2) {
    const LVec a = RaDecToVec(ra1, dec1), b = RaDecToVec(ra2, dec2);
    double c = a.Dot(b);
    if (c > 1.0) c = 1.0;
    return std::acos(c) * ARCSEC_PER_RAD / 60.0;
}

int main() {
    const double jd = 2461000.5;                 // 2025-11-20 00:00 UT
    LunarObserver site; site.latDeg = 40.0; site.lonDeg = -75.0; site.elevM = 100.0; site.set = true;
    const FieldOfView rig = FrameFov(3840, 2160, 0.203);   // 12.99' x 7.31'
    const LunarView v = LunarViewAt(jd, site);

    printf("\n1. Precession there and back\n");
    {
        const LVec a = RaDecToVec(5.5, 22.0);
        const LVec b = DateToJ2000(FootprintJ2000ToDate(a, v.jdTd), v.jdTd);
        Check((a - b).Len() < 1e-12, "J2000 to date and back is the same vector", N((a - b).Len() * ARCSEC_PER_RAD) + "\"");
    }

    printf("\n2. Pointed at a place, the footprint names that place\n");
    {
        const LunarFootprint c = FootprintAt(jd, site, v.raHours, v.decDeg, rig, 0.203);
        Check(c.valid && c.onDisc, "pointed at the disc centre, it is on the Moon");
        Check(std::fabs(c.centreLatDeg - v.subEarthLatDeg) < 0.05 && std::fabs(c.centreLonDeg - v.subEarthLonDeg) < 0.05,
              "and the place is the sub-Earth point, the libration",
              N(c.centreLatDeg) + "," + N(c.centreLonDeg) + " vs " + N(v.subEarthLatDeg) + "," + N(v.subEarthLonDeg));
        Check(std::fabs(c.centreEastArcmin) < 0.01 && std::fabs(c.centreNorthArcmin) < 0.01, "with no offset from the centre");

        struct { const char* name; double lat, lon; } spots[] = {
            {"Mare Crisium", 17.0, 59.1}, {"Tycho", -43.3, -11.4}, {"Plato", 51.6, -9.4}, {"Copernicus", 9.6, -20.1}};
        for (const auto& s : spots) {
            const LunarSpot p = LunarSpotAt(v, s.lat, s.lon);
            if (!p.visible) continue;
            const LunarFootprint f = FootprintAt(jd, site, p.raHours, p.decDeg, rig, 0.203);
            const bool ok = f.onDisc && std::fabs(f.centreLatDeg - s.lat) < 0.05 && std::fabs(f.centreLonDeg - s.lon) < 0.05;
            Check(ok, std::string("pointed at ") + s.name + ", it says " + s.name,
                  N(f.centreLatDeg) + "," + N(f.centreLonDeg));
            Check(std::fabs(f.centreEastArcmin - p.eastArcsec / 60.0) < 0.01 &&
                  std::fabs(f.centreNorthArcmin - p.northArcsec / 60.0) < 0.01,
                  std::string("  and the same offset on the sky as the GoTo uses"));
        }
        const LunarSpot cr = LunarSpotAt(v, 17.0, 59.1);
        const LunarFootprint fc = FootprintAt(jd, site, cr.raHours, cr.decDeg, rig, 0.203);
        Check(fc.centreEastArcmin < 0.0, "Crisium is WEST on the sky, east on the Moon", N(fc.centreEastArcmin));
    }

    printf("\n3. Off the Moon\n");
    {
        const LunarFootprint f = FootprintAt(jd, site, v.raHours, v.decDeg + 1.0, rig, 0.203);
        Check(f.valid && !f.onDisc, "a degree north of the Moon is not on it");
        Check(f.limbPoints == LUNAR_FOOTPRINT_POINTS, "every edge point is on the limb", std::to_string(f.limbPoints));
        const LunarSpot s = LunarSpotAt(v, f.centreLatDeg, f.centreLonDeg);
        Check(std::fabs(s.viewAltDeg) < 1.0, "and the place given is on the limb, toward the pointing", N(s.viewAltDeg));
        Check(s.northArcsec > 0.0, "the north limb", N(s.northArcsec / 60.0));
    }

    printf("\n4. The size of the footprint\n");
    {
        const LunarFootprint f = FootprintAt(jd, site, v.raHours, v.decDeg, rig, 0.203);
        Check(std::fabs(f.innerArcmin - 0.5 * rig.heightArcmin) < 1e-9, "the sure circle is half the short side", N(f.innerArcmin));
        Check(std::fabs(f.outerArcmin - 0.5 * std::hypot(rig.widthArcmin, rig.heightArcmin)) < 1e-9, "the most is half the diagonal", N(f.outerArcmin));
        Check(f.moonDiameterArcmin > 29.0 && f.moonDiameterArcmin < 34.2, "the disc is a Moon's size", N(f.moonDiameterArcmin));
        Check((int)f.edge.size() == LUNAR_FOOTPRINT_POINTS && f.limbPoints == 0, "24 edge points, all on the Moon");
        double worst = 0.0;
        for (const auto& e : f.edge) {
            const LunarSpot s = LunarSpotAt(v, e.first, e.second);
            const double d = SkyDistArcmin(s.raHours, s.decDeg, v.raHours, v.decDeg);
            worst = std::max(worst, std::fabs(d - f.innerArcmin));
        }
        Check(worst < 0.01, "each edge point is the sure radius from the pointing, on the sky", N(worst) + "'");
        Check(f.parallacticKnown, "with a site, the parallactic angle is known");
        Check(!FootprintAt(jd, LunarObserver{}, v.raHours, v.decDeg, rig, 0.203).parallacticKnown, "without one it is not");
        Check(!FootprintAt(jd, site, v.raHours, v.decDeg, FieldOfView{}, 0.0).valid, "no frame size, no footprint");
        const double k = LunarPhaseFraction(jd);
        const double expect = 50.0 * (1.0 - std::cos(2.0 * 3.14159265358979 * k));
        Check(std::fabs(f.illuminatedPct - expect) < 3.0, "the lit share agrees with the phase", N(f.illuminatedPct) + " vs " + N(expect));
        const double jdFull = 2460984.5, kF = LunarPhaseFraction(jdFull);   // 2025-11-05, full
        const LunarView vf = LunarViewAt(jdFull, site);
        const LunarFootprint ff = FootprintAt(jdFull, site, vf.raHours, vf.decDeg, rig, 0.203);
        Check(ff.illuminatedPct > 95.0 && std::fabs(ff.illuminatedPct - 50.0 * (1.0 - std::cos(2.0 * 3.14159265358979 * kF))) < 3.0,
              "at full Moon nearly all of it is lit", N(ff.illuminatedPct));
    }

    printf("\n5. Which sections a frame holds and touches\n");
    {
        const auto g = BuildMoonSections(5);
        int held = 0, heldRight = 0, touchedOnly = 0, far = 0;
        for (const auto& s : g) {
            if (std::hypot(s.aimX, s.aimY) > 0.6) continue;
            const LunarSpot p = LunarSpotAt(v, s.latDeg, s.lonDeg);
            if (!p.visible) continue;
            const LunarFootprint f = FootprintAt(jd, site, p.raHours, p.decDeg, rig, 0.203);
            ++held;
            if (FootprintHoldsSection(f, s)) ++heldRight;
            for (const auto& o : g) {
                if (o.id == s.id) continue;
                const double d = std::hypot(o.aimX - s.aimX, o.aimY - s.aimY);
                if (d > 0.8 && FootprintTouchesSection(f, o)) ++far;
                if (FootprintTouchesSection(f, o) && FootprintHoldsSection(f, o)) ++touchedOnly;
            }
        }
        Check(held > 10 && heldRight == held, "a frame on a section's aim holds that section",
              std::to_string(heldRight) + " of " + std::to_string(held));
        Check(far == 0, "and touches nothing across the disc", std::to_string(far));
        Check(touchedOnly == 0, "and holds none of its neighbours whole", std::to_string(touchedOnly));

        const auto g1 = BuildMoonSections(1);
        const LunarFootprint c = FootprintAt(jd, site, v.raHours, v.decDeg, rig, 0.203);
        int touch = 0, hold = 0;
        for (const auto& s : g1) { touch += FootprintTouchesSection(c, s); hold += FootprintHoldsSection(c, s); }
        Check(touch == 4 && hold == 0, "on a 4-quadrant map the centre touches all four and holds none",
              std::to_string(touch) + "/" + std::to_string(hold));
    }

    printf("\n6. A footprint on the map's disc\n");
    {
        double x = 0, y = 0;
        SelenographicToDisc(0.0, 90.0, x, y);
        Check(std::fabs(x - 1.0) < 1e-12 && std::fabs(y) < 1e-12, "lon +90 is the east edge");
        SelenographicToDisc(0.0, 120.0, x, y);
        Check(std::fabs(x - 1.0) < 1e-12, "past the mean limb, held to the edge");
        std::vector<std::pair<double, double>> sq = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
        Check(PointInPolygon(sq, 0.5, 0.5) && !PointInPolygon(sq, 1.5, 0.5), "inside is inside, outside is out");
    }

    printf("\n7. Fine enough to count\n");
    {
        LunarFootprint f = FootprintAt(jd, site, v.raHours, v.decDeg, rig, 0.203);
        Check(FootprintFineEnough(f, 5), "this rig's frame counts on a 5-a-side map");
        const LunarFootprint w = FootprintAt(jd, site, v.raHours, v.decDeg, FieldOfView{60.0, 40.0}, 3.0);
        Check(!FootprintFineEnough(w, 5), "a whole-disc frame does not");
        Check(FootprintFineEnough(w, 1), "except on a map of four quadrants");
    }

    printf("\n8. Written and read back\n");
    {
        const LunarSpot p = LunarSpotAt(v, -43.3, -11.4);
        LunarFootprint f = FootprintAt(jd, site, p.raHours, p.decDeg, rig, 0.203);
        f.section = "SW-B3\nbad"; f.aimLatDeg = -40.0; f.aimLonDeg = -12.0;
        const std::string t = FootprintLines(f);
        Check(t.find("moon_pointing_source = mount") != std::string::npos &&
              t.find("estimate") != std::string::npos, "it says where the pointing came from, and that it is an estimate");
        Check(t.find("moon_rotation = unknown") != std::string::npos, "and that the camera angle is not known");
        Check(t.find("moon_section = SW-B3bad") != std::string::npos, "a section id is kept to letters and digits");
        bool oneLine = true;
        size_t s = 0;
        while (s < t.size()) {
            const size_t e = t.find('\n', s);
            const std::string l = t.substr(s, e - s);
            if (l.rfind("moon_", 0) != 0 || l.find(" = ") == std::string::npos) oneLine = false;
            s = e + 1;
        }
        Check(oneLine, "every line is one moon_ key = value");

        LunarFootprint r;
        const std::string wrapped = "format = raduk-observation 1\ntarget = Moon\n" + t + "camera = x\n";
        Check(ParseFootprintLines(wrapped, r), "read back out of a whole observation record");
        Check(std::fabs(r.centreLatDeg - f.centreLatDeg) < 0.001 && std::fabs(r.centreLonDeg - f.centreLonDeg) < 0.001 &&
              r.edge.size() == f.edge.size() && std::fabs(r.jdUt - f.jdUt) < 1e-6 && r.onDisc == f.onDisc,
              "with the same place, ring and time");
        Check(std::fabs(r.innerArcmin - f.innerArcmin) < 0.001 && r.parallacticKnown && r.section == "SW-B3bad",
              "size, angle and section too");
        bool same = true;
        for (const auto& sec : BuildMoonSections(5))
            if (FootprintHoldsSection(r, sec) != FootprintHoldsSection(f, sec) ||
                FootprintTouchesSection(r, sec) != FootprintTouchesSection(f, sec)) same = false;
        Check(same, "and it lights the same sections as the original");

        LunarFootprint none;
        Check(!ParseFootprintLines("format = raduk-observation 1\ntarget = Jupiter\n", none), "a record with no footprint has none");
        Check(!ParseFootprintLines("moon_centre_lat_deg = 10\nmoon_centre_lon_deg = 5\n", none), "nor one without its marker");
        LunarFootprint bare;
        const bool readBare = ParseFootprintLines("moon_footprint = 1\nmoon_centre_lat_deg = 10\nmoon_centre_lon_deg = 5\n"
                                                  "moon_polygon = 1,2;nonsense;95,0\n", bare);
        Check(readBare && bare.edge.size() == (size_t)LUNAR_FOOTPRINT_POINTS,
              "a damaged ring is replaced by a small one round the centre", std::to_string(bare.edge.size()));
    }

    printf("\n%s\n", g_fail == 0 ? "ALL PASSED" : "FAILURES");
    return g_fail == 0 ? 0 : 1;
}
