#pragma once
// ============================================================
// QuickStack.h -- Phase 183.2a: a finished recording stacked globally
//
// The live stack (183.1) can only use the frames that have arrived and
// keeps a short ring. Once a run is over every frame can be ranked
// against every other, the best N% kept, each lined up to a fraction of
// a pixel on the best frame, and averaged in floating point. That is
// what AutoStakkert's "global" alignment does before its multi-point
// step, and it is the stage the plan calls QUICK STACK (183.2). The
// PLAY window wires it in 183.2b; this is the engine.
//
// Two passes over the file, one frame in memory at a time (a 40 GB SER
// is streamed, never loaded):
//
//   1. Every frame: optional dark, a luminance plane on the superpixel
//      grid, a quality score and a coarse position. Quality is the
//      gradient energy of the target region divided by its mean level
//      squared, so exposure and gain changes do not read as sharpness.
//      Position is the centroid of the disc (pixels above halfway from
//      sky to peak). A frame whose bright part touches a quarter of the
//      border is a surface (Moon, Sun): no centroid, position 0.
//   2. The best N%: each refined against the best frame by zero-mean
//      normalised cross-correlation of a patch (the disc's box, or the
//      middle half of a surface frame) with a parabolic sub-pixel peak,
//      shifted with the live stack's cubic and summed in double.
//
// The output is the unsharpened mean on the superpixel grid (Bayer) or
// the full grid (mono), as a 16-bit FITS cube, plus a CSV of every
// frame's score, position, shift and whether it was used, so the stack
// can be rebuilt or audited.
//
// Not here yet: multi-point alignment (183.4), sharpening of the saved
// file (the stack is data), flats.
//
// Pure, no Windows: tests/quick_stack.cpp. RadukCapture.exe --tool
// quick_stack <file.ser> [--percent P] [--no-files].
// ============================================================

#include "LiveStack.h"
#include "SerReader.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace raduk::core::quickstack {

struct Options {
    double  percent = 25.0;        // share of frames stacked, 1..100
    int64_t maxFrames = 0;         // 0 = all
    int     searchSuper = 12;      // refinement search radius, superpixels (disc)
    int     searchSurface = 24;    // the same for a surface
    // Called with the raw frame and a buffer the same size; returns true
    // if it wrote a calibrated frame (the app passes its master dark).
    std::function<bool(const uint8_t* raw, uint8_t* out, const ser::Info& in)> calibrate;
    std::function<bool()> stop;                                   // true = give up
    std::function<void(int pass, int64_t done, int64_t total)> progress;
};

struct FrameRow {
    int64_t index = 0;
    float   score = 0.0f;
    float   x = 0.0f, y = 0.0f;     // coarse position, stack-grid pixels
    bool    used = false;
    float   dx = 0.0f, dy = 0.0f;   // applied shift, stack-grid pixels
    float   ncc = 0.0f;             // match against the reference
};

struct Result {
    bool ok = false;
    std::string error;
    bool surface = false;
    bool calibrated = false;
    int  width = 0, height = 0;     // the recording
    int  sw = 0, sh = 0;            // the stack grid
    int64_t frames = 0;
    int  used = 0;
    int64_t bestIndex = -1;
    float bestScore = 0.0f, medianScore = 0.0f, worstUsedScore = 0.0f;
    std::vector<FrameRow> rows;
    std::vector<float> stack;       // sw*sh*3, 0..65535
    std::vector<int>   coverage;    // sw*sh: frames that reached each pixel (0 = no data, stack 0)
};

