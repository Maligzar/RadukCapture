#pragma once
// ============================================================
// Raster3D.h -- phase 212.0: the telemetry deck's 3D, on the CPU
//
// The owner, 2026-12-20: "The external temp focus and other telemetry
// panels that I display on the monitor need to be combined now into one
// telemetry panel. It should be high quality with 3d graphics since it does
// not compete with anything else for resources."
//
// It is drawn here, in plain C++, and not on the graphics card, on purpose.
// The card already does the capture's work (gpu/GPUDebayer.h runs the
// debayer as a D3D11 compute shader, and the preview draws through it), so
// a 3D telemetry screen on the same card would be the one thing that DID
// compete with capture: a frame queued behind a 4K debayer is a frame late.
// A small z-buffered rasteriser on a background thread at a low priority,
// with a frame rate and a resolution the deck lowers while recording
// (core/DeckBudget.h), costs a measured few milliseconds of one core and
// nothing of the card but one bitmap copy. And because it is plain C++, the
// bench tests reach every pixel of it (tests/telemetry_deck.cpp), and the
// mock-ups in docs/images/phase212 are drawn by this same code.
//
// What it does: perspective camera, triangles with a colour per corner
// (Gouraud), a depth buffer, alpha for glass and curtains, anti-aliased
// lines of any width that respect depth, soft glowing dots, a vertical
// gradient background. Pixels are B8G8R8A8 premultiplied, which is the
// format Direct2D takes without conversion.
// ============================================================

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace raduk::core::r3d {

struct V3 {
    float x = 0.0f, y = 0.0f, z = 0.0f;
};
inline V3 operator+(V3 a, V3 b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; }
inline V3 operator-(V3 a, V3 b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
inline V3 operator*(V3 a, float k) { return { a.x * k, a.y * k, a.z * k }; }
inline float Dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V3 Cross(V3 a, V3 b) { return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }
inline float Len(V3 a) { return std::sqrt(Dot(a, a)); }
inline V3 Norm(V3 a) { const float l = Len(a); return l > 1e-9f ? a * (1.0f / l) : V3{ 0, 1, 0 }; }

// A colour, straight (not premultiplied), 0..1.
struct Rgba {
    float r = 0.0f, g = 0.0f, b = 0.0f, a = 1.0f;
};
inline Rgba FromRgb(uint32_t rgb, float a = 1.0f) {
    return { ((rgb >> 16) & 0xFF) / 255.0f, ((rgb >> 8) & 0xFF) / 255.0f, (rgb & 0xFF) / 255.0f, a };
}
inline Rgba Mix(Rgba a, Rgba b, float t) {
    return { a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t };
}
inline Rgba Scale(Rgba c, float k) { return { c.r * k, c.g * k, c.b * k, c.a }; }
inline Rgba WithA(Rgba c, float a) { c.a = a; return c; }

// Lambert with an ambient floor: the light is a direction, the normal a
// surface's. Two-sided, because a curtain is seen from both faces.
inline Rgba Shade(Rgba base, V3 normal, V3 light, float ambient = 0.35f) {
    const float d = std::fabs(Dot(Norm(normal), Norm(light)));
    const float k = ambient + (1.0f - ambient) * d;
    return { (std::min)(1.0f, base.r * k), (std::min)(1.0f, base.g * k), (std::min)(1.0f, base.b * k), base.a };
}

// Column vectors, row-major storage: p' = M p.
struct Mat4 {
    float m[16] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };
};
inline Mat4 Mul(const Mat4& a, const Mat4& b) {
    Mat4 r;
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 4; ++j) {
            float s = 0.0f;
            for (int k = 0; k < 4; ++k) s += a.m[i * 4 + k] * b.m[k * 4 + j];
            r.m[i * 4 + j] = s;
        }
    return r;
}
inline Mat4 LookAt(V3 eye, V3 target, V3 up) {
    const V3 f = Norm(target - eye);
    const V3 s = Norm(Cross(f, up));
    const V3 u = Cross(s, f);
    Mat4 r;
    r.m[0] = s.x;  r.m[1] = s.y;  r.m[2] = s.z;  r.m[3] = -Dot(s, eye);
    r.m[4] = u.x;  r.m[5] = u.y;  r.m[6] = u.z;  r.m[7] = -Dot(u, eye);
    r.m[8] = -f.x; r.m[9] = -f.y; r.m[10] = -f.z; r.m[11] = Dot(f, eye);
    return r;
}
// Depth to 0..1 (near..far), as Direct3D's.
inline Mat4 Perspective(float fovYDeg, float aspect, float zn, float zf) {
    const float t = 1.0f / std::tan(fovYDeg * 3.14159265f / 360.0f);
    Mat4 r;
    r.m[0] = t / aspect; r.m[5] = t;
    r.m[10] = zf / (zn - zf); r.m[11] = zn * zf / (zn - zf);
    r.m[14] = -1.0f; r.m[15] = 0.0f;
    return r;
}

