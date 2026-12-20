// ============================================================
//  LunarFootprint — which part of the Moon a frame was looking at
//
//  Phase 162h. The Moon map knew a section was captured only when the
//  map itself had sent the mount there (162c) or the owner pressed
//  MARK. A recording made any other way left no trace on the map, and
//  nothing in the SER or its companion files said where on the Moon it
//  was taken, so a map could never be put back together afterwards.
//
//  This header turns "the mount says it is pointing here, at this
//  time, with this frame" into a footprint fixed to the surface:
//
//    - the selenographic latitude and longitude under the frame centre,
//    - a ring of 24 surface points round it, the circle the frame is
//      sure to cover whatever way up the camera is,
//    - the geometry of the night (libration, the Sun's place, the
//      phase, the size of the disc), so a later reader needs nothing
//      else to draw it.
//
//  ── Why a circle and not the frame's rectangle ──────────────
//
//  The camera's angle to lunar north is not measured anywhere in the
//  application. On an alt-az mount it also turns through the night.
//  A rectangle drawn at a guessed angle would put green on ground the
//  frame never saw. The inscribed circle, half the frame's short side,
//  is covered at every angle, so it is the honest footprint; the outer
//  radius (half the diagonal) is written too, as the most it can be.
//  moon_rotation = unknown says so in the file.
//
//  ── Why it is an estimate ───────────────────────────────────
//
//  The pointing is the mount's own position, after the pointing map
//  and any lock sync. A planetary frame holds no star field to solve,
//  so nothing measures where the frame really fell. The file says
//  moon_pointing_source = mount and carries a note that it is an
//  estimate; a later phase can measure it from the picture.
//
//  ── Map coordinates ─────────────────────────────────────────
//
//  The Moon map is drawn on the zero-libration disc (MoonMap.h): x
//  east (Crisium's side), y north, radius 1. A surface point maps to
//  x = cos(lat) sin(lon), y = sin(lat), with longitude held to +/-90
//  so ground past the mean limb lands on the edge of the disc.
//
//  Pure: no Windows, no camera, no mount. Times are UT.
// ============================================================

#pragma once

#include "LunarGeometry.h"
#include "MoonMap.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

namespace raduk::sky {

// Points round the footprint's edge.
inline constexpr int LUNAR_FOOTPRINT_POINTS = 24;

// Equator of date from J2000: DateToJ2000 undone, rotation by rotation.
// Ephemeris.h has the same as J2000ToDate; named apart so this header
// stands alone and both can be included together.
inline LVec FootprintJ2000ToDate(const LVec& v, double jdTd) {
    const double T = CenturiesFromJ2000(jdTd);
    const double AS = DegToRad(1.0 / 3600.0);
    const double zeta  = (2306.2181*T + 0.30188*T*T + 0.017998*T*T*T) * AS;
    const double z     = (2306.2181*T + 1.09468*T*T + 0.018203*T*T*T) * AS;
    const double theta = (2004.3109*T - 0.42665*T*T - 0.041833*T*T*T) * AS;
    return RotZ(RotY(RotZ(v, zeta), -theta), z);
}

inline LVec RaDecToVec(double raHours, double decDeg) {
    const double a = DegToRad(raHours * 15.0), d = DegToRad(decDeg);
    return {std::cos(d) * std::cos(a), std::cos(d) * std::sin(a), std::sin(d)};
}

// Where a line of sight meets the Moon. dirDate: unit, equator of date,
// from the observer. Out: the surface normal (equatorial, from the
// Moon's centre). A line that misses is pushed to the nearest point of
// the visible limb and the answer is false.
inline bool LineOfSightToSurface(const LunarView& v, const LVec& dirDate, LVec& normal) {
    const double dc = dirDate.Dot(v.centre);
    const double disc = dc * dc - v.centre.Dot(v.centre) + MOON_RADIUS_KM * MOON_RADIUS_KM;
    if (disc >= 0.0 && dc > 0.0) {
        const double t = dc - std::sqrt(disc);
        normal = (dirDate * t - v.centre).Unit();
        return true;
    }
    // Closest approach, then onto the limb as this observer sees it.
    const LVec q = dirDate * dc - v.centre;
    const LVec toEye = (v.centre * -1.0).Unit();
    LVec side = q - toEye * q.Dot(toEye);
    if (side.Len() < 1e-9) side = v.axisZ - toEye * v.axisZ.Dot(toEye);
    side = side.Unit();
    // The limb is where the normal is square to the line of sight,
    // tipped toward the eye by asin(R / distance).
    const double tip = std::asin(MOON_RADIUS_KM / (v.distKm > MOON_RADIUS_KM ? v.distKm : MOON_RADIUS_KM * 1.0001));
    normal = (side * std::cos(tip) + toEye * std::sin(tip)).Unit();
    return false;
}

inline void NormalToSelenographic(const LunarView& v, const LVec& n, double& latDeg, double& lonDeg) {
    latDeg = SafeAsinDeg(n.Dot(v.axisZ));
    double l = std::atan2(n.Dot(v.axisY), n.Dot(v.axisX)) / DegToRad(1.0);
    if (l > 180.0) l -= 360.0;
    if (l <= -180.0) l += 360.0;
    lonDeg = l;
}

// The Moon map's disc, from a surface point.
inline void SelenographicToDisc(double latDeg, double lonDeg, double& x, double& y) {
    double lon = lonDeg;
    if (lon > 90.0) lon = 90.0;
    if (lon < -90.0) lon = -90.0;
    const double b = DegToRad(latDeg), l = DegToRad(lon);
    x = std::cos(b) * std::sin(l);
    y = std::sin(b);
}

struct LunarFootprint {
    bool   valid  = false;        // worked out; false: not known
    bool   onDisc = false;        // the frame centre is on the Moon
    double jdUt   = 0.0;

