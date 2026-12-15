#pragma once
// ============================================================
// StackHarness.h -- Phase 183.3: QUICK STACK against AutoStakkert
//
// The plan's gate G1 asks one question of three real recordings: does
// QUICK STACK (183.2) lose visibly to AutoStakkert on the same file? The
// answer sets whether multi-point alignment (183.4) comes straight
// after this stage or after the planetary release. This file measures
// it; the owner decides it.
//
// Both stacks are compared unsharpened, on the same grid, in the same
// units, over the same pixels:
//
//   Grid. QUICK STACK works on the superpixel grid of a colour sensor
//   (half the recording's width) and the full grid of a mono one.
//   AutoStakkert debayers to the full grid, and may resize (1.5x or 3x
//   drizzle). Its image is area-averaged down to QUICK STACK's grid.
//   So the comparison is of stacking (frame choice and registration),
//   not of debayering: AS's extra resolution from debayering is not
//   counted, and the report says so.
//
//   Position. AutoStakkert registers on its own reference, so its image
//   sits a few pixels away from QUICK STACK's. It is moved onto QUICK
//   STACK's by the disc's centroid (a planet) or a coarse correlation
//   search (a surface), then to a fraction of a pixel by QuickStack's
//   own interpolated correlation, then shifted with the same cubic.
//
//   Units. AutoStakkert normalises brightness and writes 8 or 16 bits.
//   A straight line (gain and offset) fitted between the two, blurred so
//   that only the large-scale light is compared, puts AS in QUICK
//   STACK's units. A stack that is merely brighter scores the same.
//
//   Pixels. Only where QUICK STACK has at least 90% of its frames and
//   AutoStakkert's image has data; the target's box (a planet) or the
//   largest middle box that is all common (a surface).
//
// Two measures, as the plan names them:
//
//   High-frequency power. The box's power spectrum (Hann window, FFT),
//   summed in five rings of spatial frequency. White noise adds the same
//   power to every ring, so each stack's noise (Immerkaer's 3x3 method,
//   1996) is subtracted before the ratio: a stack of fewer frames is not
//   rewarded for being noisier. The score is the ratio QUICK STACK / AS
//   over 0.08 to 0.35 cycles per pixel, where seeing-limited detail is.
//
//   Edge profile. Up to 200 of the QUICK STACK image's sharp steps
//   (planet limb, ring edges, crater shadows), spaced apart, each read
//   across its own gradient in both stacks: the width of the step's
//   blur (the spread of its slope, in pixels). Only clean steps count:
//   at least half as strong as the strongest, with flat ground either
//   side; soft shading such as belts is left out, because its own
//   width hides the blur. The score is AS's median width / QUICK
//   STACK's; under 1 means QUICK STACK's edges are wider.
//
// The proposed reading of "loses visibly" is below (kLoseHf, kLoseEdge).
// They are proposals until the three files have been looked at.
//
// Pure, no Windows: tests/stack_harness.cpp. The tools stack_compare
// and stack_harness (ToolRunner.h) drive it; running AutoStakkert itself
// is Windows-only and handed in as a hook.
// ============================================================

#include "ImageRead.h"
#include "QuickStack.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <complex>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <functional>
#include <string>
#include <system_error>
#include <vector>