// An orbit camera: a target, a distance, a yaw round the vertical and a
// pitch above the floor (degrees).
struct Orbit {
    V3 target{ 0, 0, 0 };
    float distance = 10.0f, yawDeg = 0.0f, pitchDeg = 25.0f, fovDeg = 35.0f;
    V3 Eye() const {
        const float y = yawDeg * 3.14159265f / 180.0f, p = pitchDeg * 3.14159265f / 180.0f;
        return target + V3{ std::sin(y) * std::cos(p), std::sin(p), std::cos(y) * std::cos(p) } * distance;
    }
    Mat4 ViewProj(float aspect) const {
        return Mul(Perspective(fovDeg, aspect, 0.1f, distance * 4.0f + 20.0f), LookAt(Eye(), target, { 0, 1, 0 }));
    }
};

// A point on the screen: pixels, and depth 0..1. ok is false behind the eye.
struct P2 {
    float x = 0.0f, y = 0.0f, z = 0.0f;
    bool ok = false;
};

class Canvas {
public:
    void Resize(int w, int h) {
        w = (std::max)(1, w); h = (std::max)(1, h);
        if (w == m_w && h == m_h) return;
        m_w = w; m_h = h;
        m_px.assign((size_t)w * h, 0xFF000000u);
        m_z.assign((size_t)w * h, 1.0f);
    }
    int W() const { return m_w; }
    int H() const { return m_h; }
    const std::vector<uint32_t>& Pixels() const { return m_px; }
    uint32_t At(int x, int y) const { return m_px[(size_t)y * m_w + x]; }
    float DepthAt(int x, int y) const { return m_z[(size_t)y * m_w + x]; }

    void SetMatrix(const Mat4& vp) { m_vp = vp; }

    // A vertical gradient, top to bottom, and the depth cleared.
    void Clear(Rgba top, Rgba bottom) {
        for (int y = 0; y < m_h; ++y) {
            const float t = m_h > 1 ? (float)y / (float)(m_h - 1) : 0.0f;
            const uint32_t c = Pack(Mix(top, bottom, t));
            std::fill(m_px.begin() + (size_t)y * m_w, m_px.begin() + (size_t)(y + 1) * m_w, c);
        }
        std::fill(m_z.begin(), m_z.end(), 1.0f);
    }

    P2 Project(V3 p) const {
        const float* m = m_vp.m;
        const float cx = m[0] * p.x + m[1] * p.y + m[2] * p.z + m[3];
        const float cy = m[4] * p.x + m[5] * p.y + m[6] * p.z + m[7];
        const float cz = m[8] * p.x + m[9] * p.y + m[10] * p.z + m[11];
        const float cw = m[12] * p.x + m[13] * p.y + m[14] * p.z + m[15];
        P2 r;
        if (cw <= 1e-4f) return r;
        r.x = (cx / cw * 0.5f + 0.5f) * (float)m_w;
        r.y = (0.5f - cy / cw * 0.5f) * (float)m_h;
        r.z = cz / cw;
        r.ok = r.z >= 0.0f && r.z <= 1.0f;
        return r;
    }

    // A triangle, a colour at each corner. zwrite false for glass: it is
    // tested against what is behind it but leaves the depth alone, so the
    // things behind it drawn later still show (draw glass last).
    void Tri(V3 a, V3 b, V3 c, Rgba ca, Rgba cb, Rgba cc, bool zwrite = true) {
        const P2 p0 = Project(a), p1 = Project(b), p2 = Project(c);
        if (!p0.ok || !p1.ok || !p2.ok) return;
        RasterTri(p0, p1, p2, ca, cb, cc, zwrite);
        ++m_tris;
    }
    void Tri(V3 a, V3 b, V3 c, Rgba col, bool zwrite = true) { Tri(a, b, c, col, col, col, zwrite); }
    void Quad(V3 a, V3 b, V3 c, V3 d, Rgba ca, Rgba cb, Rgba cc, Rgba cd, bool zwrite = true) {
        Tri(a, b, c, ca, cb, cc, zwrite);
        Tri(a, c, d, ca, cc, cd, zwrite);
    }