namespace detail {

// One raw frame to float RGB on the stack grid, and its luminance.
inline void ToGrid(const uint8_t* raw, const ser::Info& in, std::vector<uint16_t>& p16,
                   std::vector<float>& rgb, std::vector<float>& lum, int& sw, int& sh) {
    ser::ToPlane16(raw, in, p16);
    if (in.IsBayer()) {
        int rx = 0, ry = 0;
        switch (in.colorId) {
            case ser::BAYER_GRBG: rx = 1; ry = 0; break;
            case ser::BAYER_GBRG: rx = 0; ry = 1; break;
            case ser::BAYER_BGGR: rx = 1; ry = 1; break;
            default: break;
        }
        livestack::SuperFromBayer16(p16.data(), in.width, in.height, rx, ry, rgb);
        sw = in.width / 2; sh = in.height / 2;
    } else {
        sw = in.width; sh = in.height;
        rgb.resize((size_t)sw * sh * 3);
        for (size_t i = 0; i < (size_t)sw * sh; ++i) rgb[i * 3] = rgb[i * 3 + 1] = rgb[i * 3 + 2] = (float)p16[i];
    }
    lum.resize((size_t)sw * sh);
    for (size_t i = 0; i < lum.size(); ++i) lum[i] = (rgb[i * 3] + rgb[i * 3 + 1] + rgb[i * 3 + 2]) * (1.0f / 3.0f);
}

struct Coarse {
    bool  surface = false;
    float x = 0, y = 0;            // centroid
    int   x0 = 0, y0 = 0, x1 = 0, y1 = 0;   // target box (inclusive)
    float score = 0;
};

inline float Percentile(std::vector<float> v, double f) {
    if (v.empty()) return 0.0f;
    const size_t k = (std::min)(v.size() - 1, (size_t)(f * (double)v.size()));
    std::nth_element(v.begin(), v.begin() + (long)k, v.end());
    return v[k];
}

inline Coarse Measure(const std::vector<float>& L, int sw, int sh) {
    Coarse c;
    // Levels from a subsample: sky at the 10th percentile, peak at 99.5th.
    std::vector<float> s;
    s.reserve((size_t)sw * sh / 4 + 1);
    for (int y = 0; y < sh; y += 2) for (int x = 0; x < sw; x += 2) s.push_back(L[(size_t)y * sw + x]);
    const float bg = Percentile(s, 0.10), pk = Percentile(s, 0.995);
    const float T = bg + 0.5f * (pk - bg);
    // A surface: the bright part covers a quarter of the border.
    int edge = 0, edgeN = 0;
    for (int x = 0; x < sw; ++x) { edge += L[x] > T; edge += L[(size_t)(sh - 1) * sw + x] > T; edgeN += 2; }
    for (int y = 0; y < sh; ++y) { edge += L[(size_t)y * sw] > T; edge += L[(size_t)y * sw + sw - 1] > T; edgeN += 2; }
    c.surface = edgeN > 0 && edge * 4 >= edgeN;
    if (c.surface) {
        c.x0 = sw / 4; c.x1 = sw - 1 - sw / 4; c.y0 = sh / 4; c.y1 = sh - 1 - sh / 4;
        c.x = sw / 2.0f; c.y = sh / 2.0f;
    } else {
        double w = 0, wx = 0, wy = 0;
        int x0 = sw, y0 = sh, x1 = -1, y1 = -1;
        for (int y = 0; y < sh; ++y)
            for (int x = 0; x < sw; ++x) {
                const float v = L[(size_t)y * sw + x] - T;
                if (v <= 0) continue;
                w += v; wx += v * x; wy += v * y;
                x0 = (std::min)(x0, x); x1 = (std::max)(x1, x); y0 = (std::min)(y0, y); y1 = (std::max)(y1, y);
            }
        if (w <= 0 || x1 < x0) { c.score = 0; return c; }
        c.x = (float)(wx / w); c.y = (float)(wy / w);
        // A margin round the disc so the limb counts.
        const int m = 3 + (x1 - x0) / 10;
        c.x0 = (std::max)(1, x0 - m); c.x1 = (std::min)(sw - 2, x1 + m);
        c.y0 = (std::max)(1, y0 - m); c.y1 = (std::min)(sh - 2, y1 + m);
    }
    // Sharpness: Laplacian energy over the box / mean level squared.
    double e = 0, sum = 0; int n = 0;
    for (int y = (std::max)(1, c.y0); y <= (std::min)(sh - 2, c.y1); ++y)
        for (int x = (std::max)(1, c.x0); x <= (std::min)(sw - 2, c.x1); ++x) {
            const size_t i = (size_t)y * sw + x;
            const double lap = 4.0 * L[i] - L[i - 1] - L[i + 1] - L[i - sw] - L[i + sw];
            e += lap * lap; sum += L[i]; ++n;
        }
    const double mean = n ? sum / n : 0.0;
    c.score = (n && mean > 1.0) ? (float)(e / n / (mean * mean) * 1000.0) : 0.0f;
    return c;
}

// A [1 4 6 4 1]/16 blur, both ways, for registration only. Without it
// the interpolated correlation favours half-pixel shifts on noisy frames:
// cubic interpolation averages noise down most at half a pixel, which
// raises the correlation there (0.34 px rms on the test surface at noise
// 6, exact with no noise). Blurred first: 0.03 px (tests/quick_stack.cpp).
inline void Blur5(const std::vector<float>& in, std::vector<float>& out, int sw, int sh) {
    static const float k[5] = {1 / 16.f, 4 / 16.f, 6 / 16.f, 4 / 16.f, 1 / 16.f};
    std::vector<float> tmp(in.size());
    out.resize(in.size());
    for (int y = 0; y < sh; ++y)
        for (int x = 0; x < sw; ++x) {
            float s = 0;
            for (int t = -2; t <= 2; ++t) s += k[t + 2] * in[(size_t)y * sw + std::clamp(x + t, 0, sw - 1)];
            tmp[(size_t)y * sw + x] = s;
        }
    for (int y = 0; y < sh; ++y)
        for (int x = 0; x < sw; ++x) {
            float s = 0;
            for (int t = -2; t <= 2; ++t) s += k[t + 2] * tmp[(size_t)std::clamp(y + t, 0, sh - 1) * sw + x];
            out[(size_t)y * sw + x] = s;
        }
}

// Zero-mean normalised correlation of ref's box against img shifted by
// (sx, sy): img(x + sx, y + sy) compared with ref(x, y).
inline float Ncc(const std::vector<float>& ref, const std::vector<float>& img, int sw, int sh,
                 int x0, int y0, int x1, int y1, int sx, int sy, int step) {
    double sa = 0, sb = 0, saa = 0, sbb = 0, sab = 0; int n = 0;
    for (int y = y0; y <= y1; y += step) {
        const int yy = y + sy;
        if (yy < 0 || yy >= sh) continue;
        for (int x = x0; x <= x1; x += step) {
            const int xx = x + sx;
            if (xx < 0 || xx >= sw) continue;
            const double a = ref[(size_t)y * sw + x], b = img[(size_t)yy * sw + xx];
            sa += a; sb += b; saa += a * a; sbb += b * b; sab += a * b; ++n;
        }
    }
    if (n < 16) return -1.0f;
    const double va = saa - sa * sa / n, vb = sbb - sb * sb / n;
    if (va <= 0 || vb <= 0) return -1.0f;
    return (float)((sab - sa * sb / n) / std::sqrt(va * vb));
}

// The same correlation with img sampled at a fractional shift, through
// the live stack's Catmull-Rom weights. A parabola through integer
// samples is biased toward whole pixels (about 0.2 px rms on the test
// surface); searching the interpolated correlation, on blurred planes, is not.
inline float NccSub(const std::vector<float>& ref, const std::vector<float>& img, int sw, int sh,
                    int x0, int y0, int x1, int y1, float fx, float fy, int step) {
    const float bxf = std::floor(fx), byf = std::floor(fy);
    const int ix = (int)bxf, iy = (int)byf;
    float wx[4], wy[4];
    livestack::CubicWeights(fx - bxf, wx);
    livestack::CubicWeights(fy - byf, wy);
    double sa = 0, sb = 0, saa = 0, sbb = 0, sab = 0; int n = 0;
    for (int y = y0; y <= y1; y += step) {
        const int yy = y + iy;
        if (yy - 1 < 0 || yy + 2 >= sh) continue;
        for (int x = x0; x <= x1; x += step) {
            const int xx = x + ix;
            if (xx - 1 < 0 || xx + 2 >= sw) continue;
            double b = 0;
            for (int j = 0; j < 4; ++j) {
                const float* row = &img[(size_t)(yy + j - 1) * sw + xx - 1];
                b += wy[j] * (wx[0] * row[0] + wx[1] * row[1] + wx[2] * row[2] + wx[3] * row[3]);
            }
            const double a = ref[(size_t)y * sw + x];
            sa += a; sb += b; saa += a * a; sbb += b * b; sab += a * b; ++n;
        }
    }
    if (n < 16) return -1.0f;
    const double va = saa - sa * sa / n, vb = sbb - sb * sb / n;
    if (va <= 0 || vb <= 0) return -1.0f;
    return (float)((sab - sa * sb / n) / std::sqrt(va * vb));
}

inline float Vertex(float a, float b, float c) {   // peak offset of a parabola through -1, 0, 1
    const float d = a - 2 * b + c;
    return std::fabs(d) < 1e-9f ? 0.0f : std::clamp(0.5f * (a - c) / d, -0.5f, 0.5f);
}

// Where img's content sits relative to ref, around a starting guess.
// Returns the shift that moves img onto ref (dst = img shifted by it).
inline float Refine(const std::vector<float>& ref, const std::vector<float>& img, int sw, int sh,
                    int x0, int y0, int x1, int y1, float gx, float gy, int radius,
                    float& outDx, float& outDy) {
    const int area = (x1 - x0 + 1) * (y1 - y0 + 1);
    const int step = area > 40000 ? 2 : 1;
    int bx = (int)std::lround(gx), by = (int)std::lround(gy);
    float best = -2.0f;
    // Coarse grid then a local climb: cheap on big patches.
    const int cs = radius > 6 ? 2 : 1;
    const int cx0 = bx, cy0 = by;
    for (int sy = cy0 - radius; sy <= cy0 + radius; sy += cs)
        for (int sx = cx0 - radius; sx <= cx0 + radius; sx += cs) {
            const float v = Ncc(ref, img, sw, sh, x0, y0, x1, y1, sx, sy, step * cs);
            if (v > best) { best = v; bx = sx; by = sy; }
        }
    for (int it = 0; it < 8; ++it) {
        int nx = bx, ny = by;
        for (int dy = -1; dy <= 1; ++dy)
            for (int dx = -1; dx <= 1; ++dx) {
                if (!dx && !dy) continue;
                const float v = Ncc(ref, img, sw, sh, x0, y0, x1, y1, bx + dx, by + dy, step);
                if (v > best) { best = v; nx = bx + dx; ny = by + dy; }
            }
        if (nx == bx && ny == by) break;
        bx = nx; by = ny;
    }
    best = Ncc(ref, img, sw, sh, x0, y0, x1, y1, bx, by, step);
    const float l = Ncc(ref, img, sw, sh, x0, y0, x1, y1, bx - 1, by, step);
    const float r = Ncc(ref, img, sw, sh, x0, y0, x1, y1, bx + 1, by, step);
    const float u = Ncc(ref, img, sw, sh, x0, y0, x1, y1, bx, by - 1, step);
    const float d = Ncc(ref, img, sw, sh, x0, y0, x1, y1, bx, by + 1, step);
    float fx = bx + Vertex(l, best, r), fy = by + Vertex(u, best, d);
    // Then the interpolated correlation, on a shrinking grid.
    float bestSub = NccSub(ref, img, sw, sh, x0, y0, x1, y1, fx, fy, step);
    for (float h : {0.2f, 0.08f, 0.03f}) {
        float nx = fx, ny = fy;
        for (int j = -1; j <= 1; ++j)
            for (int i = -1; i <= 1; ++i) {
                if (!i && !j) continue;
                const float v = NccSub(ref, img, sw, sh, x0, y0, x1, y1, fx + i * h, fy + j * h, step);
                if (v > bestSub) { bestSub = v; nx = fx + i * h; ny = fy + j * h; }
            }
        fx = nx; fy = ny;
    }
    // img(x + f) matches ref(x): shifting img by -f lines it up.
    outDx = -fx; outDy = -fy;
    return (std::max)(best, bestSub);
}

} // namespace detail