namespace raduk::core::stackharness {

// UNVERIFIED(item 109): is a 20% shortfall in detail power where QUICK STACK starts to look worse by eye?
constexpr double kLoseHf = 0.80;
// UNVERIFIED(item 109): is a 10% wider edge where QUICK STACK starts to look worse by eye?
constexpr double kLoseEdge = 0.90;

// An edge counts (a limb, a shadow's edge) when the light changes this
// little either side of it, against the step itself; a band's swell
// changes as much beside its middle as across it.
constexpr double kStepIsolation = 0.15;
// Edges read only where the step is at least this fraction of the
// strongest step's gradient.
constexpr float kStepStrength = 0.5f;

constexpr int kBands = 5;
constexpr double kBandEdge[kBands + 1] = {0.02, 0.08, 0.16, 0.25, 0.35, 0.50};   // cycles per pixel
constexpr double kDetailLo = 0.08, kDetailHi = 0.35;

struct Options {
    double loseHf = kLoseHf;
    double loseEdge = kLoseEdge;
    int    maxEdges = 200;
};

struct Plane {
    int w = 0, h = 0;
    std::vector<float> v;
    float At(int x, int y) const { return v[(size_t)y * w + x]; }
};

struct Comparison {
    bool ok = false;
    std::string error;
    bool surface = false;
    // AutoStakkert's image and how it reached the grid.
    int asW = 0, asH = 0, asChannels = 0;
    double asScale = 1.0;            // its size against the recording (1, 1.5, 2, 3)
    double binFactor = 1.0;          // area-average factor onto the grid
    int gridW = 0, gridH = 0;
    float shiftX = 0, shiftY = 0;    // applied to AS to land on QUICK STACK
    float ncc = 0;                   // the registration's correlation
    double gain = 1, offset = 0;     // AS = gain * QS + offset, large scale
    double lowCorr = 0;              // correlation of the blurred pair
    int bx0 = 0, by0 = 0, bx1 = 0, by1 = 0;   // the measured box, grid pixels
    double noiseQs = 0, noiseAs = 0;          // Immerkaer sigma, QS units
    double bandQs[kBands] = {}, bandAs[kBands] = {};   // noise removed, per pixel of the box
    double hfQs = 0, hfAs = 0, hfRatio = 0;   // 0.08 to 0.35 cycles/px
    int    edges = 0;
    double widthQs = 0, widthAs = 0, edgeRatio = 0;   // step blur widths, grid pixels
    bool   loses = false;
    std::string verdict;
    // Side by side for the eye: QS | AS, the same stretch, 8-bit RGB (grey).
    std::vector<uint8_t> picture;
    int picW = 0, picH = 0;
};

namespace detail {

inline bool Near(double a, double b, double tol) { return std::fabs(a - b) <= tol * b; }

// Area average by any factor >= 1, separable. Output size floor(w / f).
inline void Downsample(const std::vector<float>& in, int w, int h, double f, std::vector<float>& out, int& ow, int& oh) {
    ow = (int)std::floor(w / f + 1e-9); oh = (int)std::floor(h / f + 1e-9);
    if (ow < 1 || oh < 1) { ow = oh = 0; out.clear(); return; }
    auto weights = [&](int n, std::vector<std::vector<std::pair<int, float>>>& wt) {
        wt.assign((size_t)n, {});
        for (int o = 0; o < n; ++o) {
            const double a = o * f, b = (o + 1) * f;
            for (int i = (int)std::floor(a); i < (int)std::ceil(b - 1e-9); ++i) {
                const double lo = (std::max)(a, (double)i), hi = (std::min)(b, (double)i + 1);
                if (hi > lo) wt[(size_t)o].push_back({i, (float)((hi - lo) / f)});
            }
        }
    };
    std::vector<std::vector<std::pair<int, float>>> wx, wy;
    weights(ow, wx); weights(oh, wy);
    std::vector<float> tmp((size_t)ow * h);
    for (int y = 0; y < h; ++y)
        for (int o = 0; o < ow; ++o) {
            float s = 0;
            for (const auto& p : wx[(size_t)o]) s += p.second * in[(size_t)y * w + p.first];
            tmp[(size_t)y * ow + o] = s;
        }
    out.assign((size_t)ow * oh, 0.0f);
    for (int o = 0; o < oh; ++o)
        for (const auto& p : wy[(size_t)o])
            for (int x = 0; x < ow; ++x) out[(size_t)o * ow + x] += p.second * tmp[(size_t)p.first * ow + x];
}

inline float Bilinear(const Plane& p, double x, double y) {
    x = std::clamp(x, 0.0, (double)p.w - 1.001); y = std::clamp(y, 0.0, (double)p.h - 1.001);
    const int ix = (int)x, iy = (int)y;
    const float fx = (float)(x - ix), fy = (float)(y - iy);
    const float a = p.At(ix, iy), b = p.At(ix + 1, iy), c = p.At(ix, iy + 1), d = p.At(ix + 1, iy + 1);
    return (a * (1 - fx) + b * fx) * (1 - fy) + (c * (1 - fx) + d * fx) * fy;
}

// Immerkaer (1996): Gaussian noise sigma from the 3x3 Laplacian-difference mask.
inline double NoiseSigma(const Plane& p, int x0, int y0, int x1, int y1) {
    double s = 0; long long n = 0;
    for (int y = (std::max)(1, y0); y <= (std::min)(p.h - 2, y1); ++y)
        for (int x = (std::max)(1, x0); x <= (std::min)(p.w - 2, x1); ++x) {
            const double v = p.At(x - 1, y - 1) - 2 * p.At(x, y - 1) + p.At(x + 1, y - 1)
                           - 2 * p.At(x - 1, y) + 4 * p.At(x, y) - 2 * p.At(x + 1, y)
                           + p.At(x - 1, y + 1) - 2 * p.At(x, y + 1) + p.At(x + 1, y + 1);
            s += std::fabs(v); ++n;
        }
    return n ? std::sqrt(3.14159265358979 / 2.0) * s / (6.0 * (double)n) : 0.0;
}

inline void Fft(std::vector<std::complex<double>>& a, bool inverse = false) {
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i) {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(a[i], a[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1) {
        const double ang = 2 * 3.14159265358979323846 / (double)len * (inverse ? 1 : -1);
        const std::complex<double> wl(std::cos(ang), std::sin(ang));
        for (size_t i = 0; i < n; i += len) {
            std::complex<double> w(1);
            for (size_t j = 0; j < len / 2; ++j) {
                const auto u = a[i + j], v = a[i + j + len / 2] * w;
                a[i + j] = u + v; a[i + j + len / 2] = u - v;
                w *= wl;
            }
        }
    }
}

inline int Pow2(int n) { int p = 1; while (p < n) p <<= 1; return p; }

// Power in each band, per box pixel, with white noise of `sigma` removed.
inline void BandPower(const Plane& p, int x0, int y0, int x1, int y1, double sigma, double out[kBands]) {
    const int bw = x1 - x0 + 1, bh = y1 - y0 + 1;
    const int nx = Pow2(bw), ny = Pow2(bh);
    double mean = 0;
    for (int y = y0; y <= y1; ++y) for (int x = x0; x <= x1; ++x) mean += p.At(x, y);
    mean /= (double)bw * bh;
    std::vector<double> wx((size_t)bw), wy((size_t)bh);
    for (int i = 0; i < bw; ++i) wx[(size_t)i] = 0.5 - 0.5 * std::cos(2 * 3.14159265358979 * (i + 0.5) / bw);
    for (int i = 0; i < bh; ++i) wy[(size_t)i] = 0.5 - 0.5 * std::cos(2 * 3.14159265358979 * (i + 0.5) / bh);
    double w2 = 0;
    std::vector<std::complex<double>> g((size_t)nx * ny);
    for (int y = 0; y < bh; ++y)
        for (int x = 0; x < bw; ++x) {
            const double w = wx[(size_t)x] * wy[(size_t)y];
            w2 += w * w;
            g[(size_t)y * nx + x] = (p.At(x0 + x, y0 + y) - mean) * w;
        }
    std::vector<std::complex<double>> line;
    for (int y = 0; y < ny; ++y) {
        line.assign(g.begin() + (long)y * nx, g.begin() + (long)(y + 1) * nx);
        Fft(line);
        std::copy(line.begin(), line.end(), g.begin() + (long)y * nx);
    }
    line.resize((size_t)ny);
    for (int x = 0; x < nx; ++x) {
        for (int y = 0; y < ny; ++y) line[(size_t)y] = g[(size_t)y * nx + x];
        Fft(line);
        for (int y = 0; y < ny; ++y) g[(size_t)y * nx + x] = line[(size_t)y];
    }
    double pw[kBands] = {}; long long cnt[kBands] = {};
    for (int ky = 0; ky < ny; ++ky)
        for (int kx = 0; kx < nx; ++kx) {
            const double fx = (kx <= nx / 2 ? kx : kx - nx) / (double)nx, fy = (ky <= ny / 2 ? ky : ky - ny) / (double)ny;
            const double f = std::sqrt(fx * fx + fy * fy);
            for (int b = 0; b < kBands; ++b)
                if (f >= kBandEdge[b] && f < kBandEdge[b + 1]) { pw[b] += std::norm(g[(size_t)ky * nx + kx]); ++cnt[b]; break; }
        }
    // Zero padding spreads the box's energy over nx*ny bins: one white
    // noise sample of variance s^2 contributes s^2 * sum(w^2) to each bin.
    for (int b = 0; b < kBands; ++b) {
        const double noise = (double)cnt[b] * sigma * sigma * w2;
        out[b] = (std::max)(0.0, pw[b] - noise) / (w2 * (double)nx * ny);
    }
}

// How wide an edge is, read across (x, y) along (nx, ny), the dark side
// first. The profile's derivative (the line spread) is taken around its
// peak, out to where it falls under a tenth of the peak, and its spread
// (the weighted standard deviation, in pixels) is the width: a step
// blurred by a Gaussian of sigma s reads about 0.87 s, whatever the
// step's height, and the plateaus either side need not be flat, which
// a 10-90% rise would need (limb darkening, belts behind the limb).
// `isolation` is the derivative outside that region against inside: low
// for a lone step (a limb, a shadow's edge), high for a band's swell.
// False when there is no step of `minContrast` there.
inline bool StepWidth(const Plane& p, double x, double y, double nx, double ny, double minContrast, double& width,
                      double* isolation = nullptr) {
    constexpr int kN = 49;   // -6 .. 6 in quarter pixels
    constexpr double kStep = 0.25;
    double prof[kN], d[kN];
    for (int i = 0; i < kN; ++i) {
        const double t = -6.0 + kStep * i;
        prof[i] = Bilinear(p, x + t * nx, y + t * ny);
    }
    for (int i = 0; i < kN; ++i) {
        const int a = (std::max)(0, i - 1), b = (std::min)(kN - 1, i + 1);
        d[i] = (prof[b] - prof[a]) / ((b - a) * kStep);
    }
    // The peak near the middle (within 1.5 px).
    const int mid = kN / 2;
    int pk = mid;
    for (int i = mid - 6; i <= mid + 6; ++i) if (d[i] > d[pk]) pk = i;
    if (d[pk] <= 0) return false;
    const double floor = 0.1 * d[pk];
    int lo = pk, hi = pk;
    while (lo > 0 && d[lo - 1] > floor) --lo;
    while (hi < kN - 1 && d[hi + 1] > floor) ++hi;
    double sw = 0, st = 0, stt = 0;
    for (int i = lo; i <= hi; ++i) {
        const double t = -6.0 + kStep * i, w = d[i] - floor;
        sw += w; st += w * t; stt += w * t * t;
    }
    const double rise = prof[hi] - prof[lo];
    if (!(rise > minContrast) || sw <= 0) return false;
    if (isolation) {
        double out = 0;
        for (int i = 0; i < kN; ++i) if (i < lo || i > hi) out += std::fabs(d[i]) * kStep;
        *isolation = (lo == 0 || hi == kN - 1) ? 1e9 : out / rise;
    }
    const double m = st / sw;
    width = std::sqrt((std::max)(0.0, stt / sw - m * m));
    return true;
}

inline double Median(std::vector<double> v) {
    if (v.empty()) return 0;
    std::nth_element(v.begin(), v.begin() + (long)(v.size() / 2), v.end());
    return v[v.size() / 2];
}

} // namespace detail

// AutoStakkert's image to luminance on QUICK STACK's grid. recW/recH:
// the recording; bayer: whether QUICK STACK used superpixels.
inline bool ToGrid(const imageread::Image& im, int recW, int recH, bool bayer, Plane& out,
                   double& scale, double& factor, std::string& err) {
    (void)recH;
    if (im.w <= 0 || im.h <= 0 || im.channels <= 0) { err = "empty image"; return false; }
    const double s = (double)im.w / recW;
    scale = 0;
    for (double k : {1.0, 1.5, 2.0, 3.0}) if (detail::Near(s, k, 0.03)) scale = k;
    if (scale == 0) {
        if (s < 1.0) scale = 1.0;   // cropped, not resized
        else { err = "AutoStakkert's image is " + std::to_string(im.w) + " wide against a " + std::to_string(recW) +
                     "-pixel recording: not 1x, 1.5x, 2x or 3x"; return false; }
    }
    factor = scale * (bayer ? 2.0 : 1.0);
    std::vector<float> lum((size_t)im.w * im.h);
    for (size_t i = 0; i < lum.size(); ++i) {
        float s3 = 0;
        for (int c = 0; c < im.channels; ++c) s3 += im.px[i * (size_t)im.channels + (size_t)c];
        lum[i] = s3 / (float)im.channels;
    }
    if (factor == 1.0) { out.w = im.w; out.h = im.h; out.v = std::move(lum); return true; }
    detail::Downsample(lum, im.w, im.h, factor, out.v, out.w, out.h);
    if (out.w < 16 || out.h < 16) { err = "image too small on the stack grid"; return false; }
    return true;
}

// The comparison itself. qs: QUICK STACK's luminance on its grid; valid:
// where it has enough frames; as: AutoStakkert's luminance on the same
// grid scale (any size).
inline Comparison CompareLum(const Plane& qs, const std::vector<uint8_t>& valid, const Plane& as, bool surface,
                             const Options& opt = {}) {
    namespace qd = quickstack::detail;
    Comparison c;
    c.surface = surface;
    c.gridW = qs.w; c.gridH = qs.h;
    const int sw = qs.w, sh = qs.h;
    if (sw < 32 || sh < 32 || as.w < 16 || as.h < 16) { c.error = "images too small to compare"; return c; }

    // 1. A canvas the size of QUICK STACK's, holding AS at a whole-pixel
    //    first guess (edges repeated so correlation sees no step).
    int ox = (sw - as.w) / 2, oy = (sh - as.h) / 2;
    if (!surface) {
        const auto mq = qd::Measure(qs.v, sw, sh), ma = qd::Measure(as.v, as.w, as.h);
        if (mq.surface || ma.surface || mq.score <= 0 || ma.score <= 0) {
            surface = c.surface = true;   // what it is decides, not what we were told
        } else {
            ox = (int)std::lround(mq.x - ma.x); oy = (int)std::lround(mq.y - ma.y);
        }
    }
    auto canvasAt = [&](int dx, int dy, std::vector<float>& cv, std::vector<uint8_t>& in) {
        cv.resize((size_t)sw * sh); in.assign((size_t)sw * sh, 0);
        for (int y = 0; y < sh; ++y)
            for (int x = 0; x < sw; ++x) {
                const int ax = x - dx, ay = y - dy;
                in[(size_t)y * sw + x] = ax >= 0 && ay >= 0 && ax < as.w && ay < as.h;
                cv[(size_t)y * sw + x] = as.At(std::clamp(ax, 0, as.w - 1), std::clamp(ay, 0, as.h - 1));
            }
    };
    std::vector<float> cv, qb, cb;
    std::vector<uint8_t> inAs;
    qd::Blur5(qs.v, qb, sw, sh);
    if (surface) {
        // Coarse: both at a quarter size, searched over a quarter of the frame.
        canvasAt(ox, oy, cv, inAs);
        qd::Blur5(cv, cb, sw, sh);
        std::vector<float> qsm, csm;
        int tw = 0, th = 0;
        detail::Downsample(qb, sw, sh, 4.0, qsm, tw, th);
        detail::Downsample(cb, sw, sh, 4.0, csm, tw, th);
        if (tw >= 16 && th >= 16) {
            float dx = 0, dy = 0;
            const int rad = (std::max)(4, (std::min)(tw, th) / 4);
            qd::Refine(qsm, csm, tw, th, tw / 4, th / 4, tw - 1 - tw / 4, th - 1 - th / 4, 0, 0, rad, dx, dy);
            ox += (int)std::lround(dx * 4); oy += (int)std::lround(dy * 4);
        }
    }
    canvasAt(ox, oy, cv, inAs);
    qd::Blur5(cv, cb, sw, sh);

    // 2. To a fraction of a pixel, on the target (or the middle half).
    int x0, y0, x1, y1;
    if (surface) { x0 = sw / 4; x1 = sw - 1 - sw / 4; y0 = sh / 4; y1 = sh - 1 - sh / 4; }
    else {
        const auto mq = qd::Measure(qs.v, sw, sh);
        x0 = mq.x0; y0 = mq.y0; x1 = mq.x1; y1 = mq.y1;
    }
    float dx = 0, dy = 0;
    c.ncc = qd::Refine(qb, cb, sw, sh, x0, y0, x1, y1, 0, 0, 6, dx, dy);
    if (c.ncc < 0.8f) {
        char b[160];
        std::snprintf(b, sizeof b, "the two stacks do not line up (correlation %.2f): is it the same recording?", c.ncc);
        c.error = b;
        return c;
    }
    c.shiftX = (float)ox + dx; c.shiftY = (float)oy + dy;
    std::vector<float> rgb3((size_t)sw * sh * 3), sh3(rgb3.size()), tmp(rgb3.size());
    for (size_t i = 0; i < cv.size(); ++i) rgb3[i * 3] = rgb3[i * 3 + 1] = rgb3[i * 3 + 2] = cv[i];
    livestack::ShiftCubic(rgb3.data(), sh3.data(), tmp.data(), sw, sh, dx, dy);
    Plane a;
    a.w = sw; a.h = sh; a.v.resize(cv.size());
    for (size_t i = 0; i < cv.size(); ++i) a.v[i] = sh3[i * 3];

    // 3. Where both have data: QS's mask, AS's footprint moved by the
    //    shift, less three pixels for the cubic's reach.
    std::vector<uint8_t> both((size_t)sw * sh, 0);
    const int m = 3 + (int)std::ceil((std::max)(std::fabs(dx), std::fabs(dy)));
    for (int y = m; y < sh - m; ++y)
        for (int x = m; x < sw - m; ++x) {
            bool ok = valid[(size_t)y * sw + x] != 0;
            for (int j = -m; ok && j <= m; j += m) for (int i = -m; ok && i <= m; i += m)
                ok = inAs[(size_t)(y + j) * sw + (x + i)] && valid[(size_t)(y + j) * sw + (x + i)];
            both[(size_t)y * sw + x] = ok;
        }

    // 4. The box: the target's, or the biggest middle box that is all common.
    auto boxOk = [&](int bx0, int by0, int bx1, int by1) {
        if (bx0 < 0 || by0 < 0 || bx1 >= sw || by1 >= sh || bx1 - bx0 < 15 || by1 - by0 < 15) return false;
        for (int y = by0; y <= by1; ++y) for (int x = bx0; x <= bx1; ++x) if (!both[(size_t)y * sw + x]) return false;
        return true;
    };
    if (surface) { x0 = 0; y0 = 0; x1 = sw - 1; y1 = sh - 1; }
    for (int k = 0; k < 400 && !boxOk(x0, y0, x1, y1); ++k) {
        const int ix = (std::max)(1, (x1 - x0) / 50), iy = (std::max)(1, (y1 - y0) / 50);
        x0 += ix; x1 -= ix; y0 += iy; y1 -= iy;
        if (x1 - x0 < 15 || y1 - y0 < 15) break;
    }
    if (!boxOk(x0, y0, x1, y1)) { c.error = "no common area big enough to measure"; return c; }
    // An FFT over more than 1024 pixels a side adds time and no information.
    if (x1 - x0 + 1 > 1024) { const int cx = (x0 + x1) / 2; x0 = cx - 512; x1 = cx + 511; }
    if (y1 - y0 + 1 > 1024) { const int cy = (y0 + y1) / 2; y0 = cy - 512; y1 = cy + 511; }
    c.bx0 = x0; c.by0 = y0; c.bx1 = x1; c.by1 = y1;

    // 5. AS into QS's units: a straight line between the blurred pair.
    {
        std::vector<float> qq, aa, t1;
        qd::Blur5(qs.v, t1, sw, sh); qd::Blur5(t1, qq, sw, sh);
        qd::Blur5(a.v, t1, sw, sh);  qd::Blur5(t1, aa, sw, sh);
        double sx = 0, sy = 0, sxx = 0, syy = 0, sxy = 0; long long n = 0;
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x) {
                const double u = qq[(size_t)y * sw + x], v = aa[(size_t)y * sw + x];
                sx += u; sy += v; sxx += u * u; syy += v * v; sxy += u * v; ++n;
            }
        const double vx = sxx - sx * sx / n, vy = syy - sy * sy / n, cxy = sxy - sx * sy / n;
        if (vx <= 0 || vy <= 0) { c.error = "a flat image: nothing to compare"; return c; }
        c.gain = cxy / vx;
        c.offset = (sy - c.gain * sx) / n;
        c.lowCorr = cxy / std::sqrt(vx * vy);
        if (c.gain <= 0 || c.lowCorr < 0.9) {
            char b[160];
            std::snprintf(b, sizeof b, "the two stacks' light does not match (correlation %.2f)", c.lowCorr);
            c.error = b;
            return c;
        }
        for (float& v : a.v) v = (float)((v - c.offset) / c.gain);
    }