    double centreLatDeg = 0.0, centreLonDeg = 0.0;      // under the frame centre
    double centreEastArcmin = 0.0, centreNorthArcmin = 0.0;  // from the disc centre, on the sky

    double frameWArcmin = 0.0, frameHArcmin = 0.0;
    double plateScaleArcsecPx = 0.0;
    double innerArcmin = 0.0;     // radius surely covered at any camera angle
    double outerArcmin = 0.0;     // radius covered at most (half the diagonal)

    double moonDiameterArcmin = 0.0;
    double librLonDeg = 0.0, librLatDeg = 0.0;
    double subSolarLonDeg = 0.0, subSolarLatDeg = 0.0;
    double colongitudeDeg = 0.0;
    double poleAngleDeg = 0.0;    // lunar north, east of celestial north
    double parallacticDeg = 0.0;  // celestial north, from the zenith side
    bool   parallacticKnown = false;
    double illuminatedPct = 0.0;
    double sunAltDeg = 0.0;       // the Sun's height at the frame centre

    int    limbPoints = 0;        // edge points that fell off the disc
    std::vector<std::pair<double, double>> edge;   // lat, lon, degrees

    // Phase 216: measured from the picture (MoonRegister.h), not the
    // mount's estimate. The camera's angle is then known, and `edge` is
    // the frame's own rectangle rather than the inscribed circle.
    bool   measured = false;
    double frameAngleDeg = 0.0;   // position angle of the frame's up
    bool   mirrored = false;
    double matchScore = 0.0;