inline Result Run(const std::string& path, const Options& opt = {}) {
    Result r;
    ser::Reader rd;
    if (!rd.Open(path)) { r.error = rd.GetInfo().error.empty() ? "cannot open " + path : rd.GetInfo().error; return r; }
    const ser::Info in = rd.GetInfo();
    if (in.width < 16 || in.height < 16) { r.error = "frames too small to stack"; return r; }
    r.width = in.width; r.height = in.height;
    r.frames = in.frames;
    if (opt.maxFrames > 0 && opt.maxFrames < r.frames) r.frames = opt.maxFrames;

    std::vector<uint8_t> raw, cal;
    std::vector<uint16_t> p16;
    std::vector<float> rgb, lum;
    auto load = [&](int64_t i) -> bool {
        if (!rd.ReadFrame(i, raw)) return false;
        const uint8_t* src = raw.data();
        if (opt.calibrate) {
            cal.resize(raw.size());
            if (opt.calibrate(raw.data(), cal.data(), in)) { src = cal.data(); r.calibrated = true; }
        }
        detail::ToGrid(src, rd.GetInfo(), p16, rgb, lum, r.sw, r.sh);
        return true;
    };

    // Pass 1: rank.
    std::vector<detail::Coarse> co((size_t)r.frames);
    int surfaceVotes = 0;
    for (int64_t i = 0; i < r.frames; ++i) {
        if (opt.stop && opt.stop()) { r.error = "stopped"; return r; }
        if (!load(i)) { r.error = "read failed at frame " + std::to_string(i); return r; }
        co[(size_t)i] = detail::Measure(lum, r.sw, r.sh);
        surfaceVotes += co[(size_t)i].surface;
        FrameRow row;
        row.index = i;
        row.score = co[(size_t)i].score;
        row.x = co[(size_t)i].x; row.y = co[(size_t)i].y;
        r.rows.push_back(row);
        if (opt.progress && (i % 64 == 0 || i + 1 == r.frames)) opt.progress(1, i + 1, r.frames);
    }
    r.surface = surfaceVotes * 2 > (int)r.frames;

    std::vector<int64_t> order;
    for (const auto& row : r.rows) if (row.score > 0) order.push_back(row.index);
    if (order.empty()) { r.error = "no frame had anything to rank"; return r; }
    std::stable_sort(order.begin(), order.end(),
                     [&](int64_t a, int64_t b) { return r.rows[(size_t)a].score > r.rows[(size_t)b].score; });
    {
        std::vector<float> sc;
        for (int64_t i : order) sc.push_back(r.rows[(size_t)i].score);
        r.medianScore = sc[sc.size() / 2];
    }
    const double pct = std::clamp(opt.percent, 1.0, 100.0);
    const size_t want = (std::max)((size_t)1, (size_t)std::lround(pct / 100.0 * (double)order.size()));
    order.resize((std::min)(want, order.size()));
    r.bestIndex = order.front();
    r.bestScore = r.rows[(size_t)r.bestIndex].score;

    // The reference: the best frame. Its patch is what everything else
    // is matched against.
    if (!load(r.bestIndex)) { r.error = "cannot reread the best frame"; return r; }
    std::vector<float> refLum, blurred;
    detail::Blur5(lum, refLum, r.sw, r.sh);
    const detail::Coarse& rc = co[(size_t)r.bestIndex];
    int x0 = rc.x0, y0 = rc.y0, x1 = rc.x1, y1 = rc.y1;
    if (r.surface) { x0 = r.sw / 4; x1 = r.sw - 1 - r.sw / 4; y0 = r.sh / 4; y1 = r.sh - 1 - r.sh / 4; }
    const int radius = r.surface ? opt.searchSurface : opt.searchSuper;

    // Pass 2: register and sum, in recording order (sequential reads).
    std::vector<int64_t> seq = order;
    std::sort(seq.begin(), seq.end());
    std::vector<double> sum;
    std::vector<int> count;
    std::vector<float> shifted, tmp;
    int done = 0;
    for (int64_t i : seq) {
        if (opt.stop && opt.stop()) { r.error = "stopped"; return r; }
        if (!load(i)) continue;
        FrameRow& row = r.rows[(size_t)i];
        // The guess: where the centroid says the content went.
        const float gx = r.surface ? 0.0f : row.x - rc.x, gy = r.surface ? 0.0f : row.y - rc.y;
        float dx = 0, dy = 0;
        detail::Blur5(lum, blurred, r.sw, r.sh);
        row.ncc = detail::Refine(refLum, blurred, r.sw, r.sh, x0, y0, x1, y1, gx, gy, radius, dx, dy);
        ++done;
        if (opt.progress && (done % 16 == 0)) opt.progress(2, done, (int64_t)seq.size());
        if (row.ncc < 0.5f) continue;   // no real match: a failed find or a cloud
        row.dx = dx; row.dy = dy;
        shifted.resize(rgb.size()); tmp.resize(rgb.size());
        livestack::ShiftCubic(rgb.data(), shifted.data(), tmp.data(), r.sw, r.sh, dx, dy);
        if (sum.empty()) { sum.assign(rgb.size(), 0.0); count.assign((size_t)r.sw * r.sh, 0); }
        // Only where the shifted frame has data: the cubic needs a sample
        // either side, and the rest is zero fill that would darken the
        // stack's edges by how far frames wandered.
        const int bx = (int)std::floor(-dx), by = (int)std::floor(-dy);
        const int vx0 = (std::max)(0, 1 - bx), vx1 = (std::min)(r.sw - 1, r.sw - 3 - bx);
        const int vy0 = (std::max)(0, 1 - by), vy1 = (std::min)(r.sh - 1, r.sh - 3 - by);
        for (int y = vy0; y <= vy1; ++y)
            for (int x = vx0; x <= vx1; ++x) {
                const size_t pi = (size_t)y * r.sw + x;
                ++count[pi];
                for (int c = 0; c < 3; ++c) sum[pi * 3 + c] += shifted[pi * 3 + c];
            }
        row.used = true;
        ++r.used;
        r.worstUsedScore = r.worstUsedScore == 0.0f ? row.score : (std::min)(r.worstUsedScore, row.score);
    }
    if (opt.progress) opt.progress(2, (int64_t)seq.size(), (int64_t)seq.size());
    if (r.used == 0) { r.error = "no frame matched the best one"; return r; }
    r.stack.resize(sum.size());
    for (size_t q = 0; q < sum.size(); ++q) {
        const int n = count[q / 3];
        r.stack[q] = n > 0 ? (float)(sum[q] / n) : 0.0f;
    }
    r.coverage = count;
    r.ok = true;
    return r;
}

