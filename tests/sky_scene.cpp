// ============================================================
//  Phase 213.0: the Sky Map's wall view (src/sky/SkyScene.h,
//  src/sky/SkyGlyphs.h, src/sky/AircraftSky.h, src/net/LaunchFeed.h)
//
//    1. Glyphs: every part closed and inside its box; the nose points
//       along the heading on screen (east is right, north up).
//    2. An aircraft's look angles from the site on the WGS84 ellipsoid:
//       overhead is 90 deg; 10 km north at 10,000 ft is about 16.7 deg up
//       at azimuth 0; due east is azimuth 90; the horizon dips with range.
//    3. Contrails keep 90 s and forget an aircraft unheard for 60 s.
//    4. Launch Library 2's reply parses: nested names never stand in for
//       the launch's own, coordinates as numbers or strings, escapes
//       decoded, a throttled reply refused with its reason, a cut-short
//       one refused whole.
//    5. Vandenberg from Anthem is about 650 km WNW, so on the horizon;
//       Cape Canaveral is about 3,000 km E, so on the card only. The
//       countdown, LIFTOFF for 15 minutes, then gone; a finished launch
//       never shown as next.
//    6. The sky's colour follows the Sun: night darker than twilight,
//       twilight darker than day, the glow only in twilight.
//    7. The scene: one glyph per lit satellite, a dot per shadowed one,
//       a contrail segment per trail step, nav lights, labels with the
//       height; the legend and the card on the wall map only; the
//       redraw interval backs off while recording and when slow.
//    8. Cost: building a busy scene (40 aircraft with trails, 120
//       satellites, a launch, the car) is timed and must stay under 2 ms.
//
//  With --dump DIR W H [night|liftoff] it writes the scene for a sample
//  evening over the site to DIR/scene.tsv, for tools/sky_mockup.py
//  (docs/images/phase213). The aircraft, launch and satellites in it
//  are a sample; the stars, planets, Sun, Moon and the Roadster are where
//  the catalogue and JPL put them at that time.
// ============================================================

#include "sky/SkyScene.h"
#include "sky/AircraftSky.h"
#include "sky/SkyChart.h"
#include "sky/SkyObject.h"
#include "sky/PlanetGlobe.h"
#include "net/LaunchFeed.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

using namespace raduk;
using namespace raduk::sky;

static int g_fail = 0;
static void Check(bool ok, const std::string& what, const std::string& detail = "") {
    printf("  [%s] %-66s %s\n", ok ? "PASS" : "FAIL", what.c_str(), detail.c_str());
    if (!ok) g_fail++;
}
static bool Near(double a, double b, double tol) { return std::fabs(a - b) <= tol; }
static std::string D(double v) { char b[64]; snprintf(b, sizeof(b), "%.6g", v); return b; }

// Town-level only: the repository is public.
static const double kLat = 33.9, kLon = -112.1, kElev = 530.0;

static void TestGlyphs() {
    printf("\n1. Glyphs\n");
    using namespace raduk::sky::glyph;
    bool closed = true, inBox = true;
    for (Kind k : { Kind::Aircraft, Kind::Satellite, Kind::RocketBody, Kind::Rocket, Kind::Car })
        for (const auto& p : Parts(k)) {
            if (p.pts.size() < 3) closed = false;
            for (const auto& q : p.pts) if (std::fabs(q.x) > 1.01f || q.y < -1.01f || q.y > 1.45f) inBox = false;
        }
    Check(closed, "every part has at least three points");
    Check(inBox, "every point inside the unit box (a flame may trail below)");
    Check(Parts(Kind::Aircraft)[0].pts.size() == 20, "the aircraft is mirrored without doubling its axis points",
          std::to_string(Parts(Kind::Aircraft)[0].pts.size()));
    // The nose (0,-1) at heading 90 deg (east) lands to the right.
    const P2 nose = Place({ 0.0f, -1.0f }, 100.0f, 100.0f, 10.0f, 1.5707963f);
    Check(Near(nose.x, 110.0, 1e-3) && Near(nose.y, 100.0, 1e-3), "heading 90 deg puts the nose to the right",
          D(nose.x) + "," + D(nose.y));
    const P2 n0 = Place({ 0.0f, -1.0f }, 100.0f, 100.0f, 10.0f, 0.0f);
    Check(Near(n0.y, 90.0, 1e-3), "heading 0 puts the nose up");
    Check(Near(HeadingToward(0, 0, 0, 10), 3.14159, 1e-4), "moving down the screen is heading 180 deg");
    Check(Near(HeadingToward(0, 0, -5, 0), -1.5708, 1e-4), "moving left is heading -90 deg");
    Check(HeadingToward(3, 3, 3, 3, 0.5f) == 0.5f, "no movement keeps the fallback");
    bool hasStarman = false;
    for (const auto& p : Parts(Kind::Car)) if (p.role == Role::Accent) hasStarman = true;
    Check(hasStarman, "the car has a driver");
    bool flame = false, flameRb = false;
    for (const auto& p : Parts(Kind::Rocket)) if (p.role == Role::Flame) flame = true;
    for (const auto& p : Parts(Kind::RocketBody)) if (p.role == Role::Flame) flameRb = true;
    Check(flame && !flameRb, "only a launch has its flame lit");
}

static void TestAircraft() {
    printf("\n2. Aircraft look angles\n");
    const AirLook up = AircraftLookAt(kLat, kLon, kElev, kLat, kLon, kElev / 0.3048 + 10000.0);
    Check(Near(up.altDeg, 90.0, 0.01), "straight overhead is 90 deg", D(up.altDeg));
    Check(Near(up.rangeKm, 3.048, 0.002), "10,000 ft above is 3.048 km away", D(up.rangeKm));
    // 10 km north (0.0901 deg of latitude here), 10,000 ft above the site.
    const AirLook n = AircraftLookAt(kLat, kLon, kElev, kLat + 0.09015, kLon, kElev / 0.3048 + 10000.0);
    Check(Near(n.azDeg, 0.0, 0.1) || Near(n.azDeg, 360.0, 0.1), "due north is azimuth 0", D(n.azDeg));
    Check(Near(n.altDeg, 16.95, 0.25), "10 km out at 10,000 ft is about 17 deg up", D(n.altDeg));
    Check(Near(n.groundKm, 10.0, 0.05), "and 10 km along the ground", D(n.groundKm));
    const AirLook e = AircraftLookAt(kLat, kLon, kElev, kLat, kLon + 0.2, 35000.0);
    Check(Near(e.azDeg, 90.0, 0.2), "due east is azimuth 90", D(e.azDeg));
    const AirLook w = AircraftLookAt(kLat, kLon, kElev, kLat, kLon - 0.2, 35000.0);
    Check(Near(w.azDeg, 270.0, 0.2), "due west is azimuth 270", D(w.azDeg));
    // The Earth curves: at the site's height, 300 km away is below the horizon.
    const AirLook far = AircraftLookAt(kLat, kLon, kElev, kLat + 2.7, kLon, kElev / 0.3048);
    Check(far.altDeg < -1.0, "the curve: the site's height 300 km away is below the horizon", D(far.altDeg));
    // Flat-plane check against the closed form for a near aircraft.
    const AirLook s = AircraftLookAt(kLat, kLon, kElev, kLat - 0.0451, kLon, kElev / 0.3048 + 5000.0);
    const double flat = std::atan2(1524.0, 5000.0) * 180.0 / 3.14159265358979;
    Check(Near(s.altDeg, flat, 0.15) && Near(s.azDeg, 180.0, 0.1), "5 km south at 5,000 ft agrees with the flat sum",
          D(s.altDeg) + " vs " + D(flat));
    Check(FeetText(11234) == "11,200 ft" && FeetText(850) == "900 ft" && FeetText(NAN).empty(), "heights read like a tracker's");
}