    // Filled when the run was filed under a map section.
    std::string section;
    double aimLatDeg = 0.0, aimLonDeg = 0.0;
};

// The footprint of a frame pointed at raJ2000/decJ2000 at jdUt.
inline LunarFootprint FootprintAt(double jdUt, const LunarObserver& obs,
                                  double raJ2000Hours, double decJ2000Deg,
                                  const FieldOfView& fov, double plateScaleArcsecPx) {
    LunarFootprint f;
    if (!(fov.widthArcmin > 0.0 && fov.heightArcmin > 0.0)) return f;
    const LunarView v = LunarViewAt(jdUt, obs);
    f.jdUt = jdUt;
    f.frameWArcmin = fov.widthArcmin;
    f.frameHArcmin = fov.heightArcmin;
    f.plateScaleArcsecPx = plateScaleArcsecPx;
    f.innerArcmin = 0.5 * (fov.widthArcmin < fov.heightArcmin ? fov.widthArcmin : fov.heightArcmin);
    f.outerArcmin = 0.5 * std::sqrt(fov.widthArcmin * fov.widthArcmin + fov.heightArcmin * fov.heightArcmin);
    f.moonDiameterArcmin = 2.0 * std::asin(MOON_RADIUS_KM / v.distKm) / DegToRad(1.0) * 60.0;
    f.librLonDeg = v.subEarthLonDeg;  f.librLatDeg = v.subEarthLatDeg;
    f.subSolarLonDeg = v.subSolarLonDeg; f.subSolarLatDeg = v.subSolarLatDeg;
    f.colongitudeDeg = v.colongitudeDeg;
    f.poleAngleDeg = v.poleAngleDeg;
    const double cosPhase = v.sunDir.Dot((v.centre * -1.0).Unit());
    f.illuminatedPct = 50.0 * (1.0 + cosPhase);

    // The pointing on the sky, against the disc centre (J2000 plane).
    const LVec pj = RaDecToVec(raJ2000Hours, decJ2000Deg);
    const LVec cj = DateToJ2000(v.centre, v.jdTd).Unit();
    const LVec north = (LVec{0, 0, 1} - cj * cj.z).Unit();
    const LVec east  = north.Cross(cj);
    f.centreEastArcmin  = pj.Dot(east)  * ARCSEC_PER_RAD / 60.0;
    f.centreNorthArcmin = pj.Dot(north) * ARCSEC_PER_RAD / 60.0;

    LVec n;
    f.onDisc = LineOfSightToSurface(v, FootprintJ2000ToDate(pj, v.jdTd).Unit(), n);
    NormalToSelenographic(v, n, f.centreLatDeg, f.centreLonDeg);
    f.sunAltDeg = SafeAsinDeg(n.Dot(v.sunDir));

    // The edge: a ring of radius inner round the pointing.
    const LVec pn = (std::fabs(pj.z) < 0.999999 ? (LVec{0, 0, 1} - pj * pj.z) : LVec{1, 0, 0}).Unit();
    const LVec pe = pn.Cross(pj);
    const double r = DegToRad(f.innerArcmin / 60.0);
    for (int i = 0; i < LUNAR_FOOTPRINT_POINTS; ++i) {
        const double a = 2.0 * 3.14159265358979323846 * i / LUNAR_FOOTPRINT_POINTS;
        const LVec d = (pj * std::cos(r) + (pn * std::cos(a) + pe * std::sin(a)) * std::sin(r)).Unit();
        LVec e;
        if (!LineOfSightToSurface(v, FootprintJ2000ToDate(d, v.jdTd).Unit(), e)) ++f.limbPoints;
        double lat = 0.0, lon = 0.0;
        NormalToSelenographic(v, e, lat, lon);
        f.edge.push_back({lat, lon});
    }

    if (obs.set) {
        // Parallactic angle from the Moon's place of date.
        double ra = 0.0, dec = 0.0;
        VecToRaDec(v.centre, ra, dec);
        const double H = DegToRad(GreenwichMeanSiderealDeg(jdUt) + obs.lonDeg - ra * 15.0);
        const double phi = DegToRad(obs.latDeg), d = DegToRad(dec);
        f.parallacticDeg = std::atan2(std::sin(H), std::tan(phi) * std::cos(d) - std::sin(d) * std::cos(H))
                           / DegToRad(1.0);
        f.parallacticKnown = true;
    }
    f.valid = true;
    return f;
}

// ── On the map ───────────────────────────────────────────────

// The footprint's edge on the map disc.
inline std::vector<std::pair<double, double>> FootprintDiscPolygon(const LunarFootprint& f) {
    std::vector<std::pair<double, double>> out;
    out.reserve(f.edge.size());
    for (const auto& p : f.edge) {
        double x = 0.0, y = 0.0;
        SelenographicToDisc(p.first, p.second, x, y);
        out.push_back({x, y});
    }
    return out;
}

inline bool PointInPolygon(const std::vector<std::pair<double, double>>& poly, double x, double y) {
    bool in = false;
    const size_t n = poly.size();
    for (size_t i = 0, j = n ? n - 1 : 0; i < n; j = i++) {
        const double xi = poly[i].first, yi = poly[i].second;
        const double xj = poly[j].first, yj = poly[j].second;
        if (((yi > y) != (yj > y)) && (x < (xj - xi) * (y - yi) / (yj - yi) + xi)) in = !in;
    }
    return in;
}

// The sample points SectionSkyAt uses: the aim and a 3x3 grid, inside
// the part of the disc the map can aim at.
inline std::vector<std::pair<double, double>> SectionSamples(const MoonSection& s) {
    std::vector<std::pair<double, double>> out;
    auto add = [&](double x, double y) {
        if (std::sqrt(x * x + y * y) <= MOONMAP_MAX_AIM_RADIUS) out.push_back({x, y});
    };
    add(s.aimX, s.aimY);
    static constexpr double kAt[] = {0.1, 0.5, 0.9};
    for (double fy : kAt)
        for (double fx : kAt)
            add(s.x0 + fx * (s.x1 - s.x0), s.y0 + fy * (s.y1 - s.y0));
    return out;
}

// Every sampled point of the section lies inside the footprint.
inline bool FootprintHoldsSection(const LunarFootprint& f, const MoonSection& s) {
    if (!f.valid || f.edge.size() < 3) return false;
    const auto poly = FootprintDiscPolygon(f);
    const auto pts = SectionSamples(s);
    if (pts.empty()) return false;
    for (const auto& p : pts)
        if (!PointInPolygon(poly, p.first, p.second)) return false;
    return true;
}

// Some of the section lies inside the footprint.
inline bool FootprintTouchesSection(const LunarFootprint& f, const MoonSection& s) {
    if (!f.valid || f.edge.size() < 3) return false;
    const auto poly = FootprintDiscPolygon(f);
    for (const auto& p : SectionSamples(s))
        if (PointInPolygon(poly, p.first, p.second)) return true;
    for (const auto& p : poly)
        if (p.first >= s.x0 && p.first < s.x1 && p.second >= s.y0 && p.second < s.y1) return true;
    double cx = 0.0, cy = 0.0;
    SelenographicToDisc(f.centreLatDeg, f.centreLonDeg, cx, cy);
    return cx >= s.x0 && cx < s.x1 && cy >= s.y0 && cy < s.y1;
}

// A frame this wide or narrower counts toward the map; a wider one (the
// whole disc in one shot) shows where it was but completes nothing, or
// a single low-resolution picture would turn the whole map green.
inline bool FootprintFineEnough(const LunarFootprint& f, int perSide) {
    if (!f.valid || perSide < 1) return false;
    const double sectionDiag = SectionSideArcmin(perSide, MOON_MAX_DIAMETER_ARCMIN) * std::sqrt(2.0);
    const double needShort = sectionDiag / (1.0 - MOONMAP_OVERLAP);
    const double shortSide = 2.0 * f.innerArcmin;
    return shortSide <= 2.0 * needShort;
}

// ── In the companion file ────────────────────────────────────
//
// moon_* keys, one per line, in the observation record's own
// "key = value" form. Readers that do not know them skip them.

namespace footprint_detail {
inline void Num(std::string& o, const char* k, double v, int dec) {
    char b[96];
    std::snprintf(b, sizeof(b), "%s = %.*f\n", k, dec, v);
    o += b;
}
inline bool ToD(const std::string& s, double& out) {
    if (s.empty()) return false;
    char* end = nullptr;
    const double d = std::strtod(s.c_str(), &end);
    if (end == s.c_str()) return false;
    out = d;
    return true;
}
inline std::string Trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r')) ++a;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r')) --b;
    return s.substr(a, b - a);
}
inline std::string SafeId(const std::string& s) {
    std::string o;
    for (char c : s)
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-') o += c;
    return o;
}
} // namespace footprint_detail

