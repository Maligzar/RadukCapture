#pragma once
// Phase 216: a made-up Moon for tests/moon_register.cpp and
// tests/moon_anchor.cpp. An albedo map the WAC map's size, with seas and a
// few thousand craters stamped on it, so the tests need no file and no
// WIC; and 3840x2160 frames drawn from it at the rig's 0.203"/px.
#include "sky/MoonRegister.h"

#include <algorithm>
#include <cmath>
#include <random>
#include <vector>

using namespace raduk::sky;

static const int AW = 4096, AH = 2048;
inline std::vector<uint8_t> g_map;

inline void MakeMap() {
    std::vector<float> m((size_t)AW * AH, 150.0f);
    std::mt19937 rng(212);
    std::uniform_real_distribution<double> U(0.0, 1.0);
    auto stamp = [&](double lat, double lon, double radDeg, float amp, bool ring) {
        const int rr = (int)std::ceil(radDeg * 1.3 * AW / 360.0 / (std::max)(0.2, std::cos(lat * 0.0174533))) + 1;
        const int ry = (int)std::ceil(radDeg * 1.3 * AH / 180.0) + 1;
        const int cx = (int)((lon + 180.0) / 360.0 * AW), cy = (int)((90.0 - lat) / 180.0 * AH);
        for (int y = cy - ry; y <= cy + ry; ++y) {
            if (y < 0 || y >= AH) continue;
            const double la = 90.0 - (y + 0.5) * 180.0 / AH;
            for (int x = cx - rr; x <= cx + rr; ++x) {
                const double lo = (x + 0.5) * 360.0 / AW - 180.0;
                const double dl = la - lat, dn = (lo - lon) * std::cos(la * 0.0174533);
                const double d = std::sqrt(dl * dl + dn * dn) / radDeg;
                float add = 0.0f;
                if (ring) add = (float)(amp * (d < 0.8 ? -0.4 : (d < 1.15 ? 1.0 : 0.0)) * (d < 1.15 ? 1.0 : 0.0));
                else      add = (float)(amp * std::exp(-d * d));
                m[(size_t)y * AW + (((x % AW) + AW) % AW)] += add;
            }
        }
    };
    for (int i = 0; i < 14; ++i)                       // seas
        stamp(std::asin(U(rng) * 1.6 - 0.8) / 0.0174533, U(rng) * 180.0 - 90.0, 6.0 + U(rng) * 14.0, -70.0f, false);
    for (int i = 0; i < 5000; ++i) {                   // craters, small ones many
        const double r = 0.08 + std::pow(U(rng), 3.0) * 2.5;
        stamp(std::asin(U(rng) * 2.0 - 1.0) / 0.0174533, U(rng) * 360.0 - 180.0, r, (float)(25.0 + U(rng) * 40.0), true);
    }
    g_map.resize(m.size());
    for (size_t i = 0; i < m.size(); ++i) g_map[i] = (uint8_t)std::clamp(m[i], 5.0f, 250.0f);
}

inline double Albedo(double lat, double lon) {
    double u = (lon + 180.0) / 360.0 * AW - 0.5, v = (90.0 - lat) / 180.0 * AH - 0.5;
    v = std::clamp(v, 0.0, AH - 1.0);
    const int u0 = (int)std::floor(u), v0 = (int)std::floor(v);
    const double fu = u - u0, fv = v - v0;
    auto at = [&](int x, int y) {
        x = ((x % AW) + AW) % AW; y = std::clamp(y, 0, AH - 1);
        return (double)g_map[(size_t)y * AW + x];
    };
    return (at(u0, v0) * (1 - fu) + at(u0 + 1, v0) * fu) * (1 - fv) +
           (at(u0, v0 + 1) * (1 - fu) + at(u0 + 1, v0 + 1) * fu) * fv;
}

// A 3840x2160 frame centred at (fE, fN) arcsec from the Moon's centre, its
// up at position angle `ang`. Drawn at a quarter of the resolution (the
// map has no finer detail), with noise, and `relief` adds slopes the map
// does not have, stronger as the Sun gets low.
inline std::vector<uint8_t> Frame(const LunarView& v, double fE, double fN, double ang, bool mir,
                                  double relief, std::mt19937& rng) {
    const int W = 3840, H = 2160, k = 4, w4 = W / k, h4 = H / k;
    const double s0 = 0.203;
    const moonreg::SkyPlane p = moonreg::PlaneOf(v);
    double ue, un, re, rn;
    moonreg::FrameAxes(ang, mir, ue, un, re, rn);
    std::vector<float> lo((size_t)w4 * h4);
    float peak = 1.0f;
    std::uniform_real_distribution<double> U(-1.0, 1.0);
    for (int y = 0; y < h4; ++y)
        for (int x = 0; x < w4; ++x) {
            const double u = (x + 0.5) * k - W / 2.0, vv = (y + 0.5) * k - H / 2.0;
            const double e = fE + s0 * (u * re - vv * ue), n = fN + s0 * (u * rn - vv * un);
            double sa = 0, la = 0, lon = 0;
            float b = moonreg::SkyBrightness(v, p, e, n, Albedo, &sa, &la, &lon);
            if (b < 0) { lo[(size_t)y * w4 + x] = 0; continue; }
            if (relief > 0) {
                // Slopes: a fixed pattern on the surface, lit from the Sun's side.
                const double tex = std::sin(la * 9.1 + 1.3) * std::cos(lon * 7.7) +
                                   0.6 * std::sin(la * 23.0 - lon * 19.0) + 0.4 * std::cos(lon * 41.0 + la * 37.0);
                const double lowSun = 1.0 / (std::max)(0.1, std::sin((std::max)(0.5, sa) * 0.0174533));
                b = (float)(std::max)(0.0, b * (1.0 + relief * 0.12 * tex * lowSun));
            }
            lo[(size_t)y * w4 + x] = b;
            peak = (std::max)(peak, b);
        }
    std::normal_distribution<float> N(0.0f, 2.5f);
    std::vector<uint8_t> f((size_t)W * H);
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x)
            f[(size_t)y * W + x] = (uint8_t)std::clamp(lo[(size_t)(y / k) * w4 + x / k] * 220.0f / peak + N(rng), 0.0f, 255.0f);
    return f;
}

