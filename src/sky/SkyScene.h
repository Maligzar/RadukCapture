#pragma once
// ============================================================
// SkyScene.h -- phase 213.0: the Sky Map's wall view, as a display list
//
// The owner, 2026-12-20: "The Sky Map should also be more high quality and
// professional looking. The external view specifically. It should have
// airplanes for when planes fly overhead and satellites and rockets and a
// car for the Tesla... makes the map more exciting and interactive", after
// the telemetry deck's mock-ups, which he called "exactly what I'm talking
// about".
//
// The map (gui/SkyMapWindow.h) projects; this decides how things look.
// Given where each moving thing is on screen, it builds a list of plain
// drawing items: a sky whose colour follows the Sun (night, the three
// twilights, day) with a warm glow on the Sun's side through twilight, a
// bezel with azimuth ticks and the intercardinal points, dashed altitude
// rings, and above the stars and planets:
//
//   aircraft   a white airliner pointing where it is going, red and green
//              wing lights, a fading contrail of its last minute and a half,
//              its flight and height; ringed amber when it is within 3
//              degrees of where the scope points
//   satellites a satellite with its solar wings, pointing along its path,
//              with a dashed line to where it will be in 30 s; the ISS
//              larger and gold. Those in Earth's shadow are a dim dot
//   rocket     a spent stage in orbit is a small grey rocket; a launch near
//              enough to see is a rocket on the horizon at the pad's bearing
//              counting down, with its flame lit for the first 15 minutes
//   Tesla      the Roadster as a red car with Starman at the wheel, where
//              JPL's Horizons puts it, and how far away
//
// and on the wall map only, a legend with the counts and adsb.fi's credit
// (their terms ask to be named), and a card with the next launch and a
// live countdown.
//
// gui/SkySceneD2D.h draws the list with Direct2D, every colour through
// night vision. tests/sky_scene.cpp checks it and, with --dump, writes it
// out for tools/sky_mockup.py, which is how docs/images/phase213 was drawn:
// the mock-ups are this code's output, not a painting of it.
//
// Pure: no Windows. tests/sky_scene.cpp gates it.
// ============================================================

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "SkyChart.h"    // CompassDir: East right, as every other mark on the map
#include "SkyGlyphs.h"