static void TestTrails() {
    printf("\n3. Contrails\n");
    PlaneTrails t;
    for (int i = 0; i <= 120; ++i) t.Add("a1b2c3", i, 20.0 + i * 0.1, 100.0);
    const auto* d = t.Get("a1b2c3");
    Check(d && d->size() == 91, "90 s of one-second sightings are kept", d ? std::to_string(d->size()) : "none");
    t.Add("a1b2c3", 120, 50, 50);
    Check(t.Get("a1b2c3")->size() == 91, "the same time again is not added twice");
    t.Add("ffff01", 100, 10, 10);
    t.Prune(165);
    Check(t.Get("ffff01") == nullptr && t.Get("a1b2c3") != nullptr, "an aircraft unheard for over 60 s is forgotten");
    t.Prune(181);
    Check(t.Count() == 0, "and every one in time");
}

static const char* kLaunchJson = R"({"count":3,"next":null,"results":[
 {"id":"x2","name":"Falcon 9 Block 5 | Starlink Group 11-21","net":"2026-12-21T03:40:00Z",
  "status":{"id":1,"name":"Go for Launch","abbrev":"Go"},
  "launch_service_provider":{"id":121,"name":"SpaceX","type":{"name":"Commercial"}},
  "rocket":{"id":9,"configuration":{"id":164,"name":"Falcon 9","families":[{"name":"Falcon"}]}},
  "mission":{"id":7,"name":"Starlink Group 11-21","orbit":{"name":"Low Earth Orbit"}},
  "pad":{"id":16,"name":"Space Launch Complex 4E","latitude":34.632,"longitude":-120.611,
         "location":{"id":11,"name":"Vandenberg SFB, CA, USA","latitude":34.7,"longitude":-120.6}}},
 {"id":"x1","name":"Long March 6A | Yaogan 50-05","net":"2026-12-18T17:12:00Z",
  "status":{"abbrev":"Success"},"pad":{"name":"Launch Complex 9A","latitude":38.8583,"longitude":111.5802,
  "location":{"name":"Taiyuan Satellite Launch Center, People's Republic of China"}}},
 {"id":"x3","name":"Falcon 9 Block 5 | Caf\u00e9 \"One\"","net":"2026-12-22T11:00:00.000Z",
  "status":{"abbrev":"TBC"},"launch_service_provider":{"name":"SpaceX"},
  "pad":{"name":"Space Launch Complex 40","latitude":"28.5619","longitude":"-80.5774",
  "location":{"name":"Cape Canaveral SFS, FL, USA"}}}
]})";

static void TestLaunches() {
    printf("\n4. Launch Library 2\n");
    using namespace raduk::net;
    const LaunchReply r = ParseLaunches(kLaunchJson);
    Check(r.ok && r.launches.size() == 3, "three launches parse", r.why);
    if (r.launches.size() != 3) return;
    Check(r.launches[0].name.find("Long March") == 0, "sorted by time: the past one first");
    const Launch& v = r.launches[1];
    Check(v.rocket == "Falcon 9" && v.mission == "Starlink Group 11-21" && v.provider == "SpaceX",
          "the rocket, mission and provider are their own objects' names", v.rocket + "/" + v.mission);
    Check(v.padName == "Space Launch Complex 4E" && v.location == "Vandenberg SFB, CA, USA",
          "the pad's name, not its location's", v.padName);
    Check(Near(v.padLat, 34.632, 1e-6) && Near(v.padLon, -120.611, 1e-6), "the pad's coordinates, not its location's");
    Check(v.status == "Go", "the status abbreviation", v.status);
    const Launch& c = r.launches[2];
    Check(Near(c.padLat, 28.5619, 1e-6), "coordinates sent as strings still read");
    Check(c.name == "Falcon 9 Block 5 | Caf\xC3\xA9 \"One\"", "escapes decoded to UTF-8", c.name);
    double t = 0;
    Check(ParseIsoUtc("2026-12-21T03:40:00Z", t) && Near(t, 1797824400.0, 0.5), "an ISO UTC time to Unix seconds", D(t));
    Check(!ParseIsoUtc("2026-12-21T03:40:00", t), "a time with no zone is refused");
    const LaunchReply th = ParseLaunches(R"({"detail":"Request was throttled. Expected available in 1200 seconds."})");
    Check(!th.ok && th.why.find("throttled") != std::string::npos, "a throttled reply is refused with its reason", th.why);
    std::string cut = kLaunchJson; cut.resize(cut.size() / 2);
    const LaunchReply ct = ParseLaunches(cut);
    Check(!ct.ok && ct.launches.empty(), "a cut-short reply is refused whole");
    Check(!ParseLaunches("<html>").ok, "not JSON is refused");
}

static void TestLaunchView() {
    printf("\n5. Launches from here\n");
    using namespace raduk::net;
    const LaunchReply r = ParseLaunches(kLaunchJson);
    if (!r.ok || r.launches.size() != 3) { Check(false, "launches parsed"); return; }
    const Launch& vb = r.launches[1];
    const Launch& cc = r.launches[2];
    const PadView pv = PadFromSite(kLat, kLon, vb.padLat, vb.padLon);
    Check(Near(pv.distKm, 820.0, 60.0) && std::string(CompassPoint(pv.bearingDeg)) == "W",
          "Vandenberg is about 820 km W of this town-level site", D(pv.distKm) + " km " + D(pv.bearingDeg));
    const PadView pc = PadFromSite(kLat, kLon, cc.padLat, cc.padLon);
    Check(Near(pc.distKm, 3070.0, 100.0) && std::string(CompassPoint(pc.bearingDeg)) == "E",
          "Cape Canaveral about 3,000 km E", D(pc.distKm) + " km " + D(pc.bearingDeg));
    const double now = vb.netUnix - 3 * 3600 - 125;
    Check(NextLaunch(r.launches, now) == &vb, "the finished launch is never next");
    Check(OnHorizon(vb, now, kLat, kLon), "Vandenberg in three hours is on the horizon");
    Check(!OnHorizon(cc, now, kLat, kLon), "the Cape is not");
    Check(!OnHorizon(vb, vb.netUnix - 3 * 86400, kLat, kLon), "nor Vandenberg three days out");
    Check(OnHorizon(vb, vb.netUnix + 600, kLat, kLon), "10 min after liftoff it still is");
    Check(!OnHorizon(vb, vb.netUnix + 16 * 60, kLat, kLon), "16 min after, gone");
    Check(CountdownText(vb.netUnix, now) == "T-03:02:05", "the countdown", CountdownText(vb.netUnix, now));
    Check(CountdownText(vb.netUnix, vb.netUnix + 192) == "T+00:03:12", "after liftoff it counts up");
    Check(CountdownText(vb.netUnix, vb.netUnix - 2 * 86400 - 61) == "T-2d 00:01:01", "days are named");
    Check(CountdownText(vb.netUnix, vb.netUnix - 0.4) == "T-00:00:01", "T-0 only when due");
    Check(SeenFromHere(vb, kLat, kLon).find("watch low in the W") != std::string::npos, "the card says where to look",
          SeenFromHere(vb, kLat, kLon));
    Check(SeenFromHere(cc, kLat, kLon).find("too far") != std::string::npos, "or that it is too far");
    Check(std::string(CompassPoint(359.0)) == "N" && std::string(CompassPoint(292.5)) == "WNW", "the compass points");
    Check(LaunchPath() == "/2.3.0/launches/upcoming/?limit=10&mode=normal", "the request", LaunchPath());
}