    // A line of a width in pixels, its edges smoothed, tested against depth
    // (with a small allowance, so a line on a surface is not lost in it).
    void Line(V3 a, V3 b, Rgba col, float width = 1.5f, bool ztest = true) {
        const P2 p0 = Project(a), p1 = Project(b);
        if (!p0.ok || !p1.ok) return;
        LinePx(p0, p1, col, width, ztest);
    }
    void LinePx(P2 p0, P2 p1, Rgba col, float width, bool ztest) {
        const float half = (std::max)(0.5f, width * 0.5f);
        const float x0 = (std::min)(p0.x, p1.x) - half - 1.0f, x1 = (std::max)(p0.x, p1.x) + half + 1.0f;
        const float y0 = (std::min)(p0.y, p1.y) - half - 1.0f, y1 = (std::max)(p0.y, p1.y) + half + 1.0f;
        const int ix0 = (std::max)(0, (int)std::floor(x0)), ix1 = (std::min)(m_w - 1, (int)std::ceil(x1));
        const int iy0 = (std::max)(0, (int)std::floor(y0)), iy1 = (std::min)(m_h - 1, (int)std::ceil(y1));
        if (ix0 > ix1 || iy0 > iy1) return;
        const float dx = p1.x - p0.x, dy = p1.y - p0.y;
        const float len2 = dx * dx + dy * dy;
        const float reach2 = (half + 0.5f) * (half + 0.5f);
        for (int y = iy0; y <= iy1; ++y) {
            for (int x = ix0; x <= ix1; ++x) {
                const float px = x + 0.5f - p0.x, py = y + 0.5f - p0.y;
                float t = len2 > 1e-6f ? (px * dx + py * dy) / len2 : 0.0f;
                t = (std::max)(0.0f, (std::min)(1.0f, t));
                const float ex = px - t * dx, ey = py - t * dy;
                const float d2 = ex * ex + ey * ey;
                if (d2 >= reach2) continue;
                const float d = std::sqrt(d2);
                const float cov = (std::max)(0.0f, (std::min)(1.0f, half + 0.5f - d));
                if (cov <= 0.0f) continue;
                const size_t i = (size_t)y * m_w + x;
                const float z = p0.z + (p1.z - p0.z) * t;
                if (ztest && z > m_z[i] + 0.002f) continue;
                Blend(i, col, col.a * cov);
            }
        }
        ++m_lines;
    }
    // A polyline; NaN points are gaps. dashOn/dashOff in segments (0: solid).
    void Polyline(const std::vector<V3>& pts, Rgba col, float width, int dashOn = 0, int dashOff = 0) {
        int seg = 0;
        for (size_t i = 1; i < pts.size(); ++i) {
            const V3 a = pts[i - 1], b = pts[i];
            if (!std::isfinite(a.y) || !std::isfinite(b.y)) { seg = 0; continue; }
            const bool on = dashOn <= 0 || (seg % (dashOn + dashOff)) < dashOn;
            ++seg;
            if (on) Line(a, b, col, width);
        }
    }

    // A soft round light: the core opaque, the halo falling off to nothing.
    void Glow(V3 p, Rgba col, float coreR, float haloR, bool ztest = true) {
        const P2 c = Project(p);
        if (!c.ok) return;
        const float R = (std::max)(coreR, haloR);
        const int ix0 = (std::max)(0, (int)(c.x - R - 1)), ix1 = (std::min)(m_w - 1, (int)(c.x + R + 1));
        const int iy0 = (std::max)(0, (int)(c.y - R - 1)), iy1 = (std::min)(m_h - 1, (int)(c.y + R + 1));
        for (int y = iy0; y <= iy1; ++y)
            for (int x = ix0; x <= ix1; ++x) {
                const float d = std::hypot(x + 0.5f - c.x, y + 0.5f - c.y);
                float a;
                if (d <= coreR) a = (std::min)(1.0f, coreR + 0.5f - d + 0.5f);
                else if (d < haloR) { const float t = 1.0f - (d - coreR) / (haloR - coreR); a = 0.45f * t * t; }
                else continue;
                const size_t i = (size_t)y * m_w + x;
                if (ztest && c.z > m_z[i] + 0.002f) continue;
                Blend(i, col, col.a * (std::min)(1.0f, a));
            }
    }

