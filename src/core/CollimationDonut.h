#pragma once
// ============================================================
// CollimationDonut.h -- phase 187.0: a defocused star, measured for
// collimation, and the screw turns that would centre it
//
// On an SCT a defocused star is a ring with a dark hole: the secondary
// mirror's shadow. Collimated, the hole sits in the middle. Off, it shifts
// to one side and the ring is thinner there. Collimation at the scope is
// a loop of "look, guess a screw, turn, re-centre the star, look again",
// and the guess is the hard part: which of the three screws, which way,
// and how much depend on how the camera sits on this tube.
//
// Two pieces, both pure:
//
//  1. MeasureDonut: the ring's centre (flux-weighted over everything above
//     the background) and the hole's centre (the dark pixels inside the
//     ring), as an offset vector in pixels and as a fraction of the ring's
//     radius. 0 is centred; a fraction near 0.05 is about what the eye can
//     still see (INFERRED, to be checked on the sky).
//
//  2. SolveScrews: instead of assuming which way a screw moves the hole --
//     a fact about this tube and this camera rotation that nobody can know
//     in advance -- the coach LEARNS it. The owner turns each screw a known
//     small amount once (an eighth of a turn, say) and the coach records
//     how the offset vector moved: a 2x3 response matrix. From then on the
//     turns that cancel the offset are a least-squares solve, and the
//     smallest set of turns is chosen (three screws, two unknowns: turning
//     all three together mostly pushes the secondary along the axis, a
//     focus change that barely moves the hole, so the minimum-norm answer
//     is the gentle one).
//
// tests/collimation_donut.cpp draws donuts with a known hole offset.
// ============================================================

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace raduk::core {

struct DonutResult {
    bool   valid = false;
    double ringX = 0, ringY = 0;     // centre of the whole donut, px
    double holeX = 0, holeY = 0;     // centre of the shadow, px
    double radiusPx = 0;             // outer radius (flux-weighted RMS x sqrt 2)
    double offsetX = 0, offsetY = 0; // hole - ring, px
    double offsetFraction = 0;       // |offset| / radius
    double angleDeg = 0;             // of the offset, from +x toward +y (image rows down)
    const char* why = "";
};

inline double DonutMedian(std::vector<float> v) {
    if (v.empty()) return 0.0;
    std::nth_element(v.begin(), v.begin() + v.size() / 2, v.end());
    return v[v.size() / 2];
}

inline DonutResult MeasureDonut(const float* px, int w, int h) {
    DonutResult r;
    if (!px || w < 16 || h < 16) { r.why = "no image"; return r; }
    const size_t n = (size_t)w * h;
    std::vector<float> all(px, px + n);
    const double bg = DonutMedian(all);
    std::vector<float> dev(n);
    for (size_t i = 0; i < n; ++i) dev[i] = std::fabs(px[i] - (float)bg);
    const double mad = DonutMedian(dev) * 1.4826;
    float peak = 0.0f;
    for (size_t i = 0; i < n; ++i) peak = (std::max)(peak, px[i]);
    const double thr = bg + (std::max)(5.0 * mad, 0.15 * (peak - bg));
    if (!(peak - bg > 10.0 * (std::max)(mad, 1e-6))) { r.why = "no star above the background"; return r; }

    // The ring: flux-weighted centre and size of everything above the threshold.
    double sw = 0, sx = 0, sy = 0;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const double v = px[(size_t)y * w + x] - bg;
            if (px[(size_t)y * w + x] < thr) continue;
            sw += v; sx += v * x; sy += v * y;
        }
    if (sw <= 0) { r.why = "no star above the background"; return r; }
    r.ringX = sx / sw; r.ringY = sy / sw;
    // Outer radius: the farthest lit pixel's distance, taken at the 98th
    // percentile so one hot pixel does not set it.
    std::vector<float> dist;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            if (px[(size_t)y * w + x] >= thr)
                dist.push_back((float)std::hypot(x - r.ringX, y - r.ringY));
    std::sort(dist.begin(), dist.end());
    r.radiusPx = dist[(size_t)(dist.size() * 0.98)];
    if (r.radiusPx < 6.0) { r.why = "the star is not defocused into a ring"; return r; }

    // The hole: pixels below the threshold inside 70% of the outer radius,
    // weighted by how dark they are against the ring's level.
    double hw = 0, hx = 0, hy = 0;
    const double inner = 0.7 * r.radiusPx;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            if (std::hypot(x - r.ringX, y - r.ringY) > inner) continue;
            const float v = px[(size_t)y * w + x];
            if (v >= thr) continue;
            const double wgt = thr - v;
            hw += wgt; hx += wgt * x; hy += wgt * y;
        }
    if (hw <= 0) { r.why = "no shadow found inside the ring (in focus, or not an obstructed scope)"; return r; }
    r.holeX = hx / hw; r.holeY = hy / hw;
    r.offsetX = r.holeX - r.ringX; r.offsetY = r.holeY - r.ringY;
    r.offsetFraction = std::hypot(r.offsetX, r.offsetY) / r.radiusPx;
    r.angleDeg = std::atan2(r.offsetY, r.offsetX) * 180.0 / 3.14159265358979323846;
    r.valid = true;
    return r;
}