static void TestSky() {
    printf("\n6. The sky's colour\n");
    using namespace raduk::sky::scene;
    auto lum = [](Rgba c) { return 0.299f * c.r + 0.587f * c.g + 0.114f * c.b; };
    const float night = lum(SkyFor(-30).rim), naut = lum(SkyFor(-9).rim), day = lum(SkyFor(20).rim);
    Check(night < naut && naut < day, "night darker than twilight, twilight than day", D(night) + " " + D(naut) + " " + D(day));
    Check(lum(SkyFor(-30).zenith) < lum(SkyFor(-30).rim), "the zenith darker than the horizon");
    Check(Near(lum(SkyFor(-17.99).rim), lum(SkyFor(-18.01).rim), 0.002), "no step at -18 deg");
    Check(SunGlow(-25) == 0.0f && SunGlow(20) == 0.0f && SunGlow(-3) > 0.4f, "the glow only in twilight");
}

// A sample: n lit satellites, some shadowed, planes with trails.
static void Sample(int planes, int sats, scene::Frame& f, std::vector<scene::PlaneMark>& P,
                   std::vector<scene::SatView>& S) {
    for (int i = 0; i < planes; ++i) {
        scene::PlaneMark p;
        p.label = "SWA" + std::to_string(1000 + i);
        p.x = f.cx + (float)(i % 7) * 20; p.y = f.cy + (float)(i / 7) * 20; p.heading = 0.3f * i; p.altFt = 9000 + 500 * i;
        for (int k = 0; k < 30; ++k) p.trail.push_back({ p.x - k * 2.0f, p.y + k * 1.0f });
        std::reverse(p.trail.begin(), p.trail.end());
        P.push_back(p);
    }
    for (int i = 0; i < sats; ++i) {
        scene::SatView s; s.name = "SAT " + std::to_string(i);
        s.x = f.cx - 100 + i; s.y = f.cy - 50; s.nx = s.x + 5; s.ny = s.y + 2;
        s.lit = i % 3 != 0; s.rocket = i % 10 == 0; s.iss = i == 1;
        S.push_back(s);
    }
}

static void TestScene() {
    printf("\n7. The scene\n");
    using namespace raduk::sky::scene;
    Frame f; f.w = 1200; f.h = 1000; f.cx = 600; f.cy = 500; f.R = 480; f.fontPx = 22; f.statusH = 40;
    f.sunAltDeg = -8; f.sunX = 100; f.sunY = 700; f.showcase = true;
    std::vector<PlaneMark> P; std::vector<SatView> S;
    Sample(2, 9, f, P, S);
    P[1].nearScope = true;
    CarMark car; car.has = true; car.x = 400; car.y = 600; car.distAu = 0.961;
    LaunchMark lm; lm.x = 130; lm.y = 470; lm.heading = 1.57f; lm.where = "Vandenberg"; lm.countdown = "T-01:00:00";
    LaunchCard card; card.has = true; card.countdown = "T-01:00:00"; card.name = "Falcon 9 | Starlink"; card.sub = "SpaceX"; card.seen = "820 km W";
    Counts n; n.planes = 2; n.sats = 9; n.satsLit = 6; n.flightsOn = true; n.flightCredit = "adsb.fi";
    Scene sc;
    BuildUnder(f, sc);
    BuildOver(f, P, S, car, { lm }, card, n, sc);
    int glyphs = 0, dots = 0, trailSeg = 0, panels = 0, radial = 0, nav = 0;
    for (const auto& i : sc.under) if (i.type == Item::Type::Radial) ++radial;
    for (const auto& i : sc.over) {
        if (i.type == Item::Type::Glyph) ++glyphs;
        if (i.type == Item::Type::Panel) ++panels;
        if (i.type == Item::Type::Circle && i.fill && i.r < 2.0f * 22 / 14.0f + 0.01f && i.c.r < 0.5f && i.c.g < 0.5f) ++dots;
        if (i.type == Item::Type::Line && !i.dashed) ++trailSeg;
        if (i.type == Item::Type::Circle && i.fill && (i.c.r > 0.9f || i.c.g > 0.9f) && i.c.b < 0.5f && i.r < 3.0f) ++nav;
    }
    // 6 lit (incl. 1 rocket body) + 1 launch + 1 car + 2 planes, + 4 legend + 1 card rocket.
    Check(glyphs == 6 + 1 + 1 + 2 + 4 + 1, "one glyph per lit satellite, launch, car, aircraft, legend row, card", std::to_string(glyphs));
    Check(dots == 3, "a dot per shadowed satellite", std::to_string(dots));
    Check(trailSeg == 2 * 29, "a contrail segment per trail step", std::to_string(trailSeg));
    Check(nav == 4, "red and green wing lights on each aircraft", std::to_string(nav));
    Check(radial == 2, "the sky and the Sun's glow at dusk", std::to_string(radial));
    Check(panels == 2, "the wall map's legend and launch card", std::to_string(panels));
    bool issLabel = false, near = false, height = false, car_ = false, credit = false;
    for (const auto& l : sc.labels) {
        if (l.text == "ISS" && l.priority == 1) issLabel = true;
        if (l.text.find("NEAR SCOPE") == 0 && l.priority == 0) near = true;
        if (l.text == "SWA1000  9,000 ft") height = true;
        if (l.text.find("Tesla Roadster  0.96 AU") == 0) car_ = true;
    }
    for (const auto& i : sc.over) if (i.type == Item::Type::Text && i.text == "Aircraft data: adsb.fi") credit = true;
    Check(issLabel, "the ISS is named first among satellites");
    Check(near, "an aircraft near the scope says so, above all else");
    Check(height, "an aircraft's label carries its height");
    Check(car_, "the Roadster's label carries its distance");
    Check(credit, "adsb.fi is credited by name, as their terms ask");
    {
        Scene t; TelescopeMark sc0; sc0.has = true; sc0.pointing = true; sc0.tx = f.cx + 300; sc0.ty = f.cy; sc0.altDeg = 30;
        BuildOver(f, {}, {}, CarMark(), {}, LaunchCard(), n, t, sc0);
        int tel = 0, beam = 0; float stretch = 0, heading = 0;
        for (const auto& i : t.over) {
            if (i.type == Item::Type::Glyph && i.kind == glyph::Kind::Telescope) { ++tel; stretch = i.stretch; heading = i.heading; }
            if (i.type == Item::Type::Line && i.dashed && Near(i.x, f.cx, 0.01) && Near(i.x2, f.cx + 300, 0.01)) ++beam;
        }
        Check(tel == 1 && beam == 1, "the telescope at the centre, a beam to where it points");
        Check(Near(heading, 1.5708, 1e-3) && Near(stretch, std::cos(30 * 3.14159265 / 180), 1e-3),
              "pointing east at 30 deg: turned east, shortened to cos 30", D(heading) + " " + D(stretch));
        Scene z; Frame fz = f; fz.allSky = false;
        BuildOver(fz, {}, {}, CarMark(), {}, LaunchCard(), n, z, sc0);
        bool any = false; for (const auto& i : z.over) if (i.type == Item::Type::Glyph && i.kind == glyph::Kind::Telescope) any = true;
        Check(!any, "zoomed in, no telescope: the centre is no longer the observer");
    }
    Scene plain; f.showcase = false;
    BuildOver(f, P, S, car, { lm }, card, n, plain);
    int pp = 0; for (const auto& i : plain.over) if (i.type == Item::Type::Panel) ++pp;
    Check(pp == 0, "the drive map has no legend or card");
    f.showcase = true;
    Scene night; f.sunAltDeg = -30;
    BuildUnder(f, night);
    int rn = 0; for (const auto& i : night.under) if (i.type == Item::Type::Radial) ++rn;
    Check(rn == 1, "no glow in full night");
    Scene zoom; f.allSky = false; BuildUnder(f, zoom);
    Check(zoom.under.empty(), "zoomed in: the map's own grid, no bezel");
    {
        float gx, gy, gR;
        DomeGeometry(1920, 1080, 24.5f, gx, gy, gR);
        Check(gy + gR <= 1080 - FooterH(24.5f) - 19.0f, "the dome ends above the status lines", D(gy + gR));
        // Two planets whose labels would sit on each other: the second moves.
        std::vector<Label> L = { { "Saturn", 500, 500, {}, 0 }, { "Neptune", 505, 502, {}, 0 },
                                 { "SAT 1", 505, 504, {}, 3 }, { "far", 900, 100, {}, 3 } };
        const auto pl = PlaceLabels(L, 20, 1920, 1080, { { 0, 1040, 1920, 1080 } });
        bool clear = pl.size() >= 3;
        for (size_t i = 0; i < pl.size(); ++i)
            for (size_t j = i + 1; j < pl.size(); ++j)
                if (Overlap(LabelBox(L[pl[i].idx].text, pl[i].x, pl[i].y, 20), LabelBox(L[pl[j].idx].text, pl[j].x, pl[j].y, 20)))
                    clear = false;
        Check(clear, "crowded labels are moved apart, none overlapping", std::to_string(pl.size()) + " placed");
        bool nepMoved = false;
        for (const auto& p : pl) if (L[p.idx].text == "Neptune") nepMoved = p.moved;
        Check(nepMoved, "the second planet's label moved to a clear spot");
        const auto foot = PlaceLabels({ { "low", 100, 1050, {}, 3 } }, 20, 1920, 1080, { { 0, 1040, 1920, 1080 } });
        Check(foot.size() == 1 && foot[0].y + 21 <= 1040, "a label is never put on the status lines");
    }
    Check(RedrawIntervalMs(false, 5) == 1000 && RedrawIntervalMs(true, 5) == 2000 && RedrawIntervalMs(true, 40) == 4000,
          "redraw: 1 s, 2 s recording, doubled when a draw is slow");
}