    // 6. Noise, then power in the bands.
    c.noiseQs = detail::NoiseSigma(qs, x0, y0, x1, y1);
    c.noiseAs = detail::NoiseSigma(a, x0, y0, x1, y1);
    detail::BandPower(qs, x0, y0, x1, y1, c.noiseQs, c.bandQs);
    detail::BandPower(a, x0, y0, x1, y1, c.noiseAs, c.bandAs);
    for (int b = 0; b < kBands; ++b)
        if (kBandEdge[b] >= kDetailLo - 1e-9 && kBandEdge[b + 1] <= kDetailHi + 1e-9) { c.hfQs += c.bandQs[b]; c.hfAs += c.bandAs[b]; }
    c.hfRatio = c.hfAs > 0 ? c.hfQs / c.hfAs : 0.0;

    // 7. Edges: QS's strongest, spaced, the same places read in both.
    {
        Plane qbp; qbp.w = sw; qbp.h = sh; qbp.v = qb;
        struct Cand { float mag; int x, y; float nx, ny; };
        std::vector<Cand> cand;
        const int e = 8;
        for (int y = (std::max)(y0, e); y <= (std::min)(y1, sh - 1 - e); ++y)
            for (int x = (std::max)(x0, e); x <= (std::min)(x1, sw - 1 - e); ++x) {
                if (!both[(size_t)y * sw + x]) continue;
                const float gx = 0.5f * (qbp.At(x + 1, y) - qbp.At(x - 1, y)), gy = 0.5f * (qbp.At(x, y + 1) - qbp.At(x, y - 1));
                const float mag = std::sqrt(gx * gx + gy * gy);
                if (mag <= 0) continue;
                // Keep only the crest across the edge.
                const int sx = (int)std::lround(gx / mag), sy = (int)std::lround(gy / mag);
                auto magAt = [&](int u, int v) {
                    const float hx = 0.5f * (qbp.At(u + 1, v) - qbp.At(u - 1, v)), hy = 0.5f * (qbp.At(u, v + 1) - qbp.At(u, v - 1));
                    return std::sqrt(hx * hx + hy * hy);
                };
                if (mag < magAt(x + sx, y + sy) || mag < magAt(x - sx, y - sy)) continue;
                cand.push_back({mag, x, y, gx / mag, gy / mag});
            }
        std::sort(cand.begin(), cand.end(), [](const Cand& p, const Cand& q) { return p.mag > q.mag; });
        if (cand.size() > 40000) cand.resize(40000);
        // Strongest first; kept only where QS shows a real step (flat
        // either side), spaced apart, and AS has a step there too.
        std::vector<const Cand*> keep;
        std::vector<double> wq, wa;
        const int spacing = (std::max)(6, (std::min)(x1 - x0, y1 - y0) / 40);
        // Only steps at least half as strong as the strongest: soft
        // structure (belt shading, albedo washes) has its own width,
        // which hides the blur being measured.
        const float floorMag = cand.empty() ? 0.0f : kStepStrength * cand.front().mag;
        for (const auto& k : cand) {
            if ((int)keep.size() >= opt.maxEdges || k.mag < floorMag) break;
            bool clear = true;
            for (const Cand* q : keep)
                if (std::abs(q->x - k.x) < spacing && std::abs(q->y - k.y) < spacing) { clear = false; break; }
            if (!clear) continue;
            double w1 = 0, w2 = 0, flat = 1;
            if (!detail::StepWidth(qs, k.x, k.y, k.nx, k.ny, 6.0 * c.noiseQs, w1, &flat) || flat > kStepIsolation) continue;
            if (!detail::StepWidth(a, k.x, k.y, k.nx, k.ny, 6.0 * c.noiseAs, w2)) continue;
            keep.push_back(&k);
            wq.push_back(w1); wa.push_back(w2);
        }
        c.edges = (int)wq.size();
        c.widthQs = detail::Median(wq);
        c.widthAs = detail::Median(wa);
        c.edgeRatio = c.widthQs > 0 ? c.widthAs / c.widthQs : 0.0;
    }