namespace raduk::sky::scene {

using glyph::P2;

struct Rgba { float r = 0, g = 0, b = 0, a = 1; };
inline Rgba Hex(uint32_t rgb, float a = 1.0f) {
    return { ((rgb >> 16) & 0xFF) / 255.0f, ((rgb >> 8) & 0xFF) / 255.0f, (rgb & 0xFF) / 255.0f, a };
}
inline Rgba Mix(Rgba x, Rgba y, float t) {
    return { x.r + (y.r - x.r) * t, x.g + (y.g - x.g) * t, x.b + (y.b - x.b) * t, x.a + (y.a - x.a) * t };
}
inline Rgba Alpha(Rgba c, float a) { c.a = a; return c; }

// Text styles, as a multiple of the map's own label size (which follows
// the window's height, so a 4K wall gets 4K type).
enum class Font { Label, LabelBold, Small, Data, Hero };
inline float FontScale(Font f) {
    switch (f) {
    case Font::Label:     return 1.00f;
    case Font::LabelBold: return 1.08f;
    case Font::Small:     return 0.80f;
    case Font::Data:      return 0.85f;
    case Font::Hero:      return 1.90f;
    }
    return 1.0f;
}
inline const char* FontName(Font f) {
    switch (f) {
    case Font::Label: return "label"; case Font::LabelBold: return "labelbold";
    case Font::Small: return "small"; case Font::Data: return "data"; case Font::Hero: return "hero";
    }
    return "?";
}
// A rough width for laying out a card: condensed Barlow is narrow, Space
// Mono is a fixed 0.6 em.
inline float TextWidth(const std::string& s, Font f, float fontPx) {
    const float em = fontPx * FontScale(f);
    const bool mono = f == Font::Data || f == Font::Hero;
    size_t n = 0;
    for (unsigned char c : s) if ((c & 0xC0) != 0x80) ++n;   // UTF-8 characters
    return (float)n * em * (mono ? 0.60f : 0.44f);
}

struct Stop { float pos = 0; Rgba c; };

struct Item {
    enum class Type { Radial, Circle, Line, Glyph, Text, Panel };
    Type  type = Type::Circle;
    float x = 0, y = 0, r = 0;      // centre and radius; a line's start; a panel's corner
    float x2 = 0, y2 = 0;           // a line's end; a panel's width and height
    float w = 1.0f;                 // stroke width
    bool  fill = false, dashed = false, clipToSky = false;
    Rgba  c;                        // stroke or fill; a text's colour
    std::vector<Stop> stops;        // Radial
    // Glyph
    glyph::Kind kind = glyph::Kind::Aircraft;
    float scale = 1.0f, heading = 0.0f, stretch = 1.0f;
    Rgba  body, panel, dark, accent, flame, outline;
    // Text
    std::string text;
    Font  font = Font::Label;
    int   align = 0;                // 0 left, 1 centre, 2 right of x
};

// A label for the map's own placer (gui/SkyMapWindow.h FlushLabels), which
// keeps labels off each other by priority (lower wins).
struct Label { std::string text; float x = 0, y = 0; Rgba c; int priority = 3; };

struct Box { float l = 0, t = 0, r = 0, b = 0; };

struct Scene {
    std::vector<Item>  under;   // before the stars
    std::vector<Item>  over;    // after the planets
    std::vector<Item>  top;     // last of all: the compass letters, never hidden
    std::vector<Label> labels;
    std::vector<Box>   marks;   // where the glyphs are: labels keep off them too
};

// ── Palette ──────────────────────────────────────────────────

namespace pal {
constexpr uint32_t Bezel   = 0x14171C;
constexpr uint32_t Line    = 0x2B2E33;
constexpr uint32_t Accent  = 0x8FA7C4;
constexpr uint32_t Dim     = 0x8E9096;
constexpr uint32_t Text    = 0xE2E2DF;
constexpr uint32_t Amber   = 0xD9A441;
constexpr uint32_t Green   = 0x7DB38E;
constexpr uint32_t Plane   = 0xF4EEE2;
constexpr uint32_t Trail   = 0xDCE6F2;
constexpr uint32_t SatBody = 0xD8E3EE;
constexpr uint32_t SatWing = 0x3D7BD9;
constexpr uint32_t IssWing = 0xD9A441;
constexpr uint32_t SatDark = 0x5D6B7A;
constexpr uint32_t Rocket  = 0xC3C9D2;
constexpr uint32_t RocketB = 0x6B7380;
constexpr uint32_t Flame   = 0xFF9A3C;
constexpr uint32_t Car     = 0xD8262E;
constexpr uint32_t Glass   = 0x22303F;
constexpr uint32_t Tyre    = 0x18191C;
constexpr uint32_t Helmet  = 0xF4F4F4;
constexpr uint32_t Void    = 0x0C0D0F;
} // namespace pal

// The sky inside the horizon, zenith to rim, from the Sun's altitude:
// deep night below -18, the astronomical, nautical and civil twilights,
// then day. Interpolated so dusk is a slow fade, not four steps.
struct SkyColours { Rgba zenith, rim; };
inline SkyColours SkyFor(double sunAltDeg) {
    struct K { double alt; uint32_t z, r; };
    static const K k[] = {
        { -90, 0x04060B, 0x0A1120 }, { -18, 0x05070E, 0x0D1628 }, { -12, 0x071026, 0x1A2A4D },
        {  -6, 0x0D1D45, 0x34507E }, {   0, 0x1D3C78, 0x6E8FBF }, {  10, 0x2C5BA0, 0x9EC0E6 },
        {  90, 0x2C5BA0, 0x9EC0E6 },
    };
    const double a = std::max(-90.0, std::min(90.0, sunAltDeg));
    for (size_t i = 0; i + 1 < sizeof(k) / sizeof(k[0]); ++i) {
        if (a <= k[i + 1].alt) {
            const float t = (float)((a - k[i].alt) / (k[i + 1].alt - k[i].alt));
            return { Mix(Hex(k[i].z), Hex(k[i + 1].z), t), Mix(Hex(k[i].r), Hex(k[i + 1].r), t) };
        }
    }
    return { Hex(0x2C5BA0), Hex(0x9EC0E6) };
}

// How strong the warm glow on the Sun's side is: none in full night or
// full day, most just after sunset.
inline float SunGlow(double sunAltDeg) {
    if (sunAltDeg <= -18.0 || sunAltDeg >= 8.0) return 0.0f;
    if (sunAltDeg <= -3.0) return (float)(0.45 * (sunAltDeg + 18.0) / 15.0);
    return (float)(0.45 * (8.0 - sunAltDeg) / 11.0);
}

// ── What goes on it ──────────────────────────────────────────

struct Frame {
    float w = 0, h = 0;            // the drawing area under the caption
    float cx = 0, cy = 0, R = 0;   // the horizon circle
    float fontPx = 14.0f;
    bool  allSky = true;           // false when zoomed: no bezel, no glow
    double sunAltDeg = -30.0;
    float sunX = 0, sunY = 0;      // the Sun, or the rim below it, on screen
    bool  showcase = false;        // the wall map: legend and launch card
    float statusH = 0;             // the status lines' height at the bottom
};

struct PlaneMark {
    std::string label;             // flight, else registration, else hex
    float x = 0, y = 0, heading = 0;
    double altFt = NAN;
    std::vector<P2> trail;         // screen points, oldest first
    bool nearScope = false;
};

struct SatView {
    std::string name;
    float x = 0, y = 0, nx = 0, ny = 0;
    bool lit = false, rocket = false, iss = false;
};

struct CarMark {
    bool has = false;
    float x = 0, y = 0, heading = 0;
    bool above = true;             // false: drawn at the rim below it, faded
    double distAu = 0;
};

struct LaunchMark {
    float x = 0, y = 0, heading = 0;   // on the rim, pointing up into the sky
    std::string where;                 // "Vandenberg"
    std::string countdown;             // "T-03:12:05"
    bool liftoff = false;
};

// The telescope at the centre of the dome: the observer's place in an
// overhead, planetarium view, with the zenith straight above it. Drawn in
// the whole-sky view only, pointing where the mount points.
struct TelescopeMark {
    bool  has = false;              // whole-sky view
    bool  pointing = false;         // the mount's position is known
    float tx = 0, ty = 0;           // where it points, on screen
    double altDeg = 45, azDeg = 0;
};

struct LaunchCard {
    bool has = false;
    std::string countdown, name, sub, seen;
    bool liftoff = false, soon = false;    // soon: within the hour
};

struct Counts {
    int planes = 0, sats = 0, satsLit = 0, rocketBodies = 0;
    bool flightsOn = false;
    std::string flightCredit;          // "adsb.fi"
    bool roadster = false; double roadsterAu = 0;
};

// ── Builders ─────────────────────────────────────────────────

namespace detail {

inline Item Circle(float x, float y, float r, Rgba c, bool fill, float w = 1.0f) {
    Item i; i.type = Item::Type::Circle; i.x = x; i.y = y; i.r = r; i.c = c; i.fill = fill; i.w = w;
    return i;
}
inline Item Line(float x0, float y0, float x1, float y1, Rgba c, float w, bool dashed = false) {
    Item i; i.type = Item::Type::Line; i.x = x0; i.y = y0; i.x2 = x1; i.y2 = y1; i.c = c; i.w = w; i.dashed = dashed;
    return i;
}
inline Item Text(float x, float y, std::string s, Font f, Rgba c, int align = 0) {
    Item i; i.type = Item::Type::Text; i.x = x; i.y = y; i.text = std::move(s); i.font = f; i.c = c; i.align = align;
    return i;
}
inline Item Glyph(glyph::Kind k, float x, float y, float scale, float heading, Rgba body, Rgba panel,
                  Rgba dark, Rgba accent, Rgba flame, Rgba outline, float w) {
    Item i; i.type = Item::Type::Glyph; i.kind = k; i.x = x; i.y = y; i.scale = scale; i.heading = heading;
    i.body = body; i.panel = panel; i.dark = dark; i.accent = accent; i.flame = flame; i.outline = outline; i.w = w;
    return i;
}
inline Item Panel(float x, float y, float w, float h, Rgba fill, Rgba edge) {
    Item i; i.type = Item::Type::Panel; i.x = x; i.y = y; i.x2 = w; i.y2 = h; i.c = fill; i.body = edge;
    i.r = 6.0f; i.w = 1.0f;
    return i;
}

} // namespace detail

// The sky, the bezel and the rings: drawn before the stars.
inline void BuildUnder(const Frame& f, Scene& s) {
    using namespace detail;
    auto& v = s.under;
    const SkyColours sky = SkyFor(f.sunAltDeg);
    if (f.allSky) {
        Item g; g.type = Item::Type::Radial; g.x = f.cx; g.y = f.cy; g.r = f.R;
        g.stops = { { 0.0f, sky.zenith }, { 0.62f, Mix(sky.zenith, sky.rim, 0.45f) }, { 1.0f, sky.rim } };
        v.push_back(g);
        const float glow = SunGlow(f.sunAltDeg);
        if (glow > 0.01f) {
            Item h; h.type = Item::Type::Radial; h.x = f.sunX; h.y = f.sunY; h.r = f.R * 0.95f; h.clipToSky = true;
            h.stops = { { 0.0f, Hex(0xFF9A4D, glow) }, { 0.45f, Hex(0xE0704A, glow * 0.45f) },
                        { 1.0f, Hex(0x8A4A6A, 0.0f) } };
            v.push_back(h);
        }
        // The bezel: a band outside the horizon, a bright line on it.
        const float bz = std::max(6.0f, f.fontPx * 0.55f);
        v.push_back(Circle(f.cx, f.cy, f.R + bz * 0.5f, Hex(pal::Bezel, 0.95f), false, bz));
        v.push_back(Circle(f.cx, f.cy, f.R + bz, Hex(pal::Line, 0.9f), false, 1.0f));
        // Azimuth ticks, inside the rim: every 5, longer at 15, longest at 45.
        for (int az = 0; az < 360; az += 5) {
            const bool major = az % 45 == 0, mid = az % 15 == 0;
            const float len = (major ? 1.0f : mid ? 0.62f : 0.32f) * f.fontPx * 0.75f;
            float ux = 0, uy = 0;
            CompassDir(az, ux, uy);
            v.push_back(Line(f.cx + ux * f.R, f.cy + uy * f.R, f.cx + ux * (f.R - len), f.cy + uy * (f.R - len),
                             Hex(major ? pal::Accent : pal::Dim, major ? 0.85f : 0.45f), major ? 1.4f : 1.0f));
        }
        // The compass points inside the rim, where the bezel leaves them
        // room: N, E, S, W bold, the intercardinals small.
        static const struct { int az; const char* t; } ic[] = {
            {0, "N"}, {45, "NE"}, {90, "E"}, {135, "SE"}, {180, "S"}, {225, "SW"}, {270, "W"}, {315, "NW"} };
        for (const auto& p : ic) {
            float ux = 0, uy = 0;
            CompassDir(p.az, ux, uy);
            const bool card = p.az % 90 == 0;
            const float rr = f.R - f.fontPx * (card ? 1.85f : 1.75f);
            const Font ft = card ? Font::LabelBold : Font::Small;
            // On the top layer, so an aircraft passing the rim never hides
            // a compass point, and marked so no label is put over one.
            const float tx = f.cx + ux * rr, ty = f.cy + uy * rr - f.fontPx * FontScale(ft) * 0.62f;
            const float hw = TextWidth(p.t, ft, f.fontPx) * 0.5f + 2.0f;
            s.top.push_back(Text(tx, ty, p.t, ft, card ? Hex(pal::Accent, 0.95f) : Hex(pal::Dim, 0.75f), 1));
            s.marks.push_back({ tx - hw, ty, tx + hw, ty + f.fontPx * FontScale(ft) * 1.2f });
        }
        // Dashed altitude rings, named on the north line.
        for (int alt : { 30, 60 }) {
            const float rr = (90.0f - alt) / 90.0f * f.R;
            Item c = Circle(f.cx, f.cy, rr, Hex(pal::Accent, 0.22f), false, 1.0f);
            c.dashed = true;
            v.push_back(c);
            char b[8]; std::snprintf(b, sizeof(b), "%d\xC2\xB0", alt);
            v.push_back(Text(f.cx + 4.0f, f.cy - rr + 2.0f, b, Font::Small, Hex(pal::Accent, 0.45f)));
        }
        v.push_back(Circle(f.cx, f.cy, f.R, Hex(pal::Accent, 0.55f), false, 1.5f));
    }
}

inline Rgba Wing(bool iss) { return Hex(iss ? pal::IssWing : pal::SatWing, 0.95f); }

// What flies, and the wall map's legend and launch card: after the planets.
inline void BuildOver(const Frame& f, const std::vector<PlaneMark>& planes, const std::vector<SatView>& sats,
                      const CarMark& car, const std::vector<LaunchMark>& launches, const LaunchCard& card,
                      const Counts& n, Scene& s, const TelescopeMark& scope = TelescopeMark()) {
    using namespace detail;
    using glyph::Kind;
    auto& v = s.over;
    const float k = f.fontPx / 14.0f;            // 1.0 in a 616 px tall window
    const Rgba outline = Hex(pal::Void, 0.85f);
    const Rgba none = Hex(0, 0.0f);
    auto mark = [&](float x, float y, float r) { s.marks.push_back({ x - r, y - r, x + r, y + r }); };

    // Satellites first: they are the most and the smallest.
    for (const auto& t : sats) {
        if (!t.lit) {
            v.push_back(Circle(t.x, t.y, 1.8f * k, Hex(pal::SatDark, 0.55f), true));
            continue;
        }
        v.push_back(Line(t.x, t.y, t.nx, t.ny, Hex(t.rocket ? pal::Rocket : pal::SatBody, 0.45f), 1.0f, true));
        const float hd = glyph::HeadingToward(t.x, t.y, t.nx, t.ny);
        if (t.rocket) {
            mark(t.x, t.y, f.fontPx * 0.45f);
            v.push_back(Glyph(Kind::RocketBody, t.x, t.y, f.fontPx * 0.50f, hd, Hex(pal::Rocket), none, none,
                              Hex(pal::RocketB), none, outline, 0.8f));
            s.labels.push_back({ t.name, t.x + f.fontPx * 0.6f, t.y - f.fontPx * 0.45f, Hex(pal::Rocket, 0.8f), 4 });
        } else {
            const float sc = f.fontPx * (t.iss ? 0.95f : 0.55f);
            mark(t.x, t.y, sc * 0.9f);
            if (t.iss) v.push_back(Circle(t.x, t.y, sc * 1.6f, Hex(pal::IssWing, 0.16f), true));
            v.push_back(Glyph(Kind::Satellite, t.x, t.y, sc, hd, Hex(pal::SatBody), Wing(t.iss), none, none,
                              none, outline, 0.8f));
            s.labels.push_back({ t.iss ? std::string("ISS") : t.name, t.x + sc + 3.0f, t.y - f.fontPx * 0.45f,
                                 t.iss ? Hex(pal::IssWing) : Hex(0x9FE8FF, 0.85f), t.iss ? 1 : 3 });
        }
    }

    // The telescope at the centre, where the observer stands: a dashed
    // beam out to where it points, and the tube turned that way,
    // shortened by the altitude as it is seen from overhead.
    if (scope.has && f.allSky) {
        const float sc = f.fontPx * 1.9f;
        const Rgba live = Hex(pal::Green, scope.pointing ? 0.95f : 0.35f);
        float hd = 0.0f;
        if (scope.pointing) {
            hd = glyph::HeadingToward(f.cx, f.cy, scope.tx, scope.ty);
            if (std::hypot(scope.tx - f.cx, scope.ty - f.cy) > sc * 1.2f)
                v.push_back(Line(f.cx, f.cy, scope.tx, scope.ty, Alpha(live, 0.55f), 1.4f * k, true));
        }
        v.push_back(Circle(f.cx, f.cy, sc * 1.15f, Hex(pal::Green, 0.10f), true));
        v.push_back(Circle(f.cx, f.cy, sc * 1.15f, Alpha(live, 0.6f), false, 1.2f));
        v.push_back(Circle(f.cx, f.cy, sc * 0.42f, Hex(0x1A1C20, 0.95f), true));     // the tripod head
        const float stretch = scope.pointing
            ? (float)std::max(0.45, std::cos(scope.altDeg * 3.14159265358979323846 / 180.0)) : 1.0f;
        Item g = Glyph(Kind::Telescope, f.cx, f.cy, sc, hd, Hex(0xB8C0CC, scope.pointing ? 1.0f : 0.6f), none,
                       Hex(0x2A2E35), Alpha(live, 1.0f), none, Hex(pal::Void, 0.9f), 1.0f);
        g.stretch = stretch;
        v.push_back(g);
        mark(f.cx, f.cy, sc * 1.15f);
    }

    // A launch near enough to see: on the horizon at the pad's bearing.
    for (const auto& L : launches) {
        const float sc = f.fontPx * 0.95f;
        mark(L.x, L.y, sc * 0.9f);
        if (L.liftoff) v.push_back(Circle(L.x, L.y, sc * 2.2f, Hex(pal::Flame, 0.22f), true));
        v.push_back(Glyph(L.liftoff ? Kind::Rocket : Kind::RocketBody, L.x, L.y, sc, L.heading,
                          Hex(0xEDEFF3), none, none, Hex(L.liftoff ? pal::Amber : 0xC23B3B), Hex(pal::Flame),
                          outline, 1.0f));
        std::string t = L.liftoff ? "LIFTOFF " + L.countdown + "  " + L.where : L.where + "  " + L.countdown;
        s.labels.push_back({ t, L.x + sc + 4.0f, L.y - f.fontPx * 0.5f, Hex(L.liftoff ? pal::Flame : pal::Amber), 0 });
    }

    // The Tesla.
    if (car.has) {
        const float sc = f.fontPx * 0.95f;
        const float a = car.above ? 1.0f : 0.38f;
        mark(car.x, car.y, sc * 0.9f);
        v.push_back(Circle(car.x, car.y, sc * 1.9f, Hex(pal::Car, 0.16f * a), true));
        v.push_back(Glyph(Kind::Car, car.x, car.y, sc, car.heading, Hex(pal::Car, a), Hex(pal::Glass, a),
                          Hex(pal::Tyre, a), Hex(pal::Helmet, a), none, Alpha(outline, 0.85f * a), 0.9f));
        char b[96];
        if (car.above) std::snprintf(b, sizeof(b), "Tesla Roadster  %.2f AU", car.distAu);
        else           std::snprintf(b, sizeof(b), "Tesla Roadster  %.2f AU (below horizon)", car.distAu);
        s.labels.push_back({ b, car.x + sc + 4.0f, car.y - f.fontPx * 0.5f, Hex(0xF07A7F, car.above ? 0.95f : 0.5f), 1 });
    }

    // Aircraft last, on top: they are near and they matter to a recording.
    for (const auto& p : planes) {
        const size_t m = p.trail.size();
        for (size_t i = 1; i < m; ++i) {
            const float t = (float)i / (float)m;
            v.push_back(Line(p.trail[i - 1].x, p.trail[i - 1].y, p.trail[i].x, p.trail[i].y,
                             Hex(pal::Trail, 0.55f * t * t), 2.4f * k));
        }
        const float sc = f.fontPx * 0.95f;
        mark(p.x, p.y, sc * 0.95f);
        if (p.nearScope) v.push_back(Circle(p.x, p.y, sc * 1.55f, Hex(pal::Amber, 0.9f), false, 1.6f));
        v.push_back(Glyph(Kind::Aircraft, p.x, p.y, sc, p.heading, Hex(pal::Plane), none, none, none, none,
                          outline, 0.9f));
        // Navigation lights: red on the left wingtip, green on the right.
        const P2 L = glyph::Place({ -0.97f, 0.18f }, p.x, p.y, sc, p.heading);
        const P2 R = glyph::Place({  0.97f, 0.18f }, p.x, p.y, sc, p.heading);
        v.push_back(Circle(L.x, L.y, 1.7f * k, Hex(0xFF3B3B), true));
        v.push_back(Circle(R.x, R.y, 1.7f * k, Hex(0x3BFF7A), true));
        std::string t = p.label;
        if (std::isfinite(p.altFt)) {
            const long ft = (long)std::lround(p.altFt / 100.0) * 100;
            char b[32];
            if (ft >= 1000) std::snprintf(b, sizeof(b), "  %ld,%03ld ft", ft / 1000, ft % 1000);
            else            std::snprintf(b, sizeof(b), "  %ld ft", ft);
            t += b;
        }
        if (p.nearScope) t = "NEAR SCOPE  " + t;
        s.labels.push_back({ t, p.x + sc + 4.0f, p.y - f.fontPx * 0.5f,
                             p.nearScope ? Hex(pal::Amber) : Hex(0xFFF3DD, 0.95f), p.nearScope ? 0 : 1 });
    }

    if (!f.showcase) return;
    const float pad = f.fontPx * 0.7f;

    // The legend, lower left above the status lines.
    {
        struct Row { Kind k; std::string t; Rgba b, p, d, a; };
        char b0[64], b1[64], b2[64], b3[64];
        if (n.flightsOn) std::snprintf(b0, sizeof(b0), "Aircraft  %d", n.planes);
        else             std::snprintf(b0, sizeof(b0), "Aircraft  feed down");
        std::snprintf(b1, sizeof(b1), "Satellites  %d (%d sunlit)", n.sats, n.satsLit);
        std::snprintf(b2, sizeof(b2), "Rocket bodies  %d", n.rocketBodies);
        if (n.roadster) std::snprintf(b3, sizeof(b3), "Tesla Roadster  %.2f AU", n.roadsterAu);
        else            std::snprintf(b3, sizeof(b3), "Tesla Roadster  not yet fetched");
        const std::vector<Row> rows = {
            { Kind::Aircraft, b0, Hex(pal::Plane), none, none, none },
            { Kind::Satellite, b1, Hex(pal::SatBody), Wing(false), none, none },
            { Kind::RocketBody, b2, Hex(pal::Rocket), none, none, Hex(pal::RocketB) },
            { Kind::Car, b3, Hex(pal::Car), Hex(pal::Glass), Hex(pal::Tyre), Hex(pal::Helmet) },
        };
        const float rowH = f.fontPx * 1.45f;
        const std::string credit = n.flightCredit.empty() ? "" : "Aircraft data: " + n.flightCredit;
        float tw = 0;
        for (const auto& r : rows) tw = std::max(tw, TextWidth(r.t, Font::Label, f.fontPx));
        tw = std::max(tw, TextWidth(credit, Font::Small, f.fontPx));
        const float w = pad * 2 + f.fontPx * 2.0f + tw;
        const float h = pad * 2 + rowH * rows.size() + (credit.empty() ? 0.0f : f.fontPx * 1.1f);
        const float x0 = pad, y0 = f.h - f.statusH - h - pad * 0.6f;
        v.push_back(Panel(x0, y0, w, h, Hex(0x121316, 0.86f), Hex(pal::Line, 0.95f)));
        for (size_t i = 0; i < rows.size(); ++i) {
            const auto& r = rows[i];
            const float gy = y0 + pad + rowH * (i + 0.5f);
            v.push_back(Glyph(r.k, x0 + pad + f.fontPx * 0.7f, gy, f.fontPx * 0.62f,
                              r.k == Kind::Satellite ? 1.5708f : r.k == Kind::Aircraft ? 0.785f : 0.0f,
                              r.b, r.p, r.d, r.a, none, outline, 0.8f));
            v.push_back(Text(x0 + pad + f.fontPx * 1.8f, gy - f.fontPx * 0.62f, r.t, Font::Label, Hex(pal::Text, 0.92f)));
        }
        if (!credit.empty())
            v.push_back(Text(x0 + pad, y0 + h - pad - f.fontPx * 0.95f, credit, Font::Small, Hex(pal::Dim, 0.9f)));
    }

    // The next launch, upper right.
    if (card.has) {
        const float w = std::max({ TextWidth(card.countdown, Font::Hero, f.fontPx), TextWidth(card.name, Font::Label, f.fontPx),
                                   TextWidth(card.sub, Font::Small, f.fontPx), TextWidth(card.seen, Font::Small, f.fontPx),
                                   f.fontPx * 11.0f }) + pad * 2;
        const float h = pad * 2 + f.fontPx * (1.2f + 2.3f + 1.25f + 1.05f + 1.05f);
        const float x0 = f.w - w - pad, y0 = pad;
        v.push_back(Panel(x0, y0, w, h, Hex(0x121316, 0.88f), Hex(card.liftoff ? pal::Flame : pal::Line, 0.95f)));
        float y = y0 + pad;
        v.push_back(Text(x0 + pad, y, card.liftoff ? "LIFTOFF" : "NEXT LAUNCH", Font::LabelBold,
                         Hex(card.liftoff ? pal::Flame : pal::Accent)));
        v.push_back(Glyph(card.liftoff ? Kind::Rocket : Kind::RocketBody, x0 + w - pad - f.fontPx * 0.5f,
                          y + f.fontPx * 0.9f, f.fontPx * 0.8f, 0.0f, Hex(0xEDEFF3), none, none, Hex(0xC23B3B),
                          Hex(pal::Flame), outline, 0.8f));
        y += f.fontPx * 1.2f;
        v.push_back(Text(x0 + pad, y, card.countdown, Font::Hero,
                         Hex(card.liftoff ? pal::Flame : card.soon ? pal::Amber : pal::Text)));
        y += f.fontPx * 2.3f;
        v.push_back(Text(x0 + pad, y, card.name, Font::Label, Hex(pal::Text, 0.95f)));
        y += f.fontPx * 1.25f;
        v.push_back(Text(x0 + pad, y, card.sub, Font::Small, Hex(pal::Dim)));
        y += f.fontPx * 1.05f;
        v.push_back(Text(x0 + pad, y, card.seen, Font::Small, Hex(pal::Dim)));
    }
}

// ── Where the dome sits ──────────────────────────────────────
//
// The horizon circle is centred in the space above the two status lines,
// not in the whole window, so the lines never run across the dome's rim.
inline float FooterH(float fontPx) { return 2.0f * (fontPx * 0.8f + 6.0f) + 4.0f; }
inline void DomeGeometry(float w, float h, float fontPx, float& cx, float& cy, float& R) {
    cx = w * 0.5f;
    cy = std::max(40.0f, (h - FooterH(fontPx)) * 0.5f);
    R  = std::max(20.0f, std::min(cx, cy) - 20.0f);
}

// ── Labels kept off each other ───────────────────────────────
//
// The map names a lot at once: planets, aircraft, satellites, the car, a
// launch. Each label is tried where it was asked for (right of its mark),
// then above and below, then on the left of the mark, then further up and
// down; the first spot that is on screen and clear of the labels already
// placed and of the panels (the site block, the legend, the launch card,
// the status lines) wins. Most important first (lower priority). A
// priority-0 label (a planet, a launch, NEAR SCOPE) is always drawn, in
// its own spot if nothing is clear; any other with no clear spot is left
// out and named on hover instead.
inline bool Overlap(const Box& a, const Box& b) { return a.l < b.r && b.l < a.r && a.t < b.b && b.t < a.b; }

// The same estimate the map has always used: Barlow Condensed averages
// about 0.45 of its size per character.
inline Box LabelBox(const std::string& text, float x, float y, float fontPx) {
    int chars = 0;
    for (unsigned char c : text) if ((c & 0xC0) != 0x80) ++chars;
    return { x, y, x + chars * fontPx * 0.45f + 2.0f, y + fontPx * 1.05f };
}

struct Placed { size_t idx = 0; float x = 0, y = 0; bool moved = false; };

inline std::vector<Placed> PlaceLabels(const std::vector<Label>& in, float fontPx, float w, float h,
                                       const std::vector<Box>& keepOut) {
    std::vector<size_t> order(in.size());
    for (size_t i = 0; i < in.size(); ++i) order[i] = i;
    std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) { return in[a].priority < in[b].priority; });
    std::vector<Box> taken = keepOut;
    std::vector<Placed> out;
    const float lh = fontPx * 1.05f, gap = fontPx * 0.9f;
    for (size_t i : order) {
        const Label& L = in[i];
        const Box b0 = LabelBox(L.text, L.x, L.y, fontPx);
        const float bw = b0.r - b0.l;
        const float left = L.x - bw - 2.0f * gap;
        const float cand[8][2] = { { L.x, L.y }, { L.x, L.y - lh }, { L.x, L.y + lh }, { left, L.y },
                                   { left, L.y - lh }, { left, L.y + lh }, { L.x, L.y - 2 * lh }, { L.x, L.y + 2 * lh } };
        bool done = false;
        for (int c = 0; c < 8 && !done; ++c) {
            const Box b = LabelBox(L.text, cand[c][0], cand[c][1], fontPx);
            if (b.l < 0 || b.t < 0 || b.r > w || b.b > h) continue;
            bool hit = false;
            for (const auto& t : taken) if (Overlap(b, t)) { hit = true; break; }
            if (hit) continue;
            taken.push_back(b);
            out.push_back({ i, cand[c][0], cand[c][1], c != 0 });
            done = true;
        }
        if (!done && L.priority == 0) {   // always named, even where it must overlap
            taken.push_back(b0);
            out.push_back({ i, L.x, L.y, false });
        }
    }
    return out;
}

// A moved label gets a faint leader line back to its mark, so it is never
// read as naming whatever it now sits beside. The mark is taken to be just
// left of where the label was asked for (every caller puts its label a
// glyph's width to the right of its mark).
inline bool LeaderLine(const Label& asked, const Placed& p, float fontPx, float& x0, float& y0, float& x1, float& y1) {
    if (!p.moved) return false;
    x0 = asked.x - fontPx * 0.6f;
    y0 = asked.y + fontPx * 0.55f;
    const Box b = LabelBox(asked.text, p.x, p.y, fontPx);
    x1 = std::max(b.l, std::min(x0, b.r));
    y1 = std::max(b.t, std::min(y0, b.b));
    return std::hypot(x1 - x0, y1 - y0) > fontPx * 0.8f;
}

// How often the map may redraw. 1 s as before; 2 s while recording, so it
// takes even less of the UI thread then; and twice that again if the last
// draw itself was slow, so a slow card or a 4K wall backs off on its own.
inline int RedrawIntervalMs(bool recording, double lastDrawMs) {
    int ms = recording ? 2000 : 1000;
    if (lastDrawMs > 25.0) ms *= 2;
    return ms;
}

} // namespace raduk::sky::scene