inline std::string FootprintLines(const LunarFootprint& f) {
    using namespace footprint_detail;
    if (!f.valid) return {};
    std::string o;
    o += "moon_footprint = 1\n";
    Num(o, "moon_jd_ut", f.jdUt, 6);
    if (f.measured) {
        o += "moon_pointing_source = image\n";
        o += "moon_pointing_note = measured from the picture against the LRO WAC map\n";
        Num(o, "moon_match_score", f.matchScore, 3);
    } else {
        o += "moon_pointing_source = mount\n";
        o += "moon_pointing_note = estimate: the mount's reported position, not measured from the picture\n";
    }
    o += std::string("moon_on_disc = ") + (f.onDisc ? "1" : "0") + "\n";
    Num(o, "moon_centre_lat_deg", f.centreLatDeg, 3);
    Num(o, "moon_centre_lon_deg", f.centreLonDeg, 3);
    Num(o, "moon_centre_east_arcmin", f.centreEastArcmin, 3);
    Num(o, "moon_centre_north_arcmin", f.centreNorthArcmin, 3);
    const std::string sec = SafeId(f.section);
    if (!sec.empty()) {
        o += "moon_section = " + sec + "\n";
        Num(o, "moon_aim_lat_deg", f.aimLatDeg, 3);
        Num(o, "moon_aim_lon_deg", f.aimLonDeg, 3);
    }
    Num(o, "moon_frame_w_arcmin", f.frameWArcmin, 3);
    Num(o, "moon_frame_h_arcmin", f.frameHArcmin, 3);
    if (f.plateScaleArcsecPx > 0.0) Num(o, "moon_plate_scale_arcsec_px", f.plateScaleArcsecPx, 4);
    Num(o, "moon_cover_inner_arcmin", f.innerArcmin, 3);
    Num(o, "moon_cover_outer_arcmin", f.outerArcmin, 3);
    if (f.measured) {
        Num(o, "moon_rotation", f.frameAngleDeg, 2);
        o += std::string("moon_mirrored = ") + (f.mirrored ? "1" : "0") + "\n";
    } else {
        o += "moon_rotation = unknown\n";
    }
    Num(o, "moon_pole_angle_deg", f.poleAngleDeg, 2);
    if (f.parallacticKnown) Num(o, "moon_parallactic_deg", f.parallacticDeg, 2);
    Num(o, "moon_diameter_arcmin", f.moonDiameterArcmin, 3);
    Num(o, "moon_libration_lon_deg", f.librLonDeg, 3);
    Num(o, "moon_libration_lat_deg", f.librLatDeg, 3);
    Num(o, "moon_subsolar_lon_deg", f.subSolarLonDeg, 3);
    Num(o, "moon_subsolar_lat_deg", f.subSolarLatDeg, 3);
    Num(o, "moon_colongitude_deg", f.colongitudeDeg, 3);
    Num(o, "moon_illuminated_pct", f.illuminatedPct, 1);
    Num(o, "moon_sun_alt_deg", f.sunAltDeg, 2);
    char b[32];
    std::snprintf(b, sizeof(b), "%d", f.limbPoints);
    o += std::string("moon_limb_points = ") + b + "\n";
    o += "moon_polygon = ";
    for (size_t i = 0; i < f.edge.size(); ++i) {
        std::snprintf(b, sizeof(b), "%s%.3f,%.3f", i ? ";" : "", f.edge[i].first, f.edge[i].second);
        o += b;
    }
    o += "\n";
    return o;
}