    // 8. The proposed reading.
    char b[240];
    const bool hfLoses = c.hfRatio < opt.loseHf, edgeLoses = c.edges >= 10 && c.edgeRatio < opt.loseEdge;
    c.loses = hfLoses || edgeLoses;
    if (c.edges < 10)
        std::snprintf(b, sizeof b, "%s on detail power (%.2f of AutoStakkert's); too few clean edges (%d) to judge width",
                      hfLoses ? "QUICK STACK loses" : "QUICK STACK holds", c.hfRatio, c.edges);
    else {
        const double pct = std::fabs(1.0 / c.edgeRatio - 1.0) * 100.0;
        char e[64];
        if (pct < 1.0) std::snprintf(e, sizeof e, "edges as wide as AutoStakkert's");
        else std::snprintf(e, sizeof e, "edges %.0f%% %s than AutoStakkert's", pct, c.edgeRatio < 1 ? "wider" : "narrower");
        std::snprintf(b, sizeof b, "QUICK STACK %s: detail power %.2f of AutoStakkert's, %s",
                      c.loses ? "loses" : "holds", c.hfRatio, e);
    }
    c.verdict = b;

    // 9. A picture: the box from each, one stretch.
    {
        std::vector<float> s;
        for (int y = y0; y <= y1; y += 2) for (int x = x0; x <= x1; x += 2) s.push_back(qs.At(x, y));
        const float lo = qd::Percentile(s, 0.01), hi = (std::max)(lo + 1.0f, qd::Percentile(s, 0.999));
        const int bw = x1 - x0 + 1, bh = y1 - y0 + 1, gap = 4;
        c.picW = bw * 2 + gap; c.picH = bh;
        c.picture.assign((size_t)c.picW * c.picH * 3, 40);
        for (int y = 0; y < bh; ++y)
            for (int x = 0; x < bw; ++x)
                for (int k = 0; k < 2; ++k) {
                    const float v = (k ? a : qs).At(x0 + x, y0 + y);
                    const uint8_t g = (uint8_t)std::clamp((v - lo) / (hi - lo) * 255.0f + 0.5f, 0.0f, 255.0f);
                    uint8_t* d = &c.picture[((size_t)y * c.picW + x + k * (bw + gap)) * 3];
                    d[0] = d[1] = d[2] = g;
                }
    }
    c.ok = true;
    return c;
}

// From a finished QUICK STACK and AutoStakkert's image.
inline Comparison Compare(const quickstack::Result& r, bool bayer, const imageread::Image& asImage,
                          const Options& opt = {}) {
    Comparison c;
    if (!r.ok) { c.error = "QUICK STACK failed: " + r.error; return c; }
    Plane qs;
    qs.w = r.sw; qs.h = r.sh; qs.v.resize((size_t)r.sw * r.sh);
    for (size_t i = 0; i < qs.v.size(); ++i) qs.v[i] = (r.stack[i * 3] + r.stack[i * 3 + 1] + r.stack[i * 3 + 2]) / 3.0f;
    int maxCov = 0;
    for (int n : r.coverage) maxCov = (std::max)(maxCov, n);
    std::vector<uint8_t> valid(qs.v.size(), 0);
    for (size_t i = 0; i < valid.size(); ++i) valid[i] = r.coverage[i] > 0 && r.coverage[i] * 10 >= maxCov * 9;
    Plane as;
    double scale = 1, factor = 1;
    std::string err;
    if (!ToGrid(asImage, r.width, r.height, bayer, as, scale, factor, err)) { c.error = err; return c; }
    c = CompareLum(qs, valid, as, r.surface, opt);
    c.asW = asImage.w; c.asH = asImage.h; c.asChannels = asImage.channels;
    c.asScale = scale; c.binFactor = factor;
    return c;
}

// ── Finding AutoStakkert's output ──────────────────────────

struct AsOutput {
    std::string path;     // the image
    int percent = 0;      // from its AS_Pnn folder
};

inline std::string Lower(std::string s) {
    for (char& ch : s) ch = (char)std::tolower((unsigned char)ch);
    return s;
}

// AutoStakkertRunner writes <recording>_AS\AS_Pnn\<image>. Every image
// in such a folder, sharpened ones ("_conv") left out, nearest the wanted
// percentage first (ties: the smaller).
inline std::vector<AsOutput> FindAsOutputs(const std::string& serPath, double wantPercent = 25.0) {
    namespace fs = std::filesystem;
    std::vector<AsOutput> out;
    const fs::path dir = quickstack::BaseOf(serPath) + "_AS";
    std::error_code ec;
    if (!fs::is_directory(dir, ec)) return out;
    for (const auto& sub : fs::directory_iterator(dir, ec)) {
        if (!sub.is_directory(ec)) continue;
        const std::string name = sub.path().filename().string();
        if (name.size() < 5 || name.rfind("AS_P", 0) != 0) continue;
        const int pct = std::atoi(name.c_str() + 4);
        if (pct < 1 || pct > 100) continue;
        std::vector<std::string> files;
        for (const auto& f : fs::directory_iterator(sub.path(), ec)) {
            if (!f.is_regular_file(ec)) continue;
            const std::string fn = Lower(f.path().filename().string()), ext = Lower(f.path().extension().string());
            if (ext != ".tif" && ext != ".tiff" && ext != ".png" && ext != ".fit" && ext != ".fits") continue;
            if (fn.find("_conv") != std::string::npos || fn.find("sharp") != std::string::npos) continue;
            files.push_back(f.path().string());
        }
        std::sort(files.begin(), files.end());
        for (const auto& f : files) out.push_back({f, pct});
    }
    std::stable_sort(out.begin(), out.end(), [&](const AsOutput& a, const AsOutput& b) {
        const double da = std::fabs(a.percent - wantPercent), db = std::fabs(b.percent - wantPercent);
        if (da != db) return da < db;
        return a.percent < b.percent;
    });
    return out;
}

// ── The fixed test set (Phase183-Plan-Stacking.md, chosen 2026-12-05) ──

struct SetEntry { const char* file; const char* target; };
inline const std::vector<SetEntry>& FixedSet() {
    static const std::vector<SetEntry> s = {
        {"2026-11-24-0946_6-Jupiter_20261124_024456_Light_640x480_16bit_0001.ser", "Jupiter"},
        {"2026-11-24-0345_0-Saturn_20261123_204423_Light_1280x960_16bit_0001.ser", "Saturn"},
        {"2026-11-24-0548_7-Saturn_20261123_224503_Light_640x480_16bit_0001.ser", "Saturn"},
        {"2026-11-24-0442_0-Moon__20261123_214001_Light_1280x960_8bit_0001.ser", "Moon"},
        {"2026-11-24-0423_2-Moon__20261123_212259_Light_3840x2160_8bit_0001.ser", "Moon"},
    };
    return s;
}

// Every file of that name under the folders, first match wins.
inline std::string FindRecording(const std::vector<std::string>& roots, const std::string& name) {
    namespace fs = std::filesystem;
    for (const auto& root : roots) {
        std::error_code ec;
        const fs::path direct = fs::path(root) / name;
        if (fs::is_regular_file(direct, ec)) return direct.string();
        fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, ec), end;
        for (; !ec && it != end; it.increment(ec))
            if (it->path().filename().string() == name && it->is_regular_file(ec)) return it->path().string();
    }
    return "";
}