// ── Output ──────────────────────────────────────────────────

inline std::string BaseOf(const std::string& path) {
    std::string base = path;
    const size_t dot = base.find_last_of('.');
    if (dot != std::string::npos && base.find_first_of("\\/", dot) == std::string::npos) base.erase(dot);
    return base;
}

inline std::string PercentTag(double p) {
    char b[32];
    if (std::fabs(p - std::round(p)) < 1e-9) std::snprintf(b, sizeof b, "%d", (int)std::lround(p));
    else std::snprintf(b, sizeof b, "%.1f", p);
    return b;
}

inline std::vector<uint8_t> Fits(const Result& r, double percent) {
    std::vector<uint16_t> s16;
    livestack::To16(r.stack, s16);
    const std::string type = "quick-stack best-" + PercentTag(percent) + "%";
    return livestack::RgbFits16(s16, r.sw, r.sh, r.used, false, type.c_str());
}

inline std::string Csv(const Result& r) {
    std::string s = "frame,score,x,y,used,dx,dy,ncc\n";
    char b[160];
    for (const auto& row : r.rows) {
        std::snprintf(b, sizeof b, "%lld,%.4f,%.2f,%.2f,%d,%.3f,%.3f,%.4f\n", (long long)row.index, row.score,
                      row.x, row.y, row.used ? 1 : 0, row.dx, row.dy, row.ncc);
        s += b;
    }
    return s;
}