    // Night vision, after everything is drawn: each pixel to its luminance,
    // in red with a touch of green, the way gui/Theme.h's NVf tints a colour.
    void NightVision(float greenFraction) {
        for (auto& p : m_px) {
            const float b = (float)(p & 0xFF), g = (float)((p >> 8) & 0xFF), r = (float)((p >> 16) & 0xFF);
            const float lum = 0.299f * r + 0.587f * g + 0.114f * b;
            const uint32_t L = (uint32_t)(std::min)(255.0f, lum + 0.5f);
            const uint32_t G = (uint32_t)(std::min)(255.0f, lum * greenFraction + 0.5f);
            p = 0xFF000000u | (L << 16) | (G << 8);
        }
    }

    // What the last frame drew, for the bench and the [DECK] log.
    int Tris() const { return m_tris; }
    int Lines() const { return m_lines; }
    void ResetCounts() { m_tris = m_lines = 0; }

    static uint32_t Pack(Rgba c) {
        auto b8 = [](float v) { return (uint32_t)((std::max)(0.0f, (std::min)(1.0f, v)) * 255.0f + 0.5f); };
        return 0xFF000000u | (b8(c.r) << 16) | (b8(c.g) << 8) | b8(c.b);
    }

private:
    void Blend(size_t i, Rgba c, float a) {
        if (a <= 0.0f) return;
        if (a > 1.0f) a = 1.0f;
        const uint32_t d = m_px[i];
        const float db = (float)(d & 0xFF), dg = (float)((d >> 8) & 0xFF), dr = (float)((d >> 16) & 0xFF);
        const float sr = (std::min)(1.0f, (std::max)(0.0f, c.r)) * 255.0f;
        const float sg = (std::min)(1.0f, (std::max)(0.0f, c.g)) * 255.0f;
        const float sb = (std::min)(1.0f, (std::max)(0.0f, c.b)) * 255.0f;
        const uint32_t r = (uint32_t)(dr + (sr - dr) * a + 0.5f);
        const uint32_t g = (uint32_t)(dg + (sg - dg) * a + 0.5f);
        const uint32_t b = (uint32_t)(db + (sb - db) * a + 0.5f);
        m_px[i] = 0xFF000000u | (r << 16) | (g << 8) | b;
    }