static void TestGlobes() {
    printf("\n9. Globes\n");
    using namespace raduk::sky::globe;
    auto lum = [](const Sprite& s, float dx, float dy) {
        const int x = (int)(s.ox + dx), y = (int)(s.oy + dy);
        const uint8_t* p = &s.bgra[((size_t)y * s.w + x) * 4];
        return 0.299 * p[2] + 0.587 * p[1] + 0.114 * p[0];
    };
    const float r = 20;
    const Sprite v = Render(Body::Venus, r, 140, 1.0f, 0.0f);
    Check(lum(v, 0.8f * r, 0) > 4 * lum(v, -0.6f * r, 0) + 10, "a crescent Venus lit from the right is dark on the left",
          D(lum(v, 0.8f * r, 0)) + " vs " + D(lum(v, -0.6f * r, 0)));
    const Sprite full = Render(Body::Moon, r, 0, 1.0f, 0.0f);
    Check(Near(lum(full, 0.7f * r, 0.2f * r), lum(full, -0.7f * r, 0.2f * r), 60) && lum(full, 0, -0.1f * r) > 80,
          "the full Moon is lit across its face");
    const Sprite nm = Render(Body::Moon, r, 179, 1.0f, 0.0f);
    Check(lum(nm, 0, 0) < 15, "the new Moon is dark", D(lum(nm, 0, 0)));
    // Saturn as JPL sees it on 2026-12-20: RA 00h 31m 58.1s, Dec +0 43' 17", sub-observer
    // latitude -7.56 deg (Horizons, quantity 14). The IAU pole gives the same ring tilt.
    const double satRa = (31 + 58.08 / 60.0) / 60.0, satDec = 43.28 / 60.0;
    double spr = 0, spd = 0;
    PoleRaDec(Body::Saturn, 2461394.5, spr, spd);
    const double B = SubObserverLatDeg(satRa, satDec, spr, spd);
    // Horizons gives the planetodetic latitude; the rings lie at the
    // planetocentric one: tan(c) = tan(d) (1 - f)^2.
    const double Bjpl = std::atan(std::tan(-7.55959 * 0.0174533) * (1 - 0.098) * (1 - 0.098)) / 0.0174533;
    Check(Near(B, Bjpl, 0.1), "Saturn's ring tilt from the IAU pole matches JPL's (-6.16 deg)", D(B) + " vs " + D(Bjpl));
    SkyFrame nu;   // north up, east right
    const Axes sax = PlanetAxes(Body::Saturn, 2461394.5, satRa, satDec, nu);
    Check(Near(std::asin(sax.pole.z) * 57.29578, B, 0.01) && sax.pole.y < 0, "the pole points up the map, tipped away from us");
    const Sprite sat = Render(Body::Saturn, r, 5, 1.0f, 0.0f, sax);
    // Along the rings' long axis, square to the pole on the screen.
    const float pl = std::hypot(sax.pole.x, sax.pole.y), mx = -sax.pole.y / pl, my = sax.pole.x / pl;
    Check(sat.w >= (int)(2 * 2.27f * r) && lum(sat, 1.75f * r * mx, 1.75f * r * my) > 40, "Saturn has its rings, lit beside the ball",
          std::to_string(sat.w) + " px, " + D(lum(sat, 1.75f * r * mx, 1.75f * r * my)));
    Check(lum(sat, 1.985f * r * mx, 1.985f * r * my) < lum(sat, 1.75f * r * mx, 1.75f * r * my),
          "with Cassini's division darker than the B ring");
    // Edge-on rings: a line, nothing above or below it.
    Axes edge; edge.pole = { 0.0f, -1.0f, 0.0f };
    const Sprite se = Render(Body::Saturn, r, 5, 1.0f, 0.0f, edge);
    Check(lum(se, 1.75f * r, 0.0f) > 20 && lum(se, 1.75f * r, 0.3f * r) < 5, "edge-on rings are a thin line",
          D(lum(se, 1.75f * r, 0.0f)) + " / " + D(lum(se, 1.75f * r, 0.3f * r)));
    // Open by 6.2 deg the rings reach sin(6.2) x 2.27 = 0.25 radii either side of their long axis.
    {
        const float pl2 = std::hypot(sax.pole.x, sax.pole.y), ux = sax.pole.x / pl2, uy = sax.pole.y / pl2;
        const float tx = -uy, ty = ux;   // the long axis
        Check(lum(sat, (1.5f * tx + 0.15f * ux) * r, (1.5f * ty + 0.15f * uy) * r) > 15 &&
              lum(sat, (1.5f * tx + 0.30f * ux) * r, (1.5f * ty + 0.30f * uy) * r) < 5,
              "the rings open by their true tilt, no wider");
    }
    const Sprite ju = Render(Body::Jupiter, r, 5, 1.0f, 0.0f, nu.ny < 0 ? PlanetAxes(Body::Jupiter, 2461394.5, 9.0, 17.0, nu) : Axes());
    bool banded = false;
    for (int y = -15; y < 15; ++y) if (std::fabs(lum(ju, 0, (float)y) - lum(ju, 0, (float)y + 2)) > 12) banded = true;
    Check(banded, "Jupiter has belts");
    // The Moon's maria where they are: Crisium (17 N, 59 E) is dark, the
    // highlands south of Tycho (43 S, 11 W) bright, for a full Moon seen
    // face-on, north up, lunar east to the right.
    Axes mf; mf.pole = { 0, -1, 0 }; mf.meridian = { 0, 0, 1 }; mf.east = { 1, 0, 0 }; mf.hasMeridian = true;
    const Sprite mm = Render(Body::Moon, 40, 0, 1.0f, 0.0f, mf);
    const float cx = (float)(std::cos(17 * 0.01745) * std::sin(59 * 0.01745)), cy = (float)-std::sin(17 * 0.01745);
    const float hx = (float)(std::cos(43 * 0.01745) * std::sin(-11 * 0.01745)), hy = (float)-std::sin(-43 * 0.01745);
    Check(lum(mm, cx * 40, cy * 40) < lum(mm, hx * 40, hy * 40) - 40, "Mare Crisium is dark, the southern highlands bright",
          D(lum(mm, cx * 40, cy * 40)) + " vs " + D(lum(mm, hx * 40, hy * 40)));
    // Premultiplied: no channel above alpha.
    bool pm = true;
    for (size_t i = 0; i + 3 < sat.bgra.size(); i += 4)
        if (sat.bgra[i] > sat.bgra[i + 3] + 1 || sat.bgra[i + 1] > sat.bgra[i + 3] + 1 || sat.bgra[i + 2] > sat.bgra[i + 3] + 1) pm = false;
    Check(pm, "pixels are premultiplied, as Direct2D takes them");
    const Axes a0;
    Check(!(MakeKey(Body::Mars, 12.2f, 9.2, 0.10f, a0, false) < MakeKey(Body::Mars, 11.8f, 10.1, 0.12f, a0, false)) &&
          !(MakeKey(Body::Mars, 11.8f, 10.1, 0.12f, a0, false) < MakeKey(Body::Mars, 12.2f, 9.2, 0.10f, a0, false)),
          "small changes in size, phase and light share one cached picture");
    Check(MakeKey(Body::Mars, 12, 9, 0.1f, a0, false) < MakeKey(Body::Mars, 12, 9, 0.1f, a0, true) ||
          MakeKey(Body::Mars, 12, 9, 0.1f, a0, true) < MakeKey(Body::Mars, 12, 9, 0.1f, a0, false), "night vision is its own picture");
    {
        const Key kk = MakeKey(Body::Saturn, 20, 5, 0.0f, sax, false);
        const Axes back = AxesFromKey(kk, sax);
        Check(Near(back.pole.z, sax.pole.z, 0.005) && Near(back.pole.y, sax.pole.y, 0.04),
              "a cached picture is drawn from its key's axes, within a step of the exact ones");
    }
    const auto t0 = std::chrono::steady_clock::now();
    const float k = 30.0f / 14.0f;
    for (Body b : { Body::Mercury, Body::Venus, Body::Mars, Body::Jupiter, Body::Saturn, Body::Uranus, Body::Neptune,
                    Body::Moon, Body::Sun })
        (void)Render(b, BaseRadius(b) * k, 30, 0.6f, 0.8f);
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    Check(ms < 60.0, "a whole set at 4K renders in a few ms, once", D(ms) + " ms");
}