// How one unit of each screw moves the offset vector (px per unit; the
// unit is whatever the owner turned during calibration, e.g. 1/8 turn).
struct ScrewResponse {
    double dx[3] = {0, 0, 0};
    double dy[3] = {0, 0, 0};
    bool   learned[3] = {false, false, false};
    bool Ready() const { return learned[0] && learned[1] && learned[2]; }
};

// Learn one screw: the offset before and after turning it `units`.
inline void LearnScrew(ScrewResponse& s, int screw, const DonutResult& before,
                       const DonutResult& after, double units) {
    if (screw < 0 || screw > 2 || !before.valid || !after.valid || units == 0.0) return;
    s.dx[screw] = (after.offsetX - before.offsetX) / units;
    s.dy[screw] = (after.offsetY - before.offsetY) / units;
    s.learned[screw] = true;
}

struct ScrewPlan {
    bool   valid = false;
    double turns[3] = {0, 0, 0};   // units, signed as calibrated (+ = the way it was turned)
    double residualPx = 0;         // what the solve leaves
    std::string text;              // "screw B: +1.5 units; screw C: -0.5 units"
    const char* why = "";
};

// Minimum-norm turns t (3) with J t = -offset (J is 2x3): t = J^T (J J^T)^-1 (-o).
inline ScrewPlan SolveScrews(const ScrewResponse& s, const DonutResult& d, double minUnits = 0.25) {
    ScrewPlan p;
    if (!s.Ready()) { p.why = "turn each screw once to teach the coach first"; return p; }
    if (!d.valid) { p.why = d.why; return p; }
    const double a = s.dx[0] * s.dx[0] + s.dx[1] * s.dx[1] + s.dx[2] * s.dx[2];
    const double b = s.dx[0] * s.dy[0] + s.dx[1] * s.dy[1] + s.dx[2] * s.dy[2];
    const double c = s.dy[0] * s.dy[0] + s.dy[1] * s.dy[1] + s.dy[2] * s.dy[2];
    const double det = a * c - b * b;
    if (std::fabs(det) < 1e-12 * (std::max)(1.0, a * c)) {
        p.why = "the three screws moved the shadow the same way: calibrate again with larger turns";
        return p;
    }
    const double ox = -d.offsetX, oy = -d.offsetY;
    const double ux = ( c * ox - b * oy) / det;
    const double uy = (-b * ox + a * oy) / det;
    for (int i = 0; i < 3; ++i) p.turns[i] = s.dx[i] * ux + s.dy[i] * uy;
    double rx = d.offsetX, ry = d.offsetY;
    for (int i = 0; i < 3; ++i) { rx += s.dx[i] * p.turns[i]; ry += s.dy[i] * p.turns[i]; }
    p.residualPx = std::hypot(rx, ry);
    p.valid = true;
    static const char* kName[3] = {"A", "B", "C"};
    char b2[64];
    for (int i = 0; i < 3; ++i) {
        if (std::fabs(p.turns[i]) < minUnits) continue;
        std::snprintf(b2, sizeof(b2), "%sscrew %s: %+.1f", p.text.empty() ? "" : "; ", kName[i], p.turns[i]);
        p.text += b2;
    }
    if (p.text.empty()) p.text = "collimated: no turn worth making";
    return p;
}

} // namespace raduk::core