// 8-bit preview of the stack, stretched sky to 99.9th percentile.
inline std::vector<uint8_t> Preview8(const Result& r) {
    std::vector<uint8_t> out(r.stack.size());
    if (r.stack.empty()) return out;
    std::vector<float> s;
    for (size_t i = 0; i < r.stack.size(); i += 7) s.push_back(r.stack[i]);
    const float lo = detail::Percentile(s, 0.05), hi = (std::max)(lo + 1.0f, detail::Percentile(s, 0.999));
    for (size_t i = 0; i < out.size(); ++i)
        out[i] = (uint8_t)std::clamp((r.stack[i] - lo) / (hi - lo) * 255.0f + 0.5f, 0.0f, 255.0f);
    return out;
}

inline std::string Report(const Result& r, const std::string& path, double percent) {
    char b[512];
    std::string s;
    std::snprintf(b, sizeof b, "quick_stack %s\n", path.c_str()); s += b;
    if (!r.ok) { s += "  failed: " + r.error + "\n"; return s; }
    std::snprintf(b, sizeof b,
                  "  %dx%d, %lld frames, %s%s; stack grid %dx%d\n"
                  "  best %s%%: %d frames stacked (best score %.3f at frame %lld, median %.3f, last used %.3f)\n",
                  r.width, r.height, (long long)r.frames, r.surface ? "surface (correlation only)" : "disc (centroid, then correlation)",
                  r.calibrated ? ", dark applied" : "", r.sw, r.sh, PercentTag(percent).c_str(), r.used, r.bestScore,
                  (long long)r.bestIndex, r.medianScore, r.worstUsedScore);
    s += b;
    return s;
}