static void TestCost() {
    printf("\n8. Cost\n");
    using namespace raduk::sky::scene;
    Frame f; f.w = 3840; f.h = 2160; f.cx = 1920; f.cy = 1080; f.R = 1060; f.fontPx = 30; f.statusH = 60;
    f.showcase = true; f.sunAltDeg = -10;
    std::vector<PlaneMark> P; std::vector<SatView> S;
    Sample(40, 120, f, P, S);
    CarMark car; car.has = true;
    LaunchCard card; card.has = true;
    Counts n;
    const int reps = 200;
    size_t items = 0;
    const auto t0 = std::chrono::steady_clock::now();
    for (int r = 0; r < reps; ++r) {
        Scene sc;
        BuildUnder(f, sc);
        BuildOver(f, P, S, car, {}, card, n, sc);
        items = sc.under.size() + sc.over.size();
    }
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / reps;
    // The gate runs this suite under AddressSanitizer, which slows it about tenfold
    // (0.2 ms plain, 2.9 ms on the CI runner). The budget that matters is the
    // 25 ms draw that doubles the redraw interval, so 10 ms still leaves room.
    Check(ms < 10.0, "a busy 4K scene builds in under 10 ms (under ASan too)", D(ms) + " ms, " + std::to_string(items) + " items");
}

// ── The mock-up dump ─────────────────────────────────────────

static FILE* g_out = nullptr;
static void RgbaOut(const scene::Rgba& c) { fprintf(g_out, "\t%.3f,%.3f,%.3f,%.3f", c.r, c.g, c.b, c.a); }

static void DumpItems(const std::vector<scene::Item>& v) {
    using namespace raduk::sky::scene;
    for (const auto& i : v) {
        switch (i.type) {
        case Item::Type::Radial:
            fprintf(g_out, "radial\t%.2f\t%.2f\t%.2f\t%d", i.x, i.y, i.r, i.clipToSky ? 1 : 0);
            for (const auto& s : i.stops) { fprintf(g_out, "\t%.3f", s.pos); RgbaOut(s.c); }
            fprintf(g_out, "\n");
            break;
        case Item::Type::Circle:
            fprintf(g_out, "circle\t%.2f\t%.2f\t%.2f\t%d\t%.2f\t%d", i.x, i.y, i.r, i.fill ? 1 : 0, i.w, i.dashed ? 1 : 0);
            RgbaOut(i.c); fprintf(g_out, "\n");
            break;
        case Item::Type::Line:
            fprintf(g_out, "line\t%.2f\t%.2f\t%.2f\t%.2f\t%.2f\t%d", i.x, i.y, i.x2, i.y2, i.w, i.dashed ? 1 : 0);
            RgbaOut(i.c); fprintf(g_out, "\n");
            break;
        case Item::Type::Panel:
            fprintf(g_out, "panel\t%.2f\t%.2f\t%.2f\t%.2f\t%.2f", i.x, i.y, i.x2, i.y2, i.r);
            RgbaOut(i.c); RgbaOut(i.body); fprintf(g_out, "\n");
            break;
        case Item::Type::Text:
            fprintf(g_out, "text\t%.2f\t%.2f\t%s\t%d", i.x, i.y, FontName(i.font), i.align);
            RgbaOut(i.c); fprintf(g_out, "\t%s\n", i.text.c_str());
            break;
        case Item::Type::Glyph:
            for (const auto& p : glyph::Parts(i.kind)) {
                const Rgba& c = p.role == glyph::Role::Body ? i.body : p.role == glyph::Role::Panel ? i.panel
                              : p.role == glyph::Role::Dark ? i.dark : p.role == glyph::Role::Accent ? i.accent : i.flame;
                if (c.a <= 0.0f) continue;
                fprintf(g_out, "poly\t%.2f", i.w);
                RgbaOut(c); RgbaOut(i.outline);
                fprintf(g_out, "\t");
                const auto pts = glyph::Placed(p, i.x, i.y, i.scale, i.heading, i.stretch);
                for (size_t k = 0; k < pts.size(); ++k) fprintf(g_out, "%s%.2f,%.2f", k ? ";" : "", pts[k].x, pts[k].y);
                fprintf(g_out, "\n");
            }
            break;
        }
    }
}

