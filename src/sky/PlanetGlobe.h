#pragma once
// ============================================================
// PlanetGlobe.h -- phase 213.0: the planets as small lit globes
//
// The owner, 2026-12-20, of the Sky Map: "Add the globes" (planets as
// small lit globes floating above the dome, with their phase, Saturn's
// rings, Jupiter's bands and a soft shadow). The Moon and the Sun too.
//
// Each body is drawn once into a small sprite, on the CPU, and the map
// keeps it: a sphere lit from the Sun's side by its real phase angle (so
// Venus is a crescent when it is one and the Moon shows its phase), with
// limb darkening, a soft terminator, a thin glow at the edge and a soft
// shadow below and to the right that lifts it off the sky. Jupiter has
// its belts and zones, Saturn its rings (C, B, Cassini's gap and A, the
// far half behind the ball and the near half in front), Mars darker
// markings, the Moon its maria, the Sun a limb-darkened disc in a glow.
//
// What is real and what is a picture. The phase angle and the side the
// light comes from are real (sky/SkyObject.h PlanetPhaseAt for the
// planets, the Moon's phase for the Moon, the Sun's place on the map for
// the side). The belts, the markings and the maria are a likeness, not a
// map of that night's face, and they are drawn level on the screen.
// Saturn's rings are drawn at a fixed, modest opening (kRingOpening), not
// at the night's tilt, which is near edge-on in these years.
//
// Cost: a sprite is rendered only when its size, phase (3 degree steps)
// or light direction (6 degree steps) changes, so a planet costs one
// bitmap draw a frame. A whole set at 4K renders in a few ms
// (tests/sky_scene.cpp times it).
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

constexpr float kRingOpening = 0.20f;   // minor to major axis of the rings: about 12 degrees open

struct Sprite {
    int w = 0, h = 0;
    float ox = 0, oy = 0;           // the body's centre in the sprite
    std::vector<uint8_t> bgra;      // premultiplied, w*h*4
};

// The cache's key: what changes the picture.
struct Key {
    Body body = Body::Moon;
    int  radiusPx = 0, phaseStep = 0, angleStep = 0;
    bool nightVision = false;
    bool operator<(const Key& o) const {
        if (body != o.body) return body < o.body;
        if (radiusPx != o.radiusPx) return radiusPx < o.radiusPx;
        if (phaseStep != o.phaseStep) return phaseStep < o.phaseStep;
        if (angleStep != o.angleStep) return angleStep < o.angleStep;
        return nightVision < o.nightVision;
    }
};
inline Key MakeKey(Body b, float radiusPx, double phaseDeg, float lightAngleRad, bool nv) {
    Key k;
    k.body = b;
    k.radiusPx = (int)std::lround(radiusPx);
    k.phaseStep = (int)std::lround(std::max(0.0, std::min(180.0, phaseDeg)) / 3.0);
    double a = lightAngleRad * 180.0 / 3.14159265358979323846;
    a = std::fmod(a, 360.0); if (a < 0) a += 360.0;
    k.angleStep = (int)std::lround(a / 6.0) % 60;
    k.nightVision = nv;
    return k;
}