// Writes <base>_quickstackN.fits, .csv and .ppm beside the recording.
// Returns the FITS path, or empty if it could not be written.
inline bool WritePpm(const std::string& path, const std::vector<uint8_t>& rgb, int w, int h) {
    if (rgb.size() != (size_t)w * h * 3) return false;
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    std::fprintf(f, "P6\n%d %d\n255\n", w, h);
    const bool ok = std::fwrite(rgb.data(), 1, rgb.size(), f) == rgb.size();
    return std::fclose(f) == 0 && ok;
}

inline std::string SaveOutputs(const Result& r, const std::string& serPath, double percent) {
    if (!r.ok) return "";
    const std::string base = BaseOf(serPath) + "_quickstack" + PercentTag(percent);
    const auto fits = Fits(r, percent);
    {
        std::ofstream f(base + ".fits", std::ios::binary);
        if (!f.write((const char*)fits.data(), (std::streamsize)fits.size())) return "";
    }
    std::ofstream(base + ".csv") << Csv(r);
    WritePpm(base + ".ppm", Preview8(r), r.sw, r.sh);
    return base + ".fits";
}

// ── A stack in the background, for the PLAY window ─────────

class Job {
public:
    ~Job() { Stop(); }

    // Starts a stack of `path`; a running one is stopped first.
    void Start(const std::string& path, Options opt, bool save = true) {
        Stop();
        m_stop = false; m_running = true; m_finished = false;
        m_pass = 0; m_done = 0; m_total = 0;
        m_path = path; m_percent = opt.percent;
        opt.stop = [this] { return m_stop.load(); };
        opt.progress = [this](int pass, int64_t done, int64_t total) { m_pass = pass; m_done = done; m_total = total; };
        m_thread = std::thread([this, opt, save] {
            Result r = Run(m_path, opt);
            std::string saved;
            if (r.ok && save) saved = SaveOutputs(r, m_path, m_percent);
            {
                std::lock_guard<std::mutex> l(m_mx);
                m_result = std::move(r);
                m_saved = saved;
            }
            m_running = false;
            m_finished = true;
        });
    }
    // Asks it to stop and waits (a frame or so).
    void Stop() {
        m_stop = true;
        if (m_thread.joinable()) m_thread.join();
        m_running = false;
    }
    bool Running() const { return m_running.load(); }
    // True once per finished run: the caller takes the result then.
    bool TakeFinished(Result& out, std::string& saved) {
        if (!m_finished.exchange(false)) return false;
        if (m_thread.joinable()) m_thread.join();
        std::lock_guard<std::mutex> l(m_mx);
        out = std::move(m_result);
        saved = m_saved;
        return true;
    }
    // 0..100 over both passes (ranking is about two thirds of the reads).
    int Percent() const {
        const int64_t t = m_total.load(), d = m_done.load();
        if (t <= 0) return 0;
        const double f = (double)d / (double)t;
        return (int)(m_pass.load() <= 1 ? f * 66.0 : 66.0 + f * 34.0);
    }
    double StackPercent() const { return m_percent; }
    const std::string& Path() const { return m_path; }

private:
    std::thread m_thread;
    std::mutex  m_mx;
    std::atomic<bool> m_stop{false}, m_running{false}, m_finished{false};
    std::atomic<int> m_pass{0};
    std::atomic<int64_t> m_done{0}, m_total{0};
    std::string m_path, m_saved;
    double m_percent = 25.0;
    Result m_result;
};

} // namespace raduk::core::quickstack