// ── Pixel sample clips (phase 196.2) ───────────────────────
// The test set's second source: every clip the app kept beside
// telemetry.db (<TelemetryDir>\samples\<night>\<run>\<run>_clipN.ser),
// so the harness runs on real frames after the SERs are deleted. The
// target is the `target = ` line of <run>_samples.txt beside the clip.

struct SampleClip { std::string ser, target; };

// "<run>_clip300.ser" -> "<run>"; "" when the name is not a clip's.
inline std::string ClipStem(const std::string& filename) {
    const std::string low = Lower(filename);
    if (low.size() < 10 || low.compare(low.size() - 4, 4, ".ser") != 0) return "";
    const size_t at = low.rfind("_clip");
    if (at == std::string::npos || at == 0) return "";
    const size_t digits = at + 5, end = low.size() - 4;
    if (digits >= end) return "";
    for (size_t i = digits; i < end; ++i) if (low[i] < '0' || low[i] > '9') return "";
    return filename.substr(0, at);
}

inline std::vector<SampleClip> FindSampleClips(const std::string& root) {
    namespace fs = std::filesystem;
    std::vector<SampleClip> out;
    std::error_code ec;
    fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, ec), end;
    for (; !ec && it != end; it.increment(ec)) {
        if (!it->is_regular_file(ec)) continue;
        const std::string name = it->path().filename().string();
        const std::string stem = ClipStem(name);
        if (stem.empty()) continue;
        SampleClip c;
        c.ser = it->path().string();
        c.target = "(not known)";
        std::ifstream f(it->path().parent_path() / (stem + "_samples.txt"));
        for (std::string line; f && std::getline(f, line);) {
            if (line.rfind("target = ", 0) != 0) continue;
            std::string t = line.substr(9);
            while (!t.empty() && (t.back() == '\r' || t.back() == ' ')) t.pop_back();
            if (!t.empty()) c.target = t;
            break;
        }
        out.push_back(c);
    }
    std::sort(out.begin(), out.end(), [](const SampleClip& a, const SampleClip& b) { return a.ser < b.ser; });
    return out;
}

