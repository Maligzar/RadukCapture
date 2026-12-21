#pragma once
// ============================================================
// SkyGlyphs.h -- phase 213.0: the shapes of what flies over the map
//
// The owner, 2026-12-20: "The Sky Map should also be more high quality and
// professional looking. The external view specifically. It should have
// airplanes for when planes fly overhead and satellites and rockets and a
// car for the Tesla... makes the map more exciting and interactive".
//
// Each glyph is a few closed polygons in a unit box, seen from above with
// its nose toward -y (screen up), drawn about its centre. One part is one
// colour role, so the same shape takes the map's day palette, its night
// vision red and the mock-up's colours without a second copy:
//
//   Body   the glyph's own colour (an aircraft's white, a car's red)
//   Panel  a satellite's solar wings, a windscreen
//   Dark   wheels, a cockpit, a seam
//   Accent a band, a helmet
//   Flame  a rocket's exhaust, drawn only for a launch in flight
//
// Placed() turns a part into screen points: scale (pixels for half the
// glyph's length), heading clockwise from screen up, centre. The D2D map
// draws the same parts (gui/SkySceneD2D.h) and the mock-ups in
// docs/images/phase213 are drawn from these points (tests/sky_scene.cpp
// --dump, tools/sky_mockup.py).
//
// Pure: no Windows. tests/sky_scene.cpp gates it.
// ============================================================

#include <cmath>
#include <vector>