    // Each barycentric weight is linear along a row, so a row's covered
    // span is solved for once (not tested pixel by pixel across the box: a
    // long thin diagonal's box is mostly empty), and the weights stepped.
    void RasterTri(P2 p0, P2 p1, P2 p2, Rgba c0, Rgba c1, Rgba c2, bool zwrite) {
        const float area = (p1.x - p0.x) * (p2.y - p0.y) - (p2.x - p0.x) * (p1.y - p0.y);
        if (std::fabs(area) < 1e-6f) return;
        const int ix0 = (std::max)(0, (int)std::floor((std::min)({ p0.x, p1.x, p2.x })));
        const int ix1 = (std::min)(m_w - 1, (int)std::ceil((std::max)({ p0.x, p1.x, p2.x })));
        const int iy0 = (std::max)(0, (int)std::floor((std::min)({ p0.y, p1.y, p2.y })));
        const int iy1 = (std::min)(m_h - 1, (int)std::ceil((std::max)({ p0.y, p1.y, p2.y })));
        if (ix0 > ix1 || iy0 > iy1) return;
        const float inv = 1.0f / area;
        // w0(px) = (C0 - px * D0) * inv at a row, likewise w1.
        const float D0 = (p2.y - p1.y) * inv, D1 = (p0.y - p2.y) * inv;
        const bool translucent = c0.a < 0.999f || c1.a < 0.999f || c2.a < 0.999f;
        for (int y = iy0; y <= iy1; ++y) {
            const float py = y + 0.5f;
            const float C0 = (p1.x * (p2.y - py) - p2.x * (p1.y - py)) * inv;
            const float C1 = (p2.x * (p0.y - py) - p0.x * (p2.y - py)) * inv;
            // w0 >= 0, w1 >= 0, w2 = 1 - w0 - w1 >= 0: each a half-line in px.
            float lo = (float)ix0 + 0.5f, hi = (float)ix1 + 0.5f;
            auto clip = [&](float C, float D) {   // C - px*D >= 0
                if (std::fabs(D) < 1e-12f) { if (C < 0.0f) hi = lo - 1.0f; return; }
                const float r = C / D;
                if (D > 0.0f) hi = (std::min)(hi, r); else lo = (std::max)(lo, r);
            };
            clip(C0, D0);
            clip(C1, D1);
            clip(1.0f - C0 - C1, -(D0 + D1));
            if (hi < lo) continue;
            const int xa = (std::max)(ix0, (int)std::ceil(lo - 0.5f - 1e-4f));
            const int xb = (std::min)(ix1, (int)std::floor(hi - 0.5f + 1e-4f));
            float w0 = C0 - (xa + 0.5f) * D0, w1 = C1 - (xa + 0.5f) * D1;
            size_t i = (size_t)y * m_w + xa;
            for (int x = xa; x <= xb; ++x, ++i, w0 -= D0, w1 -= D1) {
                const float a0 = (std::max)(0.0f, w0), a1 = (std::max)(0.0f, w1);
                const float a2 = (std::max)(0.0f, 1.0f - a0 - a1);
                const float z = a0 * p0.z + a1 * p1.z + a2 * p2.z;
                if (z > m_z[i]) continue;
                if (!translucent) {
                    m_px[i] = Pack({ a0 * c0.r + a1 * c1.r + a2 * c2.r, a0 * c0.g + a1 * c1.g + a2 * c2.g,
                                     a0 * c0.b + a1 * c1.b + a2 * c2.b, 1.0f });
                } else {
                    const Rgba c{ a0 * c0.r + a1 * c1.r + a2 * c2.r, a0 * c0.g + a1 * c1.g + a2 * c2.g,
                                  a0 * c0.b + a1 * c1.b + a2 * c2.b, a0 * c0.a + a1 * c1.a + a2 * c2.a };
                    Blend(i, c, c.a);
                }
                if (zwrite) m_z[i] = z;
            }
        }
    }

    int m_w = 0, m_h = 0;
    std::vector<uint32_t> m_px;
    std::vector<float> m_z;
    Mat4 m_vp;
    int m_tris = 0, m_lines = 0;
};

// The canvas at its render size scaled to a display size, smoothly
// (bilinear): the deck renders small while recording and shows it full.
// Used by the bench and the mock-ups; the window lets Direct2D do this.
inline std::vector<uint32_t> Upscale(const Canvas& c, int w, int h) {
    std::vector<uint32_t> out((size_t)w * h);
    const int sw = c.W(), sh = c.H();
    for (int y = 0; y < h; ++y) {
        const float fy = (std::max)(0.0f, (y + 0.5f) * sh / h - 0.5f);
        const int y0 = (std::min)(sh - 1, (int)fy), y1 = (std::min)(sh - 1, y0 + 1);
        const float ty = fy - y0;
        for (int x = 0; x < w; ++x) {
            const float fx = (std::max)(0.0f, (x + 0.5f) * sw / w - 0.5f);
            const int x0 = (std::min)(sw - 1, (int)fx), x1 = (std::min)(sw - 1, x0 + 1);
            const float tx = fx - x0;
            uint32_t r = 0xFF000000u;
            for (int sh8 = 0; sh8 < 24; sh8 += 8) {
                auto ch = [&](int xx, int yy) { return (float)((c.At(xx, yy) >> sh8) & 0xFF); };
                const float top = ch(x0, y0) + (ch(x1, y0) - ch(x0, y0)) * tx;
                const float bot = ch(x0, y1) + (ch(x1, y1) - ch(x0, y1)) * tx;
                r |= ((uint32_t)(top + (bot - top) * ty + 0.5f) & 0xFF) << sh8;
            }
            out[(size_t)y * w + x] = r;
        }
    }
    return out;
}

}  // namespace raduk::core::r3d