// ── One recording, start to finish ─────────────────────────

struct Hooks {
    // Runs AutoStakkert on the recording (Windows: AutoStakkertRunner).
    // Empty: AutoStakkert's output must already be there.
    std::function<bool(const std::string& ser, std::string& err)> runAutoStakkert;
    std::function<void(const std::string&)> log;
};

struct RunRow {
    std::string ser, target, asImage;
    int percent = 0;
    int frames = 0, used = 0;
    bool ranAs = false;
    Comparison cmp;
    std::string error;   // empty when compared
};

inline std::string Text(const Comparison& c) {
    char b[1024];
    std::string s;
    if (!c.ok) return "  not compared: " + c.error + "\n";
    std::snprintf(b, sizeof b,
                  "  AutoStakkert's image %dx%d (%d plane%s), %.3gx the recording, averaged %.3g:1 onto the %dx%d stack grid\n"
                  "  lined up: shift %.2f, %.2f px, correlation %.3f; light AS = %.4g x QS %+.4g (r %.3f)\n"
                  "  measured box %d,%d to %d,%d (%s); noise sigma QS %.3g, AS %.3g\n",
                  c.asW, c.asH, c.asChannels, c.asChannels == 1 ? "" : "s", c.asScale, c.binFactor, c.gridW, c.gridH,
                  c.shiftX, c.shiftY, c.ncc, c.gain, c.offset, c.lowCorr, c.bx0, c.by0, c.bx1, c.by1,
                  c.surface ? "surface" : "disc", c.noiseQs, c.noiseAs);
    s += b;
    s += "  power by frequency, noise removed, QS / AS:";
    for (int k = 0; k < kBands; ++k) {
        std::snprintf(b, sizeof b, "  %.2f-%.2f %.2f", kBandEdge[k], kBandEdge[k + 1],
                      c.bandAs[k] > 0 ? c.bandQs[k] / c.bandAs[k] : 0.0);
        s += b;
    }
    std::snprintf(b, sizeof b,
                  "\n  detail power (0.08-0.35 cycles/px) QS/AS %.3f; edges %d, step width QS %.2f px, AS %.2f px (AS/QS %.3f)\n"
                  "  %s\n",
                  c.hfRatio, c.edges, c.widthQs, c.widthAs, c.edgeRatio, c.verdict.c_str());
    s += b;
    return s;
}

