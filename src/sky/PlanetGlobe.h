#pragma once
// ============================================================
// PlanetGlobe.h -- phase 213.0: the planets as small lit globes
//
// The owner, 2026-12-20, of the Sky Map: "Add the globes" (planets as
// small lit globes floating above the dome, with their phase, Saturn's
// rings, Jupiter's bands and a soft shadow), then "And yes real phases
// rings". The Moon and the Sun too.
//
// Each body is drawn once into a small sprite, on the CPU, and the map
// keeps it: a sphere lit from the Sun's side at its real phase angle,
// with limb darkening, a soft terminator, a thin glow at the edge and a
// soft shadow below and to the right that lifts it off the sky.
//
// What is real:
//   - the phase angle and the side the light comes from (PlanetPhaseAt for
//     the planets, the Moon's phase, the Sun's place on the map);
//   - each body's orientation: its north pole from the IAU's rotation
//     elements (PoleRaDec), turned onto the map through the map's own
//     projection at the body (SkyFrame), so the tilt toward or away from
//     us (the sub-observer latitude) and the pole's direction on the map
//     are the night's own. Saturn's rings lie in its equator, so their
//     opening is the true ring tilt B, edge-on when it is edge-on; Jupiter's
//     and Saturn's belts run along their equators, and both are flattened
//     along their poles by their real oblateness;
//   - the Moon's maria at their selenographic positions, seen through
//     the night's libration and pole angle (sky/LunarGeometry.h's body axes).
// What is a likeness: the colours and the pattern of belts, Mars's dark
// markings and Mercury's mottling, and the Sun's face. Nothing here is a
// map of that night's weather on Jupiter, so no Great Red Spot is drawn.
//
// Cost: a sprite is rendered only when its size, phase (3 degree steps),
// light direction (6 degree steps) or orientation (a few degrees) changes,
// so a planet costs one bitmap draw a frame. A whole set at 4K renders in
// a few ms (tests/sky_scene.cpp times it).
//
// Pixels are B8G8R8A8, premultiplied, which Direct2D takes as it is.
// Pure: no Windows. tests/sky_scene.cpp gates it.
// ============================================================

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace raduk::sky::globe {

enum class Body { Mercury, Venus, Mars, Jupiter, Saturn, Uranus, Neptune, Moon, Sun };

inline bool BodyFromName(const std::string& n, Body& b) {
    static const struct { const char* n; Body b; } k[] = {
        {"Mercury", Body::Mercury}, {"Venus", Body::Venus}, {"Mars", Body::Mars}, {"Jupiter", Body::Jupiter},
        {"Saturn", Body::Saturn}, {"Uranus", Body::Uranus}, {"Neptune", Body::Neptune}, {"Moon", Body::Moon},
        {"Sun", Body::Sun} };
    for (const auto& e : k) if (n == e.n) { b = e.b; return true; }
    return false;
}

// The globe's radius in pixels at the map's 14 px label size; the map
// scales it with its labels, so a 4K wall gets bigger globes.
inline float BaseRadius(Body b) {
    switch (b) {
    case Body::Mercury: return 4.5f;  case Body::Venus:   return 7.0f;
    case Body::Mars:    return 6.0f;  case Body::Jupiter: return 11.0f;
    case Body::Saturn:  return 9.0f;  case Body::Uranus:  return 5.5f;
    case Body::Neptune: return 5.5f;  case Body::Moon:    return 14.0f;
    case Body::Sun:     return 15.0f;
    }
    return 6.0f;
}

// Flattening (equatorial minus polar, over equatorial).
inline float Oblateness(Body b) {
    return b == Body::Saturn ? 0.098f : b == Body::Jupiter ? 0.065f : b == Body::Uranus ? 0.023f
         : b == Body::Neptune ? 0.017f : 0.0f;
}

// ── Orientation ──────────────────────────────────────────────

struct V3 { double x = 0, y = 0, z = 0; };
inline double Dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V3 FromRaDec(double raDeg, double decDeg) {
    const double k = 3.14159265358979323846 / 180.0;
    return { std::cos(decDeg * k) * std::cos(raDeg * k), std::cos(decDeg * k) * std::sin(raDeg * k), std::sin(decDeg * k) };
}

// The north pole of each body's rotation (J2000), from the IAU Working
// Group on Cartographic Coordinates and Rotational Elements (2009 report,
// leading terms; T in Julian centuries from J2000). The Moon's comes from
// sky/LunarGeometry.h instead.
inline bool PoleRaDec(Body b, double jd, double& raDeg, double& decDeg) {
    const double T = (jd - 2451545.0) / 36525.0;
    switch (b) {
    case Body::Mercury: raDeg = 281.0097 - 0.0328 * T; decDeg = 61.4143 - 0.0049 * T; return true;
    case Body::Venus:   raDeg = 272.76;                decDeg = 67.16;                return true;
    case Body::Mars:    raDeg = 317.68143 - 0.1061 * T; decDeg = 52.88650 - 0.0609 * T; return true;
    case Body::Jupiter: raDeg = 268.056595 - 0.006499 * T; decDeg = 64.495303 + 0.002413 * T; return true;
    case Body::Saturn:  raDeg = 40.589 - 0.036 * T;    decDeg = 83.537 - 0.004 * T;   return true;
    case Body::Uranus:  raDeg = 257.311;               decDeg = -15.175;              return true;
    case Body::Neptune: raDeg = 299.36;                decDeg = 43.46;                return true;
    case Body::Sun:     raDeg = 286.13;                decDeg = 63.87;                return true;
    case Body::Moon:    return false;
    }
    return false;
}

// The sub-observer latitude: how far the body's north pole is tipped
// toward us. For Saturn it is the rings' opening, B.
inline double SubObserverLatDeg(double raHours, double decDeg, double poleRaDeg, double poleDecDeg) {
    const V3 d = FromRaDec(raHours * 15.0, decDeg), p = FromRaDec(poleRaDeg, poleDecDeg);
    const double s = std::max(-1.0, std::min(1.0, -Dot(p, d)));
    return std::asin(s) * 180.0 / 3.14159265358979323846;
}

// The map at a body: the screen directions (unit, y down) of the sky's
// north and east there, measured by the map's own projection. The map
// is drawn as the ground lies seen from above, so east may be either side
// of north; the frame carries that, and so the globes are mirrored with
// the sky.
struct SkyFrame { float nx = 0, ny = -1, ex = 1, ey = 0; };

// A body axis in the sprite's frame: x right, y down, z toward the viewer.
struct A3 { float x = 0, y = -1, z = 0; };

inline A3 ToSprite(V3 v, double raHours, double decDeg, const SkyFrame& f) {
    const double k = 3.14159265358979323846 / 180.0;
    const double a = raHours * 15.0 * k, d = decDeg * k;
    const V3 D = FromRaDec(raHours * 15.0, decDeg);
    const V3 E{ -std::sin(a), std::cos(a), 0.0 };
    const V3 N{ -std::sin(d) * std::cos(a), -std::sin(d) * std::sin(a), std::cos(d) };
    const double ce = Dot(v, E), cn = Dot(v, N), cz = -Dot(v, D);
    A3 o;
    o.x = (float)(ce * f.ex + cn * f.nx);
    o.y = (float)(ce * f.ey + cn * f.ny);
    o.z = (float)cz;
    return o;
}

struct Axes {
    A3 pole;                 // the north pole
    A3 meridian, east;       // longitude 0 and 90 E on the equator: the Moon only
    bool hasMeridian = false;
};

// A planet's axes from its pole.
inline Axes PlanetAxes(Body b, double jd, double raHours, double decDeg, const SkyFrame& f) {
    Axes ax;
    double pr = 0, pd = 90;
    if (!PoleRaDec(b, jd, pr, pd)) return ax;
    ax.pole = ToSprite(FromRaDec(pr, pd), raHours, decDeg, f);
    return ax;
}

// The Moon's axes from its own body vectors (equatorial, from
// sky/LunarGeometry.h LunarView: axisX to longitude 0, axisY to 90 E,
// axisZ north).
inline Axes MoonAxes(V3 axisX, V3 axisY, V3 axisZ, double raHours, double decDeg, const SkyFrame& f) {
    Axes ax;
    ax.pole = ToSprite(axisZ, raHours, decDeg, f);
    ax.meridian = ToSprite(axisX, raHours, decDeg, f);
    ax.east = ToSprite(axisY, raHours, decDeg, f);
    ax.hasMeridian = true;
    return ax;
}

// ── The sprite and its cache key ─────────────────────────────

struct Sprite {
    int w = 0, h = 0;
    float ox = 0, oy = 0;           // the body's centre in the sprite
    std::vector<uint8_t> bgra;      // premultiplied, w*h*4
};

struct Key {
    Body body = Body::Moon;
    int  radiusPx = 0, phaseStep = 0, angleStep = 0;
    int  o1 = 0, o2 = 0, o3 = 0, o4 = 0;   // orientation, in steps
    bool nightVision = false;
    bool operator<(const Key& o) const {
        const int a[] = { (int)body, radiusPx, phaseStep, angleStep, o1, o2, o3, o4, nightVision ? 1 : 0 };
        const int b[] = { (int)o.body, o.radiusPx, o.phaseStep, o.angleStep, o.o1, o.o2, o.o3, o.o4, o.nightVision ? 1 : 0 };
        for (int i = 0; i < 9; ++i) if (a[i] != b[i]) return a[i] < b[i];
        return false;
    }
};

namespace detail {
inline int AngleStep(double rad, double stepDeg) {
    double a = rad * 180.0 / 3.14159265358979323846;
    a = std::fmod(a, 360.0); if (a < 0) a += 360.0;
    return (int)std::lround(a / stepDeg) % (int)std::lround(360.0 / stepDeg);
}
inline double Asin(float v) { return std::asin(std::max(-1.0f, std::min(1.0f, v))) * 180.0 / 3.14159265358979323846; }
} // namespace detail

// The steps a sprite is drawn from, so a cached picture is exactly its
// key's: the pole's direction on the map in 4 degree steps and its tilt
// toward us in 0.25 degree steps (Saturn's rings), the Moon's meridian in
// 2 degree steps.
inline Key MakeKey(Body b, float radiusPx, double phaseDeg, float lightAngleRad, const Axes& ax, bool nv) {
    Key k;
    k.body = b;
    k.radiusPx = (int)std::lround(radiusPx);
    k.phaseStep = (int)std::lround(std::max(0.0, std::min(180.0, phaseDeg)) / 3.0);
    k.angleStep = detail::AngleStep(lightAngleRad, 6.0);
    k.o1 = detail::AngleStep(std::atan2(ax.pole.y, ax.pole.x), 4.0);
    k.o2 = (int)std::lround(detail::Asin(ax.pole.z) / 0.25);
    if (ax.hasMeridian) {
        k.o3 = detail::AngleStep(std::atan2(ax.meridian.y, ax.meridian.x), 2.0);
        k.o4 = (int)std::lround(detail::Asin(ax.meridian.z) / 1.0);
    }
    k.nightVision = nv;
    return k;
}

// Axes rebuilt from a key's steps: what the sprite is drawn with.
inline Axes AxesFromKey(const Key& k, const Axes& exact) {
    const double r = 3.14159265358979323846 / 180.0;
    Axes ax = exact;
    const double pa = k.o1 * 4.0 * r, tilt = k.o2 * 0.25 * r;
    ax.pole = { (float)(std::cos(tilt) * std::cos(pa)), (float)(std::cos(tilt) * std::sin(pa)), (float)std::sin(tilt) };
    if (exact.hasMeridian) {
        const double ma = k.o3 * 2.0 * r, mt = k.o4 * 1.0 * r;
        A3 m{ (float)(std::cos(mt) * std::cos(ma)), (float)(std::cos(mt) * std::sin(ma)), (float)std::sin(mt) };
        // Square to the pole; east with the exact frame's handedness (the
        // map may be mirrored).
        const float d = m.x * ax.pole.x + m.y * ax.pole.y + m.z * ax.pole.z;
        m = { m.x - d * ax.pole.x, m.y - d * ax.pole.y, m.z - d * ax.pole.z };
        const float ml = std::sqrt(m.x * m.x + m.y * m.y + m.z * m.z);
        if (ml > 1e-6f) { m.x /= ml; m.y /= ml; m.z /= ml; }
        A3 e{ ax.pole.y * m.z - ax.pole.z * m.y, ax.pole.z * m.x - ax.pole.x * m.z, ax.pole.x * m.y - ax.pole.y * m.x };
        if (exact.east.x * e.x + exact.east.y * e.y + exact.east.z * e.z < 0) { e.x = -e.x; e.y = -e.y; e.z = -e.z; }
        ax.meridian = m; ax.east = e;
    }
    return ax;
}

namespace detail {

struct C3 { float r, g, b; };
inline float Smooth(float e0, float e1, float x) {
    const float t = std::max(0.0f, std::min(1.0f, (x - e0) / (e1 - e0)));
    return t * t * (3.0f - 2.0f * t);
}
inline C3 Lerp(C3 a, C3 b, float t) { return { a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t }; }

// The Moon's maria: selenographic latitude and longitude (east +) of each
// centre and its angular radius on the Moon, in degrees (half the
// published diameter over the Moon's 1737 km radius). Procellarum and
// Frigoris are long and are drawn as a few round patches each.
struct Mare { float lat, lon, rad; };
inline const std::vector<Mare>& Maria() {
    static const std::vector<Mare> m = {
        { 32.8f, -15.6f, 19.0f },  // Imbrium
        { 28.0f,  17.5f, 11.7f },  // Serenitatis
        {  8.5f,  31.4f, 14.4f },  // Tranquillitatis
        { 17.0f,  59.1f,  9.2f },  // Crisium
        { -7.8f,  51.3f, 15.0f },  // Fecunditatis
        {-15.2f,  35.5f,  5.5f },  // Nectaris
        {-21.3f, -16.6f, 11.8f },  // Nubium
        {-24.4f, -38.6f,  6.4f },  // Humorum
        { 13.3f,   3.6f,  4.0f },  // Vaporum
        { -3.6f, -17.5f,  6.0f },  // Cognitum
        { 18.4f, -57.4f, 16.0f },  // Procellarum (north)
        {  2.0f, -50.0f, 14.0f },  // Procellarum (centre)
        { -8.0f, -38.0f, 10.0f },  // Procellarum (south)
        { 56.0f,   1.4f,  6.0f },  // Frigoris
        { 57.0f, -25.0f,  5.5f },  // Frigoris (west)
        { 54.0f,  22.0f,  5.0f },  // Frigoris (east)
    };
    return m;
}

// The surface colour, before lighting. latDeg from the body's own pole;
// lonDeg for the Moon (hasLon); sx, sy the point on the disc, for the
// textures that are a likeness.
inline C3 Albedo(Body b, float sinLat, float latDeg, float lonDeg, bool hasLon, float sx, float sy) {
    switch (b) {
    case Body::Mercury: {
        const float n = 0.5f + 0.5f * std::sin(sx * 9.1f + 1.3f) * std::sin(sy * 7.7f + 0.4f);
        return Lerp({0.50f, 0.48f, 0.46f}, {0.68f, 0.66f, 0.63f}, n);
    }
    case Body::Venus:   return { 0.98f, 0.93f, 0.76f };
    case Body::Mars: {
        const float n = std::sin(sx * 5.3f + 0.7f) * std::sin(sy * 4.1f - 0.9f) + 0.6f * std::sin(sx * 11.0f - sy * 3.0f);
        C3 c = Lerp({0.82f, 0.40f, 0.20f}, {0.50f, 0.24f, 0.14f}, Smooth(0.35f, 0.9f, n));
        if (std::fabs(latDeg) > 72.0f) c = Lerp(c, {0.95f, 0.93f, 0.92f}, Smooth(72.0f, 78.0f, std::fabs(latDeg)));
        return c;
    }
    case Body::Jupiter: {
        // Zones and belts along the equator; the two equatorial belts darkest.
        const float belts = 0.5f + 0.5f * std::sin(-sinLat * 3.14159f * 4.6f + 0.6f);
        const float eq = std::exp(-((std::fabs(sinLat) - 0.22f) * (std::fabs(sinLat) - 0.22f)) / 0.006f);
        return Lerp({0.93f, 0.87f, 0.74f}, {0.72f, 0.55f, 0.40f}, belts * 0.55f + eq * 0.45f);
    }
    case Body::Saturn: {
        const float belts = 0.5f + 0.5f * std::sin(-sinLat * 3.14159f * 3.2f + 0.3f);
        return Lerp({0.90f, 0.82f, 0.60f}, {0.78f, 0.68f, 0.47f}, belts * 0.5f);
    }
    case Body::Uranus:  return { 0.64f, 0.88f, 0.90f };
    case Body::Neptune: {
        const float band = 0.5f + 0.5f * std::sin(sinLat * 6.0f);
        return Lerp({0.30f, 0.48f, 0.92f}, {0.38f, 0.58f, 0.96f}, band);
    }
    case Body::Moon: {
        float dark = 0.0f;
        if (hasLon) {
            const double k = 3.14159265358979323846 / 180.0;
            const double sl = std::sin(latDeg * k), cl = std::cos(latDeg * k);
            for (const auto& m : Maria()) {
                const double c = sl * std::sin(m.lat * k) + cl * std::cos(m.lat * k) * std::cos((lonDeg - m.lon) * k);
                const float ang = (float)(std::acos(std::max(-1.0, std::min(1.0, c))) / k);
                dark = std::max(dark, 1.0f - Smooth(m.rad * 0.7f, m.rad * 1.05f, ang));
            }
        }
        const float grain = 0.04f * std::sin(sx * 23.0f) * std::sin(sy * 19.0f);
        return Lerp({0.80f + grain, 0.79f + grain, 0.77f + grain}, {0.47f, 0.47f, 0.48f}, dark * 0.85f);
    }
    case Body::Sun: return { 1.0f, 0.90f, 0.55f };
    }
    return { 0.7f, 0.7f, 0.7f };
}

inline C3 GlowColour(Body b) {
    switch (b) {
    case Body::Venus:   return { 1.0f, 0.95f, 0.75f };
    case Body::Mars:    return { 1.0f, 0.55f, 0.35f };
    case Body::Jupiter: return { 1.0f, 0.88f, 0.65f };
    case Body::Saturn:  return { 0.95f, 0.85f, 0.60f };
    case Body::Uranus:  return { 0.60f, 0.95f, 1.0f };
    case Body::Neptune: return { 0.45f, 0.65f, 1.0f };
    case Body::Sun:     return { 1.0f, 0.78f, 0.30f };
    default:            return { 0.85f, 0.88f, 0.95f };
    }
}

// Saturn's rings' opacity at radius rr (Saturn's equatorial radii): the
// C ring, the B ring, Cassini's division, the A ring.
inline float RingAlpha(float rr) {
    if (rr < 1.24f || rr > 2.27f) return 0.0f;
    if (rr < 1.53f) return 0.22f;
    if (rr < 1.95f) return 0.88f;
    if (rr < 2.02f) return 0.05f;
    return 0.62f;
}

} // namespace detail

// lightUx, lightUy: the unit direction on screen from the body toward the
// Sun. phaseDeg: 0 full, 180 new. ax: the body's axes in the sprite frame.
inline Sprite Render(Body b, float r, double phaseDeg, float lightUx, float lightUy, const Axes& ax = Axes()) {
    using namespace detail;
    Sprite s;
    r = std::max(2.0f, r);
    const bool ringed = b == Body::Saturn;
    const bool sun = b == Body::Sun;
    const float half = r * (ringed ? 2.35f : sun ? 2.3f : 1.45f) + 2.0f;
    s.w = s.h = (int)std::ceil(half * 2.0f);
    s.ox = s.w * 0.5f;
    s.oy = s.h * 0.5f;
    s.bgra.assign((size_t)s.w * s.h * 4, 0);

    const double i = std::max(0.0, std::min(180.0, phaseDeg)) * 3.14159265358979323846 / 180.0;
    const float ln = std::sqrt(lightUx * lightUx + lightUy * lightUy);
    const float ux = ln > 1e-6f ? lightUx / ln : 1.0f, uy = ln > 1e-6f ? lightUy / ln : 0.0f;
    const float Lx = (float)std::sin(i) * ux, Ly = (float)std::sin(i) * uy, Lz = (float)std::cos(i);
    const C3 glow = GlowColour(b);
    const float shX = r * 0.20f, shY = r * 0.32f;    // the shadow: down and to the right
    const A3 P = ax.pole;
    const float pl = std::sqrt(P.x * P.x + P.y * P.y);   // the pole's length on the screen
    const float ppx = pl > 1e-4f ? P.x / pl : 0.0f, ppy = pl > 1e-4f ? P.y / pl : -1.0f;
    const float flat = Oblateness(b) * pl * pl;          // seen pole-on, round
    const float ringT = 0.6f / r;                        // edge-on rings: about a pixel thick
    const float ringLit = 0.35f + 0.65f * (float)std::max(0.0, std::cos(i * 0.5));

    for (int py = 0; py < s.h; ++py) {
        for (int px = 0; px < s.w; ++px) {
            float accR = 0, accG = 0, accB = 0, accA = 0;
            for (int sy = 0; sy < 2; ++sy) for (int sx = 0; sx < 2; ++sx) {
                const float x = (px + 0.25f + 0.5f * sx - s.ox) / r;
                const float y = (py + 0.25f + 0.5f * sy - s.oy) / r;
                float cr = 0, cg = 0, cb = 0, ca = 0;
                auto over = [&](float r1, float g1, float b1, float a1) {
                    const float na = a1 + ca * (1.0f - a1);
                    if (na <= 1e-6f) return;
                    cr = (r1 * a1 + cr * ca * (1.0f - a1)) / na;
                    cg = (g1 * a1 + cg * ca * (1.0f - a1)) / na;
                    cb = (b1 * a1 + cb * ca * (1.0f - a1)) / na;
                    ca = na;
                };
                if (sun) {
                    const float d2 = x * x + y * y, d = std::sqrt(d2);
                    if (d > 1.0f) {
                        over(glow.r, glow.g, glow.b, 0.55f * std::exp(-(d - 1.0f) * 2.6f) * (1.0f - Smooth(2.0f, 2.3f, d)));
                    } else {
                        const float I = 0.55f + 0.45f * std::sqrt(std::max(0.0f, 1.0f - d2));
                        over(1.0f * I + 0.05f, 0.90f * I, 0.55f * I, 1.0f);
                    }
                } else {
                    // The ball, flattened along its pole: the along-pole part
                    // is stretched back to a unit sphere.
                    const float along = x * ppx + y * ppy;
                    const float st = 1.0f / (1.0f - flat) - 1.0f;
                    const float bx = x + along * st * ppx, by = y + along * st * ppy;
                    const float d2 = bx * bx + by * by, d = std::sqrt(d2);
                    const float ballZ = d <= 1.0f ? std::sqrt(std::max(0.0f, 1.0f - d2)) : -9.0f;

                    // The soft shadow that lifts it off the sky.
                    const float sx2 = (x * r - shX) / r, sy2 = (y * r - shY) / r;
                    const float sd = ringed ? std::sqrt((sx2 / 2.1f) * (sx2 / 2.1f) + sy2 * sy2)
                                            : std::sqrt(sx2 * sx2 + sy2 * sy2);
                    const float sa = 0.38f * (1.0f - Smooth(0.75f, 1.25f, sd));
                    if (sa > 0.0f) over(0.0f, 0.0f, 0.0f, sa);

                    // Saturn's rings lie in its equator: where this pixel's
                    // line of sight meets that plane, and whether the point is
                    // in front of the ball or behind it.
                    float ringA = 0.0f, ringZ = 0.0f;
                    if (ringed) {
                        const float pd = x * P.x + y * P.y;
                        if (std::fabs(P.z) > 0.02f) {
                            ringZ = -pd / P.z;
                            ringA = RingAlpha(std::sqrt(x * x + y * y + ringZ * ringZ));
                        } else {
                            const float off = std::fabs(pd) / std::max(pl, 1e-4f);   // edge-on: a thin line
                            if (off < ringT) {
                                ringA = RingAlpha(std::sqrt(std::max(0.0f, x * x + y * y - off * off))) * (1.0f - off / ringT);
                                ringZ = 0.0f;
                            }
                        }
                    }
                    if (ringA > 0.0f && ringZ < ballZ) over(0.86f * ringLit, 0.78f * ringLit, 0.62f * ringLit, ringA);
                    if (d > 1.0f && d < 1.22f) over(glow.r, glow.g, glow.b, 0.22f * (1.0f - (d - 1.0f) / 0.22f));
                    if (d <= 1.0f) {
                        const float nz = ballZ;
                        const float dot = bx * Lx + by * Ly + nz * Lz;
                        const float lightK = Smooth(-0.10f, 0.18f, dot) * (0.30f + 0.70f * std::max(0.0f, dot));
                        const float limb = 0.70f + 0.30f * nz;
                        const float sinLat = std::max(-1.0f, std::min(1.0f, bx * P.x + by * P.y + nz * P.z));
                        const float latDeg = std::asin(sinLat) * 57.2957795f;
                        float lonDeg = 0.0f;
                        if (ax.hasMeridian) {
                            const float m = bx * ax.meridian.x + by * ax.meridian.y + nz * ax.meridian.z;
                            const float e = bx * ax.east.x + by * ax.east.y + nz * ax.east.z;
                            lonDeg = std::atan2(e, m) * 57.2957795f;
                        }
                        const C3 a = Albedo(b, sinLat, latDeg, lonDeg, ax.hasMeridian, bx, by);
                        const float k = 0.035f + 0.965f * lightK * limb;   // the night side keeps a trace
                        over(a.r * k, a.g * k, a.b * k, 1.0f);
                    }
                    if (ringA > 0.0f && ringZ >= ballZ) over(0.86f * ringLit, 0.78f * ringLit, 0.62f * ringLit, ringA);
                }
                accR += cr * ca; accG += cg * ca; accB += cb * ca; accA += ca;
            }
            uint8_t* p = &s.bgra[((size_t)py * s.w + px) * 4];
            auto to8 = [](float v) { return (uint8_t)std::lround(std::max(0.0f, std::min(1.0f, v)) * 255.0f); };
            p[0] = to8(accB * 0.25f); p[1] = to8(accG * 0.25f); p[2] = to8(accR * 0.25f); p[3] = to8(accA * 0.25f);
        }
    }
    return s;
}

} // namespace raduk::sky::globe