namespace detail {

struct C3 { float r, g, b; };
inline float Smooth(float e0, float e1, float x) {
    const float t = std::max(0.0f, std::min(1.0f, (x - e0) / (e1 - e0)));
    return t * t * (3.0f - 2.0f * t);
}
inline C3 Lerp(C3 a, C3 b, float t) { return { a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t }; }

// The surface colour at a point of the disc (nx, ny in -1..1, screen
// orientation), before lighting.
inline C3 Albedo(Body b, float nx, float ny) {
    switch (b) {
    case Body::Mercury: {
        const float n = 0.5f + 0.5f * std::sin(nx * 9.1f + 1.3f) * std::sin(ny * 7.7f + 0.4f);
        return Lerp({0.50f, 0.48f, 0.46f}, {0.68f, 0.66f, 0.63f}, n);
    }
    case Body::Venus:   return { 0.98f, 0.93f, 0.76f };
    case Body::Mars: {
        const float n = std::sin(nx * 5.3f + 0.7f) * std::sin(ny * 4.1f - 0.9f) + 0.6f * std::sin(nx * 11.0f - ny * 3.0f);
        C3 c = Lerp({0.82f, 0.40f, 0.20f}, {0.50f, 0.24f, 0.14f}, Smooth(0.35f, 0.9f, n));
        if (ny < -0.82f) c = Lerp(c, {0.95f, 0.93f, 0.92f}, Smooth(-0.82f, -0.92f, ny));   // a polar cap
        return c;
    }
    case Body::Jupiter: {
        // Belts and zones by latitude: cream zones, tan belts, the two
        // dark equatorial belts strongest.
        const float lat = ny;
        const float belts = 0.5f + 0.5f * std::sin(lat * 3.14159f * 4.6f + 0.6f);
        const float eq = std::exp(-((std::fabs(lat) - 0.22f) * (std::fabs(lat) - 0.22f)) / 0.006f);
        C3 c = Lerp({0.93f, 0.87f, 0.74f}, {0.72f, 0.55f, 0.40f}, belts * 0.55f + eq * 0.45f);
        // The Great Red Spot, a likeness in the south equatorial belt.
        const float dx = (nx - 0.28f) / 0.20f, dy = (ny - 0.30f) / 0.09f;
        if (dx * dx + dy * dy < 1.0f) c = Lerp(c, {0.78f, 0.42f, 0.30f}, 0.7f * (1.0f - (dx * dx + dy * dy)));
        return c;
    }
    case Body::Saturn: {
        const float belts = 0.5f + 0.5f * std::sin(ny * 3.14159f * 3.2f + 0.3f);
        return Lerp({0.90f, 0.82f, 0.60f}, {0.78f, 0.68f, 0.47f}, belts * 0.5f);
    }
    case Body::Uranus:  return { 0.64f, 0.88f, 0.90f };
    case Body::Neptune: {
        const float band = 0.5f + 0.5f * std::sin(ny * 6.0f);
        return Lerp({0.30f, 0.48f, 0.92f}, {0.38f, 0.58f, 0.96f}, band);
    }
    case Body::Moon: {
        // The near side's maria, as dark ovals: a likeness.
        static const float m[][3] = {
            {-0.25f, -0.35f, 0.25f}, {0.15f, -0.32f, 0.16f}, {0.30f, -0.10f, 0.18f}, {0.62f, -0.25f, 0.10f},
            {0.48f, 0.12f, 0.13f}, {-0.15f, 0.38f, 0.15f}, {-0.55f, -0.05f, 0.30f}, {0.30f, 0.30f, 0.08f},
            {-0.35f, 0.15f, 0.14f} };
        float dark = 0.0f;
        for (const auto& e : m) {
            const float dx = nx - e[0], dy = ny - e[1];
            dark = std::max(dark, 1.0f - Smooth(e[2] * 0.6f, e[2], std::sqrt(dx * dx + dy * dy)));
        }
        const float grain = 0.04f * std::sin(nx * 23.0f) * std::sin(ny * 19.0f);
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

// Saturn's ring opacity at radius rr (planet radii).
inline float RingAlpha(float rr) {
    if (rr < 1.24f || rr > 2.27f) return 0.0f;
    if (rr < 1.53f) return 0.22f;                 // C
    if (rr < 1.95f) return 0.88f;                 // B
    if (rr < 2.02f) return 0.05f;                 // Cassini's division
    return 0.62f;                                 // A
}

} // namespace detail

// lightUx, lightUy: the unit direction on screen from the body toward the
// Sun. phaseDeg: 0 full, 180 new.
inline Sprite Render(Body b, float r, double phaseDeg, float lightUx, float lightUy) {
    using namespace detail;
    Sprite s;
    r = std::max(2.0f, r);
    const bool ringed = b == Body::Saturn;
    const bool sun = b == Body::Sun;
    const float halfW = r * (ringed ? 2.35f : sun ? 2.3f : 1.45f) + 2.0f;
    const float halfH = r * (sun ? 2.3f : 1.45f) + 2.0f;
    s.w = (int)std::ceil(halfW * 2.0f);
    s.h = (int)std::ceil(halfH * 2.0f);
    s.ox = s.w * 0.5f;
    s.oy = s.h * 0.5f;
    s.bgra.assign((size_t)s.w * s.h * 4, 0);

    const double i = std::max(0.0, std::min(180.0, phaseDeg)) * 3.14159265358979323846 / 180.0;
    const float ln = std::sqrt(lightUx * lightUx + lightUy * lightUy);
    const float ux = ln > 1e-6f ? lightUx / ln : 1.0f, uy = ln > 1e-6f ? lightUy / ln : 0.0f;
    const float Lx = (float)std::sin(i) * ux, Ly = (float)std::sin(i) * uy, Lz = (float)std::cos(i);
    const C3 glow = GlowColour(b);
    const float shX = r * 0.20f, shY = r * 0.32f;    // the shadow: down and to the right

    // Two by two samples a pixel, for smooth edges.
    for (int py = 0; py < s.h; ++py) {
        for (int px = 0; px < s.w; ++px) {
            float accR = 0, accG = 0, accB = 0, accA = 0;
            for (int sy = 0; sy < 2; ++sy) for (int sx = 0; sx < 2; ++sx) {
                const float x = (px + 0.25f + 0.5f * sx - s.ox) / r;
                const float y = (py + 0.25f + 0.5f * sy - s.oy) / r;
                // Layers, back to front, each "over" the last (straight colour).
                float cr = 0, cg = 0, cb = 0, ca = 0;
                auto over = [&](float r1, float g1, float b1, float a1) {
                    const float na = a1 + ca * (1.0f - a1);
                    if (na <= 1e-6f) return;
                    cr = (r1 * a1 + cr * ca * (1.0f - a1)) / na;
                    cg = (g1 * a1 + cg * ca * (1.0f - a1)) / na;
                    cb = (b1 * a1 + cb * ca * (1.0f - a1)) / na;
                    ca = na;
                };
                const float d2 = x * x + y * y, d = std::sqrt(d2);
                if (sun) {
                    if (d > 1.0f) {
                        const float a = 0.55f * std::exp(-(d - 1.0f) * 2.6f) * (1.0f - Smooth(2.0f, 2.3f, d));
                        over(glow.r, glow.g, glow.b, a);
                    } else {
                        const float nz = std::sqrt(std::max(0.0f, 1.0f - d2));
                        const float I = 0.55f + 0.45f * nz;
                        over(1.0f * I + 0.05f, 0.90f * I, 0.55f * I, 1.0f);
                    }
                } else {
                    // The soft shadow that lifts it off the sky.
                    const float sx2 = (x * r - shX) / r, sy2 = (y * r - shY) / r;
                    // Saturn's shadow is as wide as its rings.
                    const float sd = ringed ? std::sqrt((sx2 / 2.1f) * (sx2 / 2.1f) + sy2 * sy2)
                                            : std::sqrt(sx2 * sx2 + sy2 * sy2);
                    const float sa = 0.38f * (1.0f - Smooth(0.75f, 1.25f, sd));
                    if (sa > 0.0f) over(0.0f, 0.0f, 0.0f, sa);
                    // Saturn's far rings, behind the ball.
                    auto ring = [&](bool nearHalf) {
                        if (!ringed) return;
                        if ((y >= 0.0f) != nearHalf) return;
                        const float ry = y / kRingOpening;
                        const float rr = std::sqrt(x * x + ry * ry);
                        const float a = RingAlpha(rr);
                        if (a <= 0.0f) return;
                        const float lit = 0.35f + 0.65f * (float)std::max(0.0, std::cos(i * 0.5));
                        over(0.86f * lit, 0.78f * lit, 0.62f * lit, a);
                    };
                    ring(false);
                    // The edge glow.
                    if (d > 1.0f && d < 1.22f) over(glow.r, glow.g, glow.b, 0.22f * (1.0f - (d - 1.0f) / 0.22f));
                    if (d <= 1.0f) {
                        const float nz = std::sqrt(std::max(0.0f, 1.0f - d2));
                        const float dot = x * Lx + y * Ly + nz * Lz;
                        const float lit = Smooth(-0.10f, 0.18f, dot) * (0.30f + 0.70f * std::max(0.0f, dot));
                        const float limb = 0.70f + 0.30f * nz;
                        const C3 a = Albedo(b, x, y);
                        const float k = 0.035f + 0.965f * lit * limb;   // the night side keeps a trace
                        over(a.r * k, a.g * k, a.b * k, 1.0f);
                    }
                    ring(true);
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