inline RunRow RunOne(const std::string& ser, const std::string& target, double percent, const std::string& asImagePath,
                     bool files, const Hooks& hk, const Options& opt = {}) {
    RunRow row;
    row.ser = ser; row.target = target;
    auto log = [&](const std::string& s) { if (hk.log) hk.log(s); };
    std::string asPath = asImagePath;
    row.percent = (int)std::lround(percent);
    if (asPath.empty()) {
        auto found = FindAsOutputs(ser, percent);
        if (found.empty() && hk.runAutoStakkert) {
            log("running AutoStakkert on " + ser + " (minutes for a large file)");
            std::string err;
            if (!hk.runAutoStakkert(ser, err)) { row.error = "AutoStakkert: " + err; return row; }
            row.ranAs = true;
            found = FindAsOutputs(ser, percent);
        }
        if (found.empty()) {
            row.error = hk.runAutoStakkert ? "AutoStakkert wrote no image" :
                        "no AutoStakkert output in " + quickstack::BaseOf(ser) + "_AS\\AS_Pnn";
            return row;
        }
        asPath = found.front().path;
        row.percent = found.front().percent;
    }
    row.asImage = asPath;
    imageread::Image im;
    std::string err;
    if (!imageread::Read(asPath, im, err)) { row.error = err; return row; }
    log("QUICK STACK, best " + std::to_string(row.percent) + "%, on " + ser);
    quickstack::Options qo;
    qo.percent = row.percent;
    const quickstack::Result r = quickstack::Run(ser, qo);
    if (!r.ok) { row.error = "QUICK STACK: " + r.error; return row; }
    row.frames = (int)r.frames; row.used = r.used;
    bool bayer = false;
    {
        ser::Reader rd;
        if (rd.Open(ser)) bayer = rd.GetInfo().IsBayer();
    }
    row.cmp = Compare(r, bayer, im, opt);
    if (!row.cmp.ok) { row.error = row.cmp.error; }
    if (files) {
        const std::string base = quickstack::BaseOf(ser) + "_harness";
        std::ofstream(base + ".txt") << "stack_harness " << ser << "\n  AutoStakkert: " << asPath << "\n  QUICK STACK best "
                                     << row.percent << "%: " << r.used << " of " << r.frames << " frames\n"
                                     << Text(row.cmp);
        if (row.cmp.ok) quickstack::WritePpm(base + ".ppm", row.cmp.picture, row.cmp.picW, row.cmp.picH);
        quickstack::SaveOutputs(r, ser, row.percent);
    }
    return row;
}