// Reads the moon_* keys out of any key = value text (a whole
// observation record will do). False: no footprint in it.
inline bool ParseFootprintLines(const std::string& text, LunarFootprint& f) {
    using namespace footprint_detail;
    f = LunarFootprint{};
    bool marked = false, haveLat = false, haveLon = false;
    size_t pos = 0;
    while (pos <= text.size()) {
        size_t nl = text.find('\n', pos);
        if (nl == std::string::npos) nl = text.size();
        const std::string line = Trim(text.substr(pos, nl - pos));
        pos = nl + 1;
        if (line.empty() || line[0] == '#') continue;
        const size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string k = Trim(line.substr(0, eq));
        const std::string v = Trim(line.substr(eq + 1));
        if (k.rfind("moon_", 0) != 0) continue;
        double d = 0.0;
        if (k == "moon_footprint")               marked = (v == "1");
        else if (k == "moon_jd_ut")              ToD(v, f.jdUt);
        else if (k == "moon_on_disc")            f.onDisc = (v == "1");
        else if (k == "moon_pointing_source")    f.measured = (v == "image");
        else if (k == "moon_match_score")        ToD(v, f.matchScore);
        else if (k == "moon_rotation")           ToD(v, f.frameAngleDeg);   // "unknown" leaves 0
        else if (k == "moon_mirrored")           f.mirrored = (v == "1");
        else if (k == "moon_centre_lat_deg")     haveLat = ToD(v, f.centreLatDeg);
        else if (k == "moon_centre_lon_deg")     haveLon = ToD(v, f.centreLonDeg);
        else if (k == "moon_centre_east_arcmin") ToD(v, f.centreEastArcmin);
        else if (k == "moon_centre_north_arcmin") ToD(v, f.centreNorthArcmin);
        else if (k == "moon_section")            f.section = SafeId(v);
        else if (k == "moon_aim_lat_deg")        ToD(v, f.aimLatDeg);
        else if (k == "moon_aim_lon_deg")        ToD(v, f.aimLonDeg);
        else if (k == "moon_frame_w_arcmin")     ToD(v, f.frameWArcmin);
        else if (k == "moon_frame_h_arcmin")     ToD(v, f.frameHArcmin);
        else if (k == "moon_plate_scale_arcsec_px") ToD(v, f.plateScaleArcsecPx);
        else if (k == "moon_cover_inner_arcmin") ToD(v, f.innerArcmin);
        else if (k == "moon_cover_outer_arcmin") ToD(v, f.outerArcmin);
        else if (k == "moon_pole_angle_deg")     ToD(v, f.poleAngleDeg);
        else if (k == "moon_parallactic_deg")  { if (ToD(v, d)) { f.parallacticDeg = d; f.parallacticKnown = true; } }
        else if (k == "moon_diameter_arcmin")    ToD(v, f.moonDiameterArcmin);
        else if (k == "moon_libration_lon_deg")  ToD(v, f.librLonDeg);
        else if (k == "moon_libration_lat_deg")  ToD(v, f.librLatDeg);
        else if (k == "moon_subsolar_lon_deg")   ToD(v, f.subSolarLonDeg);
        else if (k == "moon_subsolar_lat_deg")   ToD(v, f.subSolarLatDeg);
        else if (k == "moon_colongitude_deg")    ToD(v, f.colongitudeDeg);
        else if (k == "moon_illuminated_pct")    ToD(v, f.illuminatedPct);
        else if (k == "moon_sun_alt_deg")        ToD(v, f.sunAltDeg);
        else if (k == "moon_limb_points")      { if (ToD(v, d)) f.limbPoints = (int)d; }
        else if (k == "moon_polygon") {
            f.edge.clear();
            size_t p = 0;
            while (p < v.size()) {
                size_t semi = v.find(';', p);
                if (semi == std::string::npos) semi = v.size();
                const std::string pair = v.substr(p, semi - p);
                const size_t comma = pair.find(',');
                double lat = 0.0, lon = 0.0;
                if (comma != std::string::npos && ToD(Trim(pair.substr(0, comma)), lat)
                    && ToD(Trim(pair.substr(comma + 1)), lon)
                    && lat >= -90.0 && lat <= 90.0 && lon >= -180.0 && lon <= 180.0)
                    f.edge.push_back({lat, lon});
                p = semi + 1;
            }
        }
    }
    f.valid = marked && haveLat && haveLon && f.centreLatDeg >= -90.0 && f.centreLatDeg <= 90.0;
    if (f.valid && f.edge.size() < 3) {
        // No ring written: rebuild a small one so the centre still shows.
        f.edge.clear();
        const double rDeg = f.innerArcmin > 0.0 && f.moonDiameterArcmin > 0.0
            ? f.innerArcmin / (0.5 * f.moonDiameterArcmin) * 57.29577951 : 2.0;
        for (int i = 0; i < LUNAR_FOOTPRINT_POINTS; ++i) {
            const double a = 2.0 * 3.14159265358979323846 * i / LUNAR_FOOTPRINT_POINTS;
            f.edge.push_back({f.centreLatDeg + rDeg * std::sin(a),
                              f.centreLonDeg + rDeg * std::cos(a) / std::max(0.2, std::cos(DegToRad(f.centreLatDeg)))});
        }
    }
    return f.valid;
}

// One line for the log.
inline std::string DescribeFootprint(const LunarFootprint& f) {
    if (!f.valid) return "no lunar footprint";
    char b[200];
    std::snprintf(b, sizeof(b), "lat %+.1f lon %+.1f%s, %.1f' across at least (estimate from the mount)",
                  f.centreLatDeg, f.centreLonDeg, f.onDisc ? "" : " (off the limb)", 2.0 * f.innerArcmin);
    return b;
}

} // namespace raduk::sky