static std::string g_dir;
static int g_sprites = 0;
static void DumpSprite(const globe::Sprite& sp, float x, float y) {
    const std::string name = "sprite" + std::to_string(g_sprites++) + ".bgra";
    FILE* f = fopen((g_dir + "/" + name).c_str(), "wb");
    if (!f) return;
    fwrite(sp.bgra.data(), 1, sp.bgra.size(), f);
    fclose(f);
    fprintf(g_out, "sprite\t%.2f\t%.2f\t%.2f\t%.2f\t%d\t%d\t%s\n", x, y, sp.ox, sp.oy, sp.w, sp.h, name.c_str());
}

static double LstHours(double jd, double lonDeg) {
    const double T = (jd - 2451545.0) / 36525.0;
    double g = 280.46061837 + 360.98564736629 * (jd - 2451545.0) + 0.000387933 * T * T;
    g = std::fmod(g + lonDeg, 360.0); if (g < 0) g += 360.0;
    return g / 15.0;
}
static void AltAz(double raH, double decDeg, double lst, double& alt, double& az) {
    const double k = 3.14159265358979323846 / 180.0;
    const double ha = (lst - raH) * 15.0 * k, d = decDeg * k, l = kLat * k;
    const double sa = std::sin(l) * std::sin(d) + std::cos(l) * std::cos(d) * std::cos(ha);
    alt = std::asin(sa) / k;
    double ca = (std::sin(d) - std::sin(l) * sa) / (std::cos(l) * std::cos(alt * k));
    ca = std::max(-1.0, std::min(1.0, ca));
    az = std::acos(ca) / k;
    if (std::sin(ha) > 0) az = 360.0 - az;
}

// The sky's north and east on the map at a body, by the map's projection.
static globe::SkyFrame FrameAt(double raH, double decDeg, double lst, const scene::Frame& f) {
    double a0, z0, an, zn, ae, ze;
    AltAz(raH, decDeg, lst, a0, z0);
    AltAz(raH, std::min(89.9, decDeg + 0.2), lst, an, zn);
    AltAz(raH + 0.2 / 15.0 / std::max(0.05, std::cos(decDeg * 0.0174533)), decDeg, lst, ae, ze);
    float x0, y0, xn, yn, xe, ye;
    AllSkyToXY(a0, z0, f.cx, f.cy, f.R, x0, y0);
    AllSkyToXY(an, zn, f.cx, f.cy, f.R, xn, yn);
    AllSkyToXY(ae, ze, f.cx, f.cy, f.R, xe, ye);
    globe::SkyFrame fr;
    const float ln = std::hypot(xn - x0, yn - y0), le = std::hypot(xe - x0, ye - y0);
    if (ln > 1e-4f) { fr.nx = (xn - x0) / ln; fr.ny = (yn - y0) / ln; }
    if (le > 1e-4f) { fr.ex = (xe - x0) / le; fr.ey = (ye - y0) / le; }
    return fr;
}