// The CSV of a set, one row per recording.
inline std::string Csv(const std::vector<RunRow>& rows) {
    std::string s = "target,recording,autostakkert_image,percent,frames,used,ran_autostakkert,compared,"
                    "detail_power_ratio,edge_ratio,edges,width_qs,width_as,shift_x,shift_y,ncc,loses,verdict_or_error\n";
    char b[512];
    for (const auto& r : rows) {
        std::string note = r.error.empty() ? r.cmp.verdict : r.error;
        for (char& ch : note) if (ch == ',' || ch == '"' || ch == '\n') ch = ';';
        std::snprintf(b, sizeof b, "%s,%s,%s,%d,%d,%d,%d,%d,%.4f,%.4f,%d,%.3f,%.3f,%.2f,%.2f,%.4f,%d,",
                      r.target.c_str(), std::filesystem::path(r.ser).filename().string().c_str(),
                      std::filesystem::path(r.asImage).filename().string().c_str(), r.percent, r.frames, r.used,
                      r.ranAs ? 1 : 0, r.cmp.ok ? 1 : 0, r.cmp.hfRatio, r.cmp.edgeRatio, r.cmp.edges, r.cmp.widthQs,
                      r.cmp.widthAs, r.cmp.shiftX, r.cmp.shiftY, r.cmp.ncc, r.cmp.loses ? 1 : 0);
        s += b;
        s += note + "\n";
    }
    return s;
}

// Gate G1 as proposed: QUICK STACK loses visibly when it loses on most
// of the recordings compared, and at least three were.
inline std::string GateText(const std::vector<RunRow>& rows) {
    int compared = 0, lost = 0;
    for (const auto& r : rows) if (r.cmp.ok) { ++compared; lost += r.cmp.loses ? 1 : 0; }
    char b[400];
    if (compared < 3)
        std::snprintf(b, sizeof b, "Gate G1: not decided, %d recording%s compared (three are needed: a planet, a second planet or night, the Moon).",
                      compared, compared == 1 ? "" : "s");
    else if (lost * 2 > compared)
        std::snprintf(b, sizeof b, "Gate G1 (proposed): QUICK STACK loses on %d of %d, so multi-point alignment (183.4) comes straight after 183.3. The owner decides.",
                      lost, compared);
    else
        std::snprintf(b, sizeof b, "Gate G1 (proposed): QUICK STACK holds on %d of %d, so 183.4 can wait for the planetary release's other work. The owner decides.",
                      compared - lost, compared);
    return b;
}

// The clips' line, apart from gate G1 (which is the fixed set's).
inline std::string ClipsText(const std::vector<RunRow>& rows) {
    int compared = 0, lost = 0;
    for (const auto& r : rows) if (r.cmp.ok) { ++compared; lost += r.cmp.loses ? 1 : 0; }
    char b[300];
    if (rows.empty()) std::snprintf(b, sizeof b, "Pixel sample clips: none found.");
    else std::snprintf(b, sizeof b, "Pixel sample clips: %d of %zu compared; QUICK STACK holds on %d, loses on %d.",
                       compared, rows.size(), compared - lost, lost);
    return b;
}

inline std::string StampNow() {
    std::time_t t = std::time(nullptr);
    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &t);
#else
    localtime_r(&t, &tm);
#endif
    char b[32];
    std::strftime(b, sizeof b, "%Y%m%d-%H%M", &tm);
    return b;
}

} // namespace raduk::core::stackharness