namespace raduk::sky::glyph {

struct P2 { float x = 0.0f, y = 0.0f; };

enum class Role { Body, Panel, Dark, Accent, Flame };

struct Part {
    Role role = Role::Body;
    std::vector<P2> pts;   // closed, in order
};

enum class Kind { Aircraft, Satellite, RocketBody, Rocket, Car, Telescope };

inline const char* KindName(Kind k) {
    switch (k) {
    case Kind::Aircraft:   return "aircraft";
    case Kind::Satellite:  return "satellite";
    case Kind::RocketBody: return "rocketbody";
    case Kind::Rocket:     return "rocket";
    case Kind::Car:        return "car";
    case Kind::Telescope:  return "telescope";
    }
    return "?";
}

inline const char* RoleName(Role r) {
    switch (r) {
    case Role::Body:   return "body";
    case Role::Panel:  return "panel";
    case Role::Dark:   return "dark";
    case Role::Accent: return "accent";
    case Role::Flame:  return "flame";
    }
    return "?";
}

namespace detail {

inline Part Rect(Role r, float x0, float y0, float x1, float y1) {
    return { r, { {x0, y0}, {x1, y0}, {x1, y1}, {x0, y1} } };
}

// A shape given by its right half (x >= 0, nose first, tail last on the
// axis), mirrored into a whole outline.
inline Part Mirror(Role r, std::vector<P2> right) {
    Part p{ r, right };
    for (int i = (int)right.size() - 1; i >= 0; --i) {
        if (right[i].x == 0.0f) continue;   // the axis points are not doubled
        p.pts.push_back({ -right[i].x, right[i].y });
    }
    return p;
}

inline std::vector<Part> MakeAircraft() {
    // Swept wings, a tailplane: an airliner from below, as a person
    // under it sees one. 1.0 nose to tail, about 1.0 across the wings.
    return { Mirror(Role::Body, {
        {0.00f, -1.00f}, {0.07f, -0.92f}, {0.09f, -0.30f}, {0.98f, 0.12f},
        {0.98f,  0.24f}, {0.09f,  0.08f}, {0.07f,  0.62f}, {0.36f, 0.84f},
        {0.36f,  0.94f}, {0.04f,  0.88f}, {0.00f,  0.92f} }) };
}

inline std::vector<Part> MakeSatellite() {
    // Two solar wings either side of the bus, across the direction of
    // flight, and an antenna on its leading face.
    return {
        Rect(Role::Panel, -1.00f, -0.20f, -0.36f, 0.20f),
        Rect(Role::Panel,  0.36f, -0.20f,  1.00f, 0.20f),
        Rect(Role::Body,  -0.36f, -0.04f,  0.36f, 0.04f),
        Rect(Role::Body,  -0.22f, -0.34f,  0.22f, 0.34f),
        { Role::Body, { {0.0f, -0.34f}, {0.14f, -0.56f}, {-0.14f, -0.56f} } },
    };
}

inline std::vector<Part> MakeRocket(bool flame) {
    std::vector<Part> v = { Mirror(Role::Body, {
        {0.00f, -1.00f}, {0.13f, -0.78f}, {0.16f, -0.50f}, {0.16f, 0.55f},
        {0.38f,  0.86f}, {0.38f,  0.96f}, {0.14f,  0.82f}, {0.12f, 0.90f},
        {0.00f,  0.90f} }) };
    v.push_back(Rect(Role::Accent, -0.16f, -0.42f, 0.16f, -0.32f));
    if (flame)
        v.push_back({ Role::Flame, { {-0.11f, 0.92f}, {0.11f, 0.92f}, {0.05f, 1.18f},
                                     {0.0f, 1.42f}, {-0.05f, 1.18f} } });
    return v;
}

inline std::vector<Part> MakeCar() {
    // A two-seat roadster from above, top down: four wheels, the red
    // body, the windscreen, the open cockpit, and a white helmet in the
    // driver's seat.
    std::vector<Part> v = {
        Rect(Role::Dark,  0.40f, -0.80f,  0.56f, -0.46f),
        Rect(Role::Dark, -0.56f, -0.80f, -0.40f, -0.46f),
        Rect(Role::Dark,  0.40f,  0.48f,  0.56f,  0.82f),
        Rect(Role::Dark, -0.56f,  0.48f, -0.40f,  0.82f),
        Mirror(Role::Body, {
            {0.00f, -1.00f}, {0.30f, -0.97f}, {0.44f, -0.85f}, {0.48f, -0.55f},
            {0.45f,  0.00f}, {0.48f,  0.60f}, {0.44f,  0.90f}, {0.30f,  1.00f},
            {0.00f,  1.00f} }),
        { Role::Panel, { {-0.36f, -0.44f}, {0.36f, -0.44f}, {0.30f, -0.20f}, {-0.30f, -0.20f} } },
        Rect(Role::Dark, -0.30f, -0.16f, 0.30f, 0.30f),
    };
    // The helmet: an octagon in the left seat (the Roadster is a
    // left-hand drive, and Starman sits in it).
    Part h{ Role::Accent, {} };
    for (int i = 0; i < 8; ++i) {
        const float a = (float)i * 0.785398163f;
        h.pts.push_back({ -0.15f + 0.10f * std::cos(a), 0.02f + 0.10f * std::sin(a) });
    }
    v.push_back(h);
    return v;
}

inline std::vector<Part> MakeTelescope() {
    // The telescope at the centre of the dome, seen from straight above:
    // the fork arm and the tube on it, its corrector end toward where it
    // points (-y). The map squashes it along its length by the cosine of
    // the altitude, so it shortens as the scope rises toward the zenith,
    // as a tube seen from above does.
    return {
        Rect(Role::Dark,   0.24f, -0.22f,  0.40f,  0.30f),    // the fork arm
        Rect(Role::Body,  -0.22f, -0.86f,  0.22f,  0.42f),    // the tube
        Rect(Role::Accent,-0.26f, -1.00f,  0.26f, -0.84f),    // the corrector cell
        Rect(Role::Dark,  -0.12f,  0.42f,  0.12f,  0.60f),    // the visual back
    };
}

} // namespace detail

// The parts of a glyph, in the order to draw them (back to front).
inline const std::vector<Part>& Parts(Kind k) {
    static const std::vector<Part> air = detail::MakeAircraft();
    static const std::vector<Part> sat = detail::MakeSatellite();
    static const std::vector<Part> rb  = detail::MakeRocket(false);
    static const std::vector<Part> rk  = detail::MakeRocket(true);
    static const std::vector<Part> car = detail::MakeCar();
    static const std::vector<Part> tel = detail::MakeTelescope();
    switch (k) {
    case Kind::Aircraft:   return air;
    case Kind::Satellite:  return sat;
    case Kind::RocketBody: return rb;
    case Kind::Rocket:     return rk;
    case Kind::Car:        return car;
    case Kind::Telescope:  return tel;
    }
    return air;
}

// A glyph point on screen: rotate by heading (radians, clockwise from
// screen up, so the nose at -y points along it), scale, move.
// stretch scales the glyph along its length (y) before it turns: the
// telescope's foreshortening. 1 for everything else.
inline P2 Place(P2 g, float cx, float cy, float scale, float headingRad, float stretch = 1.0f) {
    const float c = std::cos(headingRad), s = std::sin(headingRad);
    const float gy = g.y * stretch;
    return { cx + scale * (g.x * c - gy * s), cy + scale * (g.x * s + gy * c) };
}

inline std::vector<P2> Placed(const Part& p, float cx, float cy, float scale, float headingRad,
                              float stretch = 1.0f) {
    std::vector<P2> out;
    out.reserve(p.pts.size());
    for (const auto& g : p.pts) out.push_back(Place(g, cx, cy, scale, headingRad, stretch));
    return out;
}

// The heading a glyph should take to point from (x0,y0) toward (x1,y1)
// on screen; fallback when the two are the same point.
inline float HeadingToward(float x0, float y0, float x1, float y1, float fallback = 0.0f) {
    const float dx = x1 - x0, dy = y1 - y0;
    if (dx * dx + dy * dy < 1e-6f) return fallback;
    return std::atan2(dx, -dy);
}

} // namespace raduk::sky::glyph