static int Dump(const char* dir, int W, int H, const std::string& mode) {
    using namespace raduk::sky::scene;
    const std::string path = std::string(dir) + "/scene.tsv";
    g_dir = dir; g_sprites = 0;
    g_out = fopen(path.c_str(), "w");
    if (!g_out) { printf("cannot write %s\n", path.c_str()); return 2; }
    const bool night = mode == "night" || mode == "liftoff";
    // 2026-12-21 00:50 UT (5:50 PM in Arizona): nautical twilight. Night: 03:40 UT.
    const double jd = night ? 2461395.6528 : 2461395.5347;
    const double nowUnix = (jd - 2440587.5) * 86400.0;
    const double lst = LstHours(jd, kLon);
    const float capH = 0;   // the dump is the area under the caption
    Frame f; f.w = (float)W; f.h = (float)H - capH;
    f.fontPx = std::max(12.0f, std::min(30.0f, (float)H / 44.0f));
    DomeGeometry(f.w, f.h, f.fontPx, f.cx, f.cy, f.R);
    f.statusH = 2 * (f.fontPx * 0.8f + 6.0f);
    f.showcase = true;
    fprintf(g_out, "frame\t%d\t%d\t%.2f\t%.2f\t%.2f\t%.2f\t%d\n", W, H, f.cx, f.cy, f.R, f.fontPx, night ? 1 : 0);
    auto xy = [&](double alt, double az, float& x, float& y) { AllSkyToXY(alt, az, f.cx, f.cy, f.R, x, y); };

    SkyObjectCatalog cat;
    cat.UpdatePlanets(jd);
    double sunAlt = -90, sunAz = 0;
    for (const auto& o : cat.Objects()) if (o.type == "Sun") AltAz(o.ra, o.dec, lst, sunAlt, sunAz);
    f.sunAltDeg = sunAlt;
    xy(std::max(0.0, sunAlt), sunAz, f.sunX, f.sunY);

    // --dump DIR W H globes: tonight's globes, large, turned as the map turns them.
    if (mode == "globes") {
        const char* names[] = { "Moon", "Venus", "Mars", "Jupiter", "Saturn" };
        float x = f.w * 0.11f;
        for (const char* nm : names) {
            for (const auto& o : cat.Objects()) {
                if (o.name != nm) continue;
                globe::Body gb; globe::BodyFromName(nm, gb);
                double alt, az; AltAz(o.ra, o.dec, lst, alt, az);
                const globe::SkyFrame fr = FrameAt(o.ra, o.dec, lst, f);
                globe::Axes ax; double ph = 0;
                if (o.type == "Moon") {
                    const LunarView lv = LunarViewAt(jd, LunarObserver{ kLat, kLon, kElev, true });
                    ax = globe::MoonAxes({ lv.axisX.x, lv.axisX.y, lv.axisX.z }, { lv.axisY.x, lv.axisY.y, lv.axisY.z },
                                         { lv.axisZ.x, lv.axisZ.y, lv.axisZ.z }, o.ra, o.dec, fr);
                    ph = std::acos(-std::cos(2.0 * 3.14159265358979 * o.magnitude)) * 180.0 / 3.14159265358979;
                } else {
                    ax = globe::PlanetAxes(gb, jd, o.ra, o.dec, fr);
                    const PlanetPhase pp = PlanetPhaseAt(nm, jd); ph = pp.valid ? pp.phaseAngleDeg : 0.0;
                }
                float px, py, sx2, sy2; AllSkyToXY(alt, az, f.cx, f.cy, f.R, px, py);
                AllSkyToXY(sunAlt, sunAz, f.cx, f.cy, f.R, sx2, sy2);
                const float gr = f.h * (gb == globe::Body::Saturn ? 0.13f : gb == globe::Body::Moon ? 0.20f : 0.16f);
                DumpSprite(globe::Render(gb, gr, ph, sx2 - px, sy2 - py, ax), x, f.h * 0.48f);
                char lab[96];
                std::snprintf(lab, sizeof(lab), "%s  phase %.0f\xC2\xB0  tilt %+.1f\xC2\xB0", nm, ph, std::asin(ax.pole.z) * 57.29578);
                fprintf(g_out, "text\t%.2f\t%.2f\tlabel\t1\t0.886,0.886,0.875,1.000\t%s\n", x, f.h * 0.82f, lab);
                x += gb == globe::Body::Saturn ? f.w * 0.26f : f.w * 0.19f;
            }
        }
        fclose(g_out);
        printf("wrote %s (globes)\n", path.c_str());
        return 0;
    }

    Scene sc;
    BuildUnder(f, sc);
    DumpItems(sc.under);

    // The stars, deep-sky objects, Moon and planets, sized and coloured as
    // gui/SkyMapWindow.h draws them.
    std::vector<Label> planetLabels;
    std::vector<Box> keepOut;
    keepOut.push_back({ 0.0f, f.h - FooterH(f.fontPx), f.w, f.h });
    static const struct { const char* n; uint32_t c; float sz; } kPl[] = {
        {"Mercury", 0xA0A0B0, 5}, {"Venus", 0xFFFFCC, 8}, {"Mars", 0xFF6633, 7}, {"Jupiter", 0xFFD280, 10},
        {"Saturn", 0xC8A860, 9}, {"Uranus", 0x7FDFFF, 6}, {"Neptune", 0x4488FF, 6} };
    for (const auto& o : cat.Objects()) {
        if (o.type == "Sun" || o.type == "Lunar") continue;
        double alt, az; AltAz(o.ra, o.dec, lst, alt, az);
        if (alt < 0) continue;
        float x, y; xy(alt, az, x, y);
        if (o.type == "Star") {
            if (o.magnitude > 4.5f) continue;
            const float sz = std::max(0.8f, 4.5f - o.magnitude * 0.55f);
            fprintf(g_out, "star\t%.2f\t%.2f\t%.2f\t%.2f\n", x, y, sz, o.magnitude);
            keepOut.push_back({ x - sz - 1, y - sz - 1, x + sz + 1, y + sz + 1 });   // labels keep off the stars
        } else if (o.type == "Planet" || o.type == "Moon") {
            // The lit globe, as gui/SkyMapWindow.h draws it.
            globe::Body gb;
            if (!globe::BodyFromName(o.name, gb)) continue;
            const float gr = globe::BaseRadius(gb) * f.fontPx / 14.0f;
            double ph = 0;
            if (o.type == "Moon") ph = std::acos(-std::cos(2.0 * 3.14159265358979 * o.magnitude)) * 180.0 / 3.14159265358979;
            else { const PlanetPhase pp = PlanetPhaseAt(o.name, jd); ph = pp.valid ? pp.phaseAngleDeg : 0.0; }
            float sxp = 0, syp = 0; AllSkyToXY(sunAlt, sunAz, f.cx, f.cy, f.R, sxp, syp);
            // The body's axes through this map's projection, as the window does.
            const globe::SkyFrame fr = FrameAt(o.ra, o.dec, lst, f);
            globe::Axes ax;
            if (o.type == "Moon") {
                const LunarView lv = LunarViewAt(jd, LunarObserver{ kLat, kLon, kElev, true });
                ax = globe::MoonAxes({ lv.axisX.x, lv.axisX.y, lv.axisX.z }, { lv.axisY.x, lv.axisY.y, lv.axisY.z },
                                     { lv.axisZ.x, lv.axisZ.y, lv.axisZ.z }, o.ra, o.dec, fr);
            } else {
                ax = globe::PlanetAxes(gb, jd, o.ra, o.dec, fr);
            }
            DumpSprite(globe::Render(gb, gr, ph, sxp - x, syp - y, ax), x, y);
            if (o.type == "Moon") {
                fprintf(g_out, "moonlabel\t%.2f\t%.2f\n", x + gr + 5, y - 10);
                keepOut.push_back({ x + gr + 5, y - 10, x + gr + 5 + f.fontPx * 2.4f, y + 10 });
                continue;
            }
            const float sz = gb == globe::Body::Saturn ? gr * 2.3f : gr * 1.1f;
            keepOut.push_back({ x - sz, y - gr, x + sz, y + gr });
            for (const auto& k : kPl) if (o.name == k.n)
                planetLabels.push_back({ o.name, x + sz + 3, y - 6, Hex(k.c, 0.85f), 0 });
        } else if (o.magnitude <= 4.5f) {   // the map's limit at zoom 1
            const float sz = std::max(2.0f, 7.0f - o.magnitude * 0.55f);
            fprintf(g_out, "dso\t%.2f\t%.2f\t%.2f\t%d\n", x, y, sz, (o.type == "GC" || o.type == "OC") ? 1 : 0);
        }
    }

    // The mount: on Saturn for the sample.
    float mx = f.cx + f.R * 0.30f, my = f.cy + f.R * 0.05f;
    for (const auto& o : cat.Objects()) if (o.name == "Saturn") {
        double alt, az; AltAz(o.ra, o.dec, lst, alt, az);
        if (alt > 5) xy(alt, az, mx, my);
    }

    // The sample aircraft: a contrail of the last 90 s each.
    std::vector<PlaneMark> P;
    struct A { const char* lab; double alt0, az0, dAlt, dAz, ft; bool nearScope; };
    std::vector<A> as = {
        { "SWA2231", 22, 205, 0.18, -0.55, 11200, false },
        { "AAL1847", 11, 95, 0.02, 0.35, 33000, false },
        { "N512KC", 6, 318, 0.06, -0.20, 4500, false },
        { "UAL772", 28, 25, -0.10, 0.45, 26000, false },
    };
    for (const auto& a : as) {
        PlaneMark p; p.label = a.lab; p.altFt = a.ft;
        for (int k = 30; k >= 0; --k) {
            float x, y; xy(a.alt0 - a.dAlt * k * 3, a.az0 - a.dAz * k * 3, x, y);
            p.trail.push_back({ x, y });
        }
        p.x = p.trail.back().x; p.y = p.trail.back().y;
        float x2, y2; xy(a.alt0 + a.dAlt * 3, a.az0 + a.dAz * 3, x2, y2);
        p.heading = glyph::HeadingToward(p.x, p.y, x2, y2);
        P.push_back(p);
    }
    // One crossing near the scope.
    {
        PlaneMark p; p.label = "SKW3304"; p.altFt = 8700; p.nearScope = true;
        for (int k = 30; k >= 0; --k) p.trail.push_back({ mx - f.R * 0.006f * k - f.R * 0.045f, my + f.R * 0.0025f * k + f.R * 0.040f });
        p.x = p.trail.back().x; p.y = p.trail.back().y;
        p.heading = glyph::HeadingToward(p.trail[p.trail.size() - 2].x, p.trail[p.trail.size() - 2].y, p.x, p.y);
        P.push_back(p);
    }

    // Satellites: lit ones in the dusk sample, an ISS pass, a spent stage.
    std::vector<SatView> S;
    struct Sv { const char* n; double alt, az, dAlt, dAz; bool lit, rb, iss; };
    std::vector<Sv> ss = {
        { "ISS (ZARYA)", 48, 300, -1.6, 2.2, true, false, true },
        { "HST", 35, 160, 0.9, 1.1, true, false, false },
        { "STARLINK-31542", 62, 80, -0.6, -1.4, true, false, false },
        { "TIANGONG", 19, 240, 1.0, 0.4, !night, false, false },
        { "CZ-4C R/B", 41, 120, 1.1, -0.5, true, true, false },
        { "COSMOS 2251 DEB", 55, 20, 0.3, 0.9, false, false, false },
        { "NOAA 19", 30, 350, 0.8, -0.6, false, false, false },
        { "SL-16 R/B", 15, 60, 0.5, 0.2, false, true, false },
        { "IRIDIUM 180", 70, 200, -0.9, 0.3, false, false, false },
    };
    int lit = 0, rbs = 0;
    for (const auto& s : ss) {
        SatView v; v.name = s.n; v.lit = s.lit && !(night && !s.iss && std::string(s.n) != "HST"); v.rocket = s.rb; v.iss = s.iss;
        if (night) v.lit = false;   // two hours after dusk the low ones are in Earth's shadow
        xy(s.alt, s.az, v.x, v.y); xy(s.alt + s.dAlt, s.az + s.dAz, v.nx, v.ny);
        if (v.lit) ++lit;
        if (s.rb) ++rbs;
        S.push_back(v);
    }

    // The Roadster where Horizons put it on 2026-12-20: RA 23h 18m, Dec -3.0, 0.961 AU.
    CarMark car; car.has = true; car.distAu = 0.961;
    {
        double alt, az; AltAz(23.30, -2.99, lst, alt, az);
        double alt2, az2; AltAz(23.30 + 0.035, -2.77, lst, alt2, az2);
        car.above = alt > 0;
        xy(std::max(0.0, alt), az, car.x, car.y);
        float x2, y2; xy(std::max(0.0, alt2), az2, x2, y2);
        car.heading = glyph::HeadingToward(car.x, car.y, x2, y2);
    }

    // The launch: a sample Starlink from Vandenberg.
    const double net = mode == "liftoff" ? nowUnix - 192 : nowUnix + 1 * 3600 + 42 * 60 + 10;
    net::Launch L; L.name = "Falcon 9 Block 5 | Starlink Group 11-21"; L.mission = "Starlink Group 11-21";
    L.rocket = "Falcon 9"; L.provider = "SpaceX"; L.padName = "SLC-4E"; L.location = "Vandenberg SFB, CA, USA";
    L.padLat = 34.632; L.padLon = -120.611; L.netUnix = net; L.status = "Go";
    const net::PadView pv = net::PadFromSite(kLat, kLon, L.padLat, L.padLon);
    std::vector<LaunchMark> lms;
    {
        LaunchMark m; float rx, ry; xy(0.0, pv.bearingDeg, rx, ry);
        const float sc = f.fontPx * 0.95f;
        const float ux = (f.cx - rx) / f.R, uy = (f.cy - ry) / f.R;
        m.x = rx + ux * sc * 1.3f; m.y = ry + uy * sc * 1.3f;
        m.heading = glyph::HeadingToward(m.x, m.y, f.cx, f.cy);
        m.where = "Vandenberg"; m.countdown = net::CountdownText(net, nowUnix);
        m.liftoff = nowUnix >= net;
        lms.push_back(m);
    }
    LaunchCard card; card.has = true; card.countdown = net::CountdownText(net, nowUnix);
    card.liftoff = nowUnix >= net; card.soon = !card.liftoff && net - nowUnix < 3600;
    card.name = "Falcon 9 | Starlink Group 11-21"; card.sub = "SpaceX  \xC2\xB7  SLC-4E, Vandenberg SFB, CA, USA";
    card.seen = net::SeenFromHere(L, kLat, kLon);

    Counts n; n.planes = (int)P.size(); n.sats = (int)S.size(); n.satsLit = lit; n.rocketBodies = rbs;
    n.flightsOn = true; n.flightCredit = "adsb.fi"; n.roadster = true; n.roadsterAu = 0.961;
    TelescopeMark scope; scope.has = true; scope.pointing = true; scope.tx = mx; scope.ty = my;
    {
        float a = 0, z = 0;
        AllSkyFromXY(mx, my, f.cx, f.cy, f.R, a, z);
        scope.altDeg = a; scope.azDeg = z;
    }
    Scene over;
    BuildOver(f, P, S, car, lms, card, n, over, scope);
    DumpItems(over.over);
    fprintf(g_out, "mount\t%.2f\t%.2f\n", mx, my);   // the crosshair, drawn over the scene as the map does
    DumpItems(sc.top);   // the compass letters, on top of everything
    // The labels, placed as the map places them (PlaceLabels), clear of
    // the panels, the site block, the Moon's name and the status lines.
    for (const auto& i : over.over)
        if (i.type == Item::Type::Panel) keepOut.push_back({ i.x, i.y, i.x + i.x2, i.y + i.y2 });
    keepOut.insert(keepOut.end(), over.marks.begin(), over.marks.end());
    keepOut.insert(keepOut.end(), sc.marks.begin(), sc.marks.end());   // the compass letters
    {
        // The site block, sized as the window sizes it (Space Mono, 0.6 em).
        const float bodyPx = f.fontPx * 0.95f;
        const float tw = 36 * bodyPx * 0.6f;
        keepOut.push_back({ 12, 10, 12 + tw + 22, 10 + 18 + f.fontPx * 1.35f + bodyPx * 1.4f * 3 });
    }
    std::vector<Label> all = planetLabels;
    all.insert(all.end(), over.labels.begin(), over.labels.end());
    const auto placed = PlaceLabels(all, f.fontPx, f.w, f.h, keepOut);
    int moved = 0;
    for (const auto& p : placed) {
        const auto& l = all[p.idx];
        if (p.moved) ++moved;
        float x0, y0, x1, y1;
        if (LeaderLine(l, p, f.fontPx, x0, y0, x1, y1)) {
            Rgba c = l.c; c.a *= 0.45f;
            fprintf(g_out, "line\t%.2f\t%.2f\t%.2f\t%.2f\t1.00\t0", x0, y0, x1, y1);
            RgbaOut(c); fprintf(g_out, "\n");
        }
        fprintf(g_out, "label\t%.2f\t%.2f\t%d", p.x, p.y, l.priority);
        RgbaOut(l.c); fprintf(g_out, "\t%s\n", l.text.c_str());
    }
    printf("labels: %zu asked, %zu placed, %d moved to a clear spot\n", all.size(), placed.size(), moved);
    // The status lines and the site panel, as the window words them.
    fprintf(g_out, "status\t%s LT   Left-click to GoTo  \xC2\xB7  Right-click object for Info  \xC2\xB7  Right-click sky to reset\n", night ? "20:40" : "17:50");
    fprintf(g_out, "status2\tSatellites up: %d (%d visible)   \xC2\xB7   NEOs: 2 brighter than mag 18 of 9, 1 up\n", n.sats, lit);
    fprintf(g_out, "site\tOBSERVING SITE\tSun 2026-12-20  %s   UT %s\tlat  +33.9\xC2\xB0 (town)\tlon -112.1\xC2\xB0 (town)\n",
            night ? "20:40:00" : "17:50:00", night ? "03:40:00" : "00:50:00");
    fclose(g_out);
    printf("wrote %s (sun %.1f deg)\n", path.c_str(), sunAlt);
    return 0;
}

int main(int argc, char** argv) {
    if (argc >= 5 && std::strcmp(argv[1], "--dump") == 0)
        return Dump(argv[2], std::atoi(argv[3]), std::atoi(argv[4]), argc >= 6 ? argv[5] : "dusk");
    printf("Phase 213.0: the Sky Map's wall view\n");
    TestGlyphs();
    TestAircraft();
    TestTrails();
    TestLaunches();
    TestLaunchView();
    TestSky();
    TestScene();
    TestCost();
    TestGlobes();
    printf("\n%s (%d failed)\n", g_fail ? "FAIL" : "ALL PASS", g_fail);
    return g_fail ? 1 : 0;
}
