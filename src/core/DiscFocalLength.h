#pragma once
// ============================================================
// DiscFocalLength.h -- the working focal length, measured on Jupiter
//
// 2026-12-14, the owner's ask ("Add auto focal length"). The camera
// sits on a Celestron T-adapter (#93644), not at the 8SE's design back
// focus, and an SCT's focal length moves with back focus: further back,
// longer. 2032 mm is the design figure, not this train's. A Barlow
// added later changes it again. Jupiter's apparent equatorial diameter
// is known for any moment, so its disc is a ruler that is in the frame
// on every Jupiter night:
//
//   image scale (arcsec/px) = apparent diameter (arcsec) / disc (px)
//   focal length (mm)       = 206.264806 x pixel um / image scale
//
// This file measures the disc. It is the C++ twin of
// tools/disc_focal_length.py (the same steps, the same names), which is
// what measured the owner's Dec 12 SERs; the self-tests of both run the
// same synthetic discs. Pure: no Windows, no ephemeris (the caller
// supplies the apparent diameter, from sky::PlanetApparentSizeAt).
//
// The steps, and why each is there:
//   1. Green only. A colour camera's two G sites per 2x2 cell are
//      averaged; atmospheric dispersion stretches a full-colour disc by
//      up to a couple of arcseconds toward the horizon, green is one
//      narrow band. Measured in green-cell units, doubled at the end.
//   2. Each frame is cut out around its disc and centred on it to a
//      fraction of a pixel; the sharpest 40 of 2000 are averaged. Raw
//      frames, never a sharpened stack: sharpening moves the limb.
//   3. The limb is found on 360 rays (steepest fall) and an ellipse of
//      Jupiter's own axis ratio fitted to it, robustly (moons and noise
//      rejected): the centre and the direction of the equator.
//   4. Phase. Away from opposition a sliver of one equatorial end is
//      unlit (9.7 degrees on 2026-12-13, about 0.7% of the width). The
//      fit is made twice, each leaving one end out; the larger is the
//      lit limb, and the unlit end is left out of step 5 too.
//   5. The steepest fall is NOT the limb: limb darkening and seeing pull
//      it inward, by a pixel or more on this rig (2% of the width, which
//      is the size of what is being measured). So the radial profile, in
//      the ellipse's own coordinates, is fitted with a model disc --
//      brightness (1 - r^2/R^2)^(p/2), blurred by a Gaussian, on a
//      background -- and R is that fit's.
//   6. Uncertainty: five interleaved groups of frames measured apart
//      (statistical), the profile fit over a narrower range, and the
//      same disc from three times as many, softer frames (model). A sound
//      measurement does not grow with the blur.
//
// What it cannot see: the ephemeris (sky::PlanetApparentSizeAt agrees
// with JPL Horizons to 0.03% on 2026-12-13), refraction squashing the
// disc vertically (about 0.1% at 30 degrees altitude), the visible limb
// sitting a little above the 1-bar radius the diameter is computed for
// (about 0.1%). All small against the few percent this is for.
//
// Gated by tests/disc_focal_length.cpp.
// ============================================================

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "SerReader.h"

namespace raduk::core::discfl {

inline constexpr double kPi              = 3.14159265358979323846;
inline constexpr double kArcsecPerRadMm   = 206.264806;      // 206264.806"/rad, um -> mm
inline constexpr double kJupiterAxisRatio = 66854.0 / 71492.0;  // polar / equatorial, 1 bar
// A measurement is used only when its 1-sigma is under this share of it.
inline constexpr double kMaxRelSigma = 0.01;

struct Image {
    int w = 0, h = 0;
    std::vector<float> px;
    float at(int x, int y) const { return px[(size_t)y * w + x]; }
    float& at(int x, int y) { return px[(size_t)y * w + x]; }
};

// ── Small numerics ───────────────────────────────────────────

inline double Bilinear(const Image& im, double x, double y) {
    x = (std::min)((std::max)(x, 0.0), im.w - 1.001);
    y = (std::min)((std::max)(y, 0.0), im.h - 1.001);
    const int x0 = (int)x, y0 = (int)y;
    const double fx = x - x0, fy = y - y0;
    return (1 - fx) * (1 - fy) * im.at(x0, y0) + fx * (1 - fy) * im.at(x0 + 1, y0)
         + (1 - fx) * fy * im.at(x0, y0 + 1) + fx * fy * im.at(x0 + 1, y0 + 1);
}

inline double Median(std::vector<double> v) {
    if (v.empty()) return 0.0;
    const size_t m = v.size() / 2;
    std::nth_element(v.begin(), v.begin() + m, v.end());
    double hi = v[m];
    if (v.size() % 2) return hi;
    const double lo = *std::max_element(v.begin(), v.begin() + m);
    return 0.5 * (lo + hi);
}

inline double Percentile(const Image& im, double q) {
    std::vector<float> v = im.px;
    const size_t k = (size_t)std::clamp(q / 100.0 * (v.size() - 1), 0.0, (double)(v.size() - 1));
    std::nth_element(v.begin(), v.begin() + k, v.end());
    return v[k];
}

inline double Background(const Image& im) {
    std::vector<double> b;
    for (int x = 0; x < im.w; ++x)
        for (int k = 0; k < 3; ++k) { b.push_back(im.at(x, k)); b.push_back(im.at(x, im.h - 1 - k)); }
    for (int y = 0; y < im.h; ++y)
        for (int k = 0; k < 3; ++k) { b.push_back(im.at(k, y)); b.push_back(im.at(im.w - 1 - k, y)); }
    return Median(b);
}

// Solve A x = b, n <= 8, Gaussian elimination with partial pivoting.
inline bool Solve(std::vector<double> A, std::vector<double> b, int n, std::vector<double>& x) {
    if (n <= 0 || A.size() < (size_t)n * n || b.size() < (size_t)n) return false;
    for (int c = 0; c < n; ++c) {
        int p = c;
        for (int r = c + 1; r < n; ++r) if (std::fabs(A[r * n + c]) > std::fabs(A[p * n + c])) p = r;
        if (std::fabs(A[p * n + c]) < 1e-300) return false;
        if (p != c) { for (int k = 0; k < n; ++k) std::swap(A[c * n + k], A[p * n + k]); std::swap(b[c], b[p]); }
        for (int r = c + 1; r < n; ++r) {
            const double f = A[r * n + c] / A[c * n + c];
            for (int k = c; k < n; ++k) A[r * n + k] -= f * A[c * n + k];
            b[r] -= f * b[c];
        }
    }
    x.assign((size_t)n, 0.0);
    for (int r = n - 1; r >= 0; --r) {
        double s = b[r];
        for (int k = r + 1; k < n; ++k) s -= A[r * n + k] * x[k];
        x[r] = s / A[r * n + r];
    }
    return true;
}

// Levenberg-Marquardt on residuals, numeric Jacobian.
template <class F>
inline double Lm(F&& res, std::vector<double>& p, int iters = 60) {
    const int n = (int)p.size();
    std::vector<double> r = res(p);
    auto sq = [](const std::vector<double>& v) { double s = 0; for (double e : v) s += e * e; return s; };
    double cost = sq(r), lam = 1e-3;
    for (int it = 0; it < iters; ++it) {
        const size_t m = r.size();
        std::vector<double> J(m * n);
        for (int j = 0; j < n; ++j) {
            const double d = 1e-6 * (std::max)(1.0, std::fabs(p[j]));
            std::vector<double> pp = p; pp[j] += d;
            const std::vector<double> rj = res(pp);
            for (size_t i = 0; i < m; ++i) J[i * n + j] = (rj[i] - r[i]) / d;
        }
        std::vector<double> A(n * n, 0.0), g(n, 0.0);
        for (size_t i = 0; i < m; ++i)
            for (int a = 0; a < n; ++a) {
                g[a] += J[i * n + a] * r[i];
                for (int b = 0; b < n; ++b) A[a * n + b] += J[i * n + a] * J[i * n + b];
            }
        bool improved = false;
        double maxStep = 0;
        for (int t = 0; t < 10; ++t) {
            std::vector<double> Ad = A, mg(n), dp;
            for (int a = 0; a < n; ++a) { Ad[a * n + a] += lam * (A[a * n + a] + 1e-12); mg[a] = -g[a]; }
            if (!Solve(Ad, mg, n, dp)) { lam *= 10; continue; }
            std::vector<double> pn = p;
            for (int a = 0; a < n; ++a) pn[a] += dp[a];
            const std::vector<double> rn = res(pn);
            const double cn = sq(rn);
            maxStep = 0;
            for (double e : dp) maxStep = (std::max)(maxStep, std::fabs(e));
            if (cn < cost) { p = pn; r = rn; cost = cn; lam = (std::max)(lam / 3, 1e-9); improved = true; break; }
            lam *= 10;
        }
        if (!improved || maxStep < 1e-9) break;
    }
    return cost;
}

// ── Green, from a SER frame ──────────────────────────────────

// The green image of one raw frame and how many sensor pixels one of its
// pixels spans. plane16 is ser::ToPlane16's output (a Bayer frame stays a
// mosaic there; RGB is already luminance).
inline Image GreenOf(const std::vector<uint16_t>& plane16, int w, int h, int32_t colorId, int& scale) {
    Image g;
    using namespace raduk::core::ser;
    const bool gOnDiag = colorId == BAYER_GRBG || colorId == BAYER_GBRG;
    if (colorId >= BAYER_RGGB && colorId <= BAYER_BGGR) {
        scale = 2;
        g.w = w / 2; g.h = h / 2;
        g.px.resize((size_t)g.w * g.h);
        for (int y = 0; y < g.h; ++y)
            for (int x = 0; x < g.w; ++x) {
                const size_t r0 = (size_t)(2 * y) * w + 2 * x, r1 = r0 + w;
                const double a = gOnDiag ? plane16[r0] : plane16[r0 + 1];
                const double b = gOnDiag ? plane16[r1 + 1] : plane16[r1];
                g.at(x, y) = (float)(0.5 * (a + b));
            }
        return g;
    }
    scale = 1;
    g.w = w; g.h = h;
    g.px.assign(plane16.begin(), plane16.begin() + (size_t)w * h);
    return g;
}

// ── The disc's shape ─────────────────────────────────────────

struct Rough { bool ok = false; double cx = 0, cy = 0, r = 0, phi = 0, bg = 0; };

// Centre, rough radius and major-axis angle, from the moments of what is
// brighter than `frac` of the way from the sky to the disc.
inline Rough RoughShape(const Image& im, double frac = 0.25) {
    Rough o;
    o.bg = Background(im);
    const double top = Percentile(im, 99.5);
    const double thr = o.bg + frac * (top - o.bg);
    double n = 0, sx = 0, sy = 0, sw = 0, wx = 0, wy = 0;
    for (int y = 0; y < im.h; ++y)
        for (int x = 0; x < im.w; ++x) {
            const double v = im.at(x, y);
            if (v <= thr) continue;
            n += 1; sx += x; sy += y;
            sw += v - o.bg; wx += x * (v - o.bg); wy += y * (v - o.bg);
        }
    if (n < 20) return o;
    o.cx = sx / n; o.cy = sy / n;
    double xx = 0, yy = 0, xy = 0;
    for (int y = 0; y < im.h; ++y)
        for (int x = 0; x < im.w; ++x) {
            if (im.at(x, y) <= thr) continue;
            const double dx = x - o.cx, dy = y - o.cy;
            xx += dx * dx; yy += dy * dy; xy += dx * dy;
        }
    o.phi = 0.5 * std::atan2(2 * xy / n, xx / n - yy / n);
    o.r = std::sqrt(n / kPi);
    // The weighted centroid is what frames are aligned on.
    if (sw > 0) { o.cx = wx / sw; o.cy = wy / sw; }
    o.ok = true;
    return o;
}

struct Pt { double x, y; };

// The steepest fall along each ray from the centre, to a tenth of a step.
inline std::vector<Pt> LimbPoints(const Image& im, double cx, double cy, double r, double stepDeg = 1.0) {
    std::vector<Pt> pts;
    std::vector<double> rs;
    for (double v = 0.55 * r; v < 1.45 * r; v += 0.1) rs.push_back(v);
    const size_t n = rs.size();
    if (n < 12) return pts;
    std::vector<double> prof(n), sm(n), g(n);
    static const double k[5] = {1 / 16.0, 4 / 16.0, 6 / 16.0, 4 / 16.0, 1 / 16.0};
    for (double deg = 0; deg < 360.0; deg += stepDeg) {
        const double t = deg * kPi / 180.0, c = std::cos(t), s = std::sin(t);
        for (size_t i = 0; i < n; ++i) prof[i] = Bilinear(im, cx + rs[i] * c, cy + rs[i] * s);
        for (size_t i = 0; i < n; ++i) {
            double a = 0;
            for (int j = -2; j <= 2; ++j) {
                const long q = (long)i + j;
                a += k[j + 2] * ((q < 0 || q >= (long)n) ? 0.0 : prof[(size_t)q]);
            }
            sm[i] = a;
        }
        for (size_t i = 0; i < n; ++i)
            g[i] = (i == 0) ? sm[1] - sm[0] : (i == n - 1) ? sm[n - 1] - sm[n - 2] : 0.5 * (sm[i + 1] - sm[i - 1]);
        size_t best = 3;
        for (size_t i = 3; i + 3 < n; ++i) if (g[i] < g[best]) best = i;
        if (best < 1 || best + 1 >= n) continue;
        const double den = g[best - 1] - 2 * g[best] + g[best + 1];
        double off = den != 0 ? 0.5 * (g[best - 1] - g[best + 1]) / den : 0.0;
        off = (std::max)(-1.0, (std::min)(1.0, off));
        const double rr = rs[best] + off * 0.1;
        pts.push_back({cx + rr * c, cy + rr * s});
    }
    return pts;
}

// Elliptical distance in equatorial pixels: equal to a on the limb of an
// ellipse of semi-major a along phi and semi-minor q x a. u, v: along and
// across the equator.
inline double EllipseRho(double x, double y, double cx, double cy, double phi, double q,
                         double* u = nullptr, double* v = nullptr) {
    const double c = std::cos(phi), s = std::sin(phi);
    const double uu = (x - cx) * c + (y - cy) * s;
    const double vv = -(x - cx) * s + (y - cy) * c;
    if (u) *u = uu;
    if (v) *v = vv;
    return std::sqrt(uu * uu + (vv / q) * (vv / q));
}

struct Ellipse { double cx = 0, cy = 0, a = 0, phi = 0, q = 1; };

// Robust fit, axis ratio fixed unless freeQ.
inline Ellipse FitEllipse(const std::vector<Pt>& pts, Ellipse e0, bool freeQ = false) {
    std::vector<char> keep(pts.size(), 1);
    std::vector<double> p = {e0.cx, e0.cy, e0.a, e0.phi};
    if (freeQ) p.push_back(e0.q);
    for (int round = 0; round < 4; ++round) {
        auto res = [&](const std::vector<double>& v) {
            std::vector<double> r;
            const double q = freeQ ? v[4] : e0.q;
            for (size_t i = 0; i < pts.size(); ++i)
                if (keep[i]) r.push_back(EllipseRho(pts[i].x, pts[i].y, v[0], v[1], v[3], q) - v[2]);
            return r;
        };
        Lm(res, p);
        const double q = freeQ ? p[4] : e0.q;
        std::vector<double> all(pts.size()), kept;
        for (size_t i = 0; i < pts.size(); ++i) {
            all[i] = EllipseRho(pts[i].x, pts[i].y, p[0], p[1], p[3], q) - p[2];
            if (keep[i]) kept.push_back(all[i]);
        }
        const double med = Median(kept);
        std::vector<double> dev;
        for (double e : kept) dev.push_back(std::fabs(e - med));
        const double mad = 1.4826 * Median(dev) + 1e-6;
        std::vector<char> nk(pts.size());
        size_t cnt = 0;
        bool same = true;
        for (size_t i = 0; i < pts.size(); ++i) {
            nk[i] = std::fabs(all[i] - med) < 3.5 * mad;
            cnt += nk[i];
            same &= nk[i] == keep[i];
        }
        if (cnt < pts.size() / 2) break;
        if (same) break;
        keep = nk;
    }
    Ellipse e;
    e.cx = p[0]; e.cy = p[1]; e.a = std::fabs(p[2]); e.phi = p[3]; e.q = freeQ ? p[4] : e0.q;
    return e;
}

// Points within halfWidth degrees of one end (sign +1 or -1) of the major axis.
inline bool NearEnd(const Pt& pt, const Ellipse& e, int sign, double halfWidthDeg = 50.0) {
    double u = 0, v = 0;
    EllipseRho(pt.x, pt.y, e.cx, e.cy, e.phi, e.q, &u, &v);
    const double ang = std::atan2(v / e.q, u * sign) * 180.0 / kPi;
    return std::fabs(ang) < halfWidthDeg;
}

// ── The limb's profile ───────────────────────────────────────

// A limb-darkened disc's radial profile, blurred by a Gaussian, on a background.
inline std::vector<double> ModelProfile(const std::vector<double>& rho, double R, double sigma,
                                        double p, double A, double bg) {
    std::vector<double> out(rho.size(), bg);
    if (!(R > 1) || rho.empty()) return out;
    const double sg = (std::max)(std::fabs(sigma), 0.05);
    const double lo = (std::min)(*std::min_element(rho.begin(), rho.end()), R - 6 * sg - 2);
    const double hi = (std::max)(*std::max_element(rho.begin(), rho.end()), R + 6 * sg + 2);
    const double step = 0.05;
    const size_t n = (size_t)((hi - lo) / step) + 2;
    std::vector<double> s(n), b(n);
    for (size_t i = 0; i < n; ++i) {
        const double g = lo + i * step;
        const double x = 1.0 - (g / R) * (g / R);
        s[i] = (g < R && x > 0) ? std::pow(x, 0.5 * std::fabs(p)) : 0.0;
    }
    const int half = (int)std::ceil(6 * sg / step);
    std::vector<double> ker(2 * half + 1);
    double ks = 0;
    for (int k = -half; k <= half; ++k) { ker[k + half] = std::exp(-0.5 * (k * step / sg) * (k * step / sg)); ks += ker[k + half]; }
    for (double& e : ker) e /= ks;
    for (size_t i = 0; i < n; ++i) {
        double a = 0;
        for (int k = -half; k <= half; ++k) {
            const long j = (long)i - k;
            a += ker[k + half] * s[(size_t)std::clamp(j, 0L, (long)n - 1)];
        }
        b[i] = a;
    }
    for (size_t i = 0; i < rho.size(); ++i) {
        const double f = (rho[i] - lo) / step;
        const size_t j = (size_t)std::clamp(f, 0.0, (double)(n - 2));
        const double t = (std::min)(1.0, (std::max)(0.0, f - j));
        out[i] = bg + A * (b[j] * (1 - t) + b[j + 1] * t);
    }
    return out;
}

// Median brightness in 0.25 px bins of elliptical radius, the unlit end
// (dropSign) left out.
inline void RadialProfile(const Image& im, const Ellipse& e, int dropSign, double inner, double outer,
                          std::vector<double>& cen, std::vector<double>& med) {
    const double binw = 0.25;
    const double r0 = inner * e.a, r1 = outer * e.a;
    const size_t nb = (size_t)((r1 - r0) / binw) + 1;
    std::vector<std::vector<double>> bins(nb);
    for (int y = 0; y < im.h; ++y)
        for (int x = 0; x < im.w; ++x) {
            double u = 0, v = 0;
            const double rho = EllipseRho(x, y, e.cx, e.cy, e.phi, e.q, &u, &v);
            if (rho <= r0 || rho >= r1) continue;
            if (dropSign) {
                const double ang = std::atan2(v / e.q, u * dropSign) * 180.0 / kPi;
                if (std::fabs(ang) <= 50.0) continue;
            }
            bins[(size_t)((rho - r0) / binw)].push_back(im.at(x, y));
        }
    cen.clear(); med.clear();
    for (size_t i = 0; i < nb; ++i)
        if (bins[i].size() >= 3) { cen.push_back(r0 + (i + 0.5) * binw); med.push_back(Median(bins[i])); }
}

struct ProfileFit { double R = 0, sigma = 0, p = 0, A = 0, bg = 0, rms = 0; };

inline ProfileFit FitProfile(const std::vector<double>& cen, const std::vector<double>& med, double a, double bg0) {
    ProfileFit f;
    if (cen.size() < 10) return f;
    const double top = (std::max)(1e-9, *std::max_element(med.begin(), med.end()));
    auto res = [&](const std::vector<double>& v) {
        std::vector<double> m = ModelProfile(cen, v[0], v[1], v[2], v[3], v[4]);
        for (size_t i = 0; i < m.size(); ++i) m[i] = (m[i] - med[i]) / top;
        return m;
    };
    double bestCost = 1e300;
    std::vector<double> best;
    for (double p0 : {0.4, 1.0})
        for (double s0 : {1.0, 2.5}) {
            std::vector<double> p = {a, s0, p0, top - bg0, bg0};
            const double c = Lm(res, p);
            if (c < bestCost) { bestCost = c; best = p; }
        }
    f.R = best[0]; f.sigma = std::fabs(best[1]); f.p = std::fabs(best[2]); f.A = best[3]; f.bg = best[4];
    f.rms = std::sqrt(bestCost / cen.size());
    return f;
}

// ── One averaged image ───────────────────────────────────────

struct StackMeasure {
    bool   ok = false;
    std::string why;
    double R = 0, Rnarrow = 0;        // the model's equatorial radius, image px
    double edgeA = 0, edgeAOther = 0; // steepest-fall semi-axes, lit and unlit end left out
    double sigma = 0, limbP = 0, rms = 0;
    double freeQ = 0, phiDeg = 0;
    int    limbPoints = 0;
};

inline StackMeasure MeasureStack(const Image& im, double q = kJupiterAxisRatio) {
    StackMeasure m;
    const Rough r = RoughShape(im);
    if (!r.ok) { m.why = "no disc in the image"; return m; }
    const std::vector<Pt> pts = LimbPoints(im, r.cx, r.cy, r.r);
    m.limbPoints = (int)pts.size();
    if (pts.size() < 60) { m.why = "the limb was not found"; return m; }
    Ellipse e0; e0.cx = r.cx; e0.cy = r.cy; e0.a = r.r; e0.phi = r.phi; e0.q = q;
    const Ellipse all = FitEllipse(pts, e0);
    Ellipse lit; int drop = 0;
    double aLit = -1, aOther = -1;
    for (int sgn : {+1, -1}) {
        std::vector<Pt> sel;
        for (const Pt& p : pts) if (!NearEnd(p, all, sgn)) sel.push_back(p);
        const Ellipse f = FitEllipse(sel, all);
        if (f.a > aLit) { if (aLit >= 0) aOther = aLit; aLit = f.a; lit = f; drop = sgn; }
        else aOther = f.a;
    }
    Ellipse fq = lit; fq.a = aLit;
    const Ellipse fr = FitEllipse(pts, fq, true);
    std::vector<double> cen, med, cen2, med2;
    RadialProfile(im, lit, drop, 0.5, 1.35, cen, med);
    const ProfileFit pf = FitProfile(cen, med, aLit, r.bg);
    RadialProfile(im, lit, drop, 0.75, 1.35, cen2, med2);
    const ProfileFit pf2 = FitProfile(cen2, med2, aLit, r.bg);
    if (!(pf.R > 0) || !(pf2.R > 0)) { m.why = "the limb profile could not be fitted"; return m; }
    m.ok = true;
    m.R = pf.R; m.Rnarrow = pf2.R;
    m.edgeA = aLit; m.edgeAOther = aOther;
    m.sigma = pf.sigma; m.limbP = pf.p; m.rms = pf.rms;
    m.freeQ = fr.q;
    m.phiDeg = std::fmod(lit.phi * 180.0 / kPi + 360.0, 180.0);
    // A fit that wandered: the model's R far from the limb it started on.
    if (std::fabs(m.R - aLit) > 0.1 * aLit) { m.ok = false; m.why = "the limb profile fit did not settle"; }
    return m;
}

// ── Frames to crops ──────────────────────────────────────────

// Keeps the `capacity` sharpest frames seen, each cut out around its disc
// and centred on it to a fraction of a pixel. Frames whose disc is too
// near an edge are skipped. Sharpest, because averaging frames that seeing
// has blurred softens the limb: on the owner's Dec 12 SERs the sharper half
// of 300 frames gave a limb blurred by about 4.5 green px, and the model's
// diameter and the edge's disagreed by 11%.
class Stacker {
public:
    explicit Stacker(size_t capacity = 120) : m_cap((std::max)((size_t)5, capacity)) {}

    bool Add(const Image& g, int64_t stamp = 0) {
        const Rough r = RoughShape(g, 0.3);
        if (!r.ok) return false;
        if (m_half == 0) m_half = (int)(r.r * 1.6) + 10;
        const int ix = (int)std::lround(r.cx), iy = (int)std::lround(r.cy);
        if (ix - m_half - 1 < 0 || iy - m_half - 1 < 0 || ix + m_half + 1 >= g.w || iy + m_half + 1 >= g.h) return false;
        // Sharpness on the frame as it is: a sub-pixel shift barely changes it.
        double s = 0;
        for (int y = iy - m_half + 1; y < iy + m_half - 1; ++y)
            for (int x = ix - m_half + 1; x < ix + m_half - 1; ++x) {
                const double gx = 0.5 * (g.at(x + 1, y) - g.at(x - 1, y));
                const double gy = 0.5 * (g.at(x, y + 1) - g.at(x, y - 1));
                s += gx * gx + gy * gy;
            }
        size_t slot = m_items.size();
        if (m_items.size() >= m_cap) {
            slot = 0;
            for (size_t i = 1; i < m_items.size(); ++i) if (m_items[i].sharp < m_items[slot].sharp) slot = i;
            if (s <= m_items[slot].sharp) return true;   // whole, just not among the sharpest
        } else {
            m_items.emplace_back();
        }
        Item& it = m_items[slot];
        it.sharp = s; it.stamp = stamp;
        it.crop.w = it.crop.h = 2 * m_half;
        it.crop.px.resize((size_t)it.crop.w * it.crop.h);
        // Output pixel (x, y) is image pixel (cx - half + x, cy - half + y).
        for (int y = 0; y < it.crop.h; ++y)
            for (int x = 0; x < it.crop.w; ++x)
                it.crop.at(x, y) = (float)Bilinear(g, r.cx - m_half + x, r.cy - m_half + y);
        return true;
    }
    size_t Count() const { return m_items.size(); }

    // Indices of the n sharpest held, sharpest first.
    std::vector<size_t> Sharpest(size_t n) const {
        std::vector<size_t> idx(m_items.size());
        for (size_t i = 0; i < idx.size(); ++i) idx[i] = i;
        std::sort(idx.begin(), idx.end(), [&](size_t a, size_t b) { return m_items[a].sharp > m_items[b].sharp; });
        if (idx.size() > n) idx.resize(n);
        return idx;
    }
    Image Mean(const std::vector<size_t>& which) const {
        Image o;
        if (which.empty()) return o;
        o.w = m_items[which[0]].crop.w; o.h = m_items[which[0]].crop.h;
        o.px.assign((size_t)o.w * o.h, 0.0f);
        for (size_t k : which)
            for (size_t i = 0; i < o.px.size(); ++i) o.px[i] += m_items[k].crop.px[i];
        for (float& v : o.px) v /= (float)which.size();
        return o;
    }
    int64_t Stamp(size_t i) const { return m_items[i].stamp; }

private:
    struct Item { double sharp = 0; int64_t stamp = 0; Image crop; };
    size_t m_cap;
    int m_half = 0;
    std::vector<Item> m_items;
};

// ── The whole measurement ────────────────────────────────────

struct DiscResult {
    bool   ok = false;
    std::string why;
    int    framesUsed = 0;
    int    sensorPxPerImagePx = 1;
    double diameterPx = 0;        // equatorial, sensor pixels
    double sigmaPx = 0, statPx = 0, modelPx = 0;
    double steepestFallPx = 0;    // what the edge alone would have said
    double widerTierPx = 0;       // the same from more, softer frames (0 = not measured)
    double blurSigmaPx = 0, limbP = 0, freeAxisRatio = 0, equatorDeg = 0;
    int64_t midTicks = 0;         // SER ticks (100 ns since 0001-01-01), 0 = unknown
};

// The `best` sharpest frames held, with the next tier (all held) as a
// check: a sound measurement does not grow with the blur, so the
// difference between the two is charged to the uncertainty.
inline DiscResult MeasureStacker(const Stacker& st, int scale, size_t best = 40,
                                 double q = kJupiterAxisRatio, int groups = 5) {
    DiscResult d;
    d.sensorPxPerImagePx = scale;
    if (st.Count() < 5) { d.why = "the planet was whole in too few frames"; return d; }
    const std::vector<size_t> chosen = st.Sharpest(best);
    d.framesUsed = (int)chosen.size();
    const StackMeasure m = MeasureStack(st.Mean(chosen), q);
    if (!m.ok) { d.why = m.why; return d; }
    std::vector<double> parts;
    for (int g = 0; g < groups; ++g) {
        std::vector<size_t> sub;
        for (size_t i = g; i < chosen.size(); i += groups) sub.push_back(chosen[i]);
        if (sub.size() < 3) continue;
        const StackMeasure pm = MeasureStack(st.Mean(sub), q);
        if (pm.ok) parts.push_back(pm.R);
    }
    double stat = 0.1;   // too few groups to say: a tenth of a pixel rather than nothing
    if (parts.size() >= 3) {
        double mean = 0;
        for (double e : parts) mean += e;
        mean /= parts.size();
        double ss = 0;
        for (double e : parts) ss += (e - mean) * (e - mean);
        stat = std::sqrt(ss / (parts.size() - 1)) / std::sqrt((double)parts.size());
    }
    double model = std::fabs(m.R - m.Rnarrow);
    if (st.Count() > chosen.size() + 5) {
        const StackMeasure w = MeasureStack(st.Mean(st.Sharpest(st.Count())), q);
        if (w.ok) {
            d.widerTierPx = 2.0 * w.R * scale;
            model = std::hypot(model, w.R - m.R);
        }
    }
    std::vector<int64_t> ts;
    for (size_t i : chosen) if (st.Stamp(i) > 0) ts.push_back(st.Stamp(i));
    if (!ts.empty()) {
        std::nth_element(ts.begin(), ts.begin() + ts.size() / 2, ts.end());
        d.midTicks = ts[ts.size() / 2];
    }
    d.ok = true;
    d.diameterPx = 2.0 * m.R * scale;
    d.statPx = 2.0 * stat * scale;
    d.modelPx = 2.0 * model * scale;
    d.sigmaPx = std::hypot(d.statPx, d.modelPx);
    d.steepestFallPx = 2.0 * m.edgeA * scale;
    d.blurSigmaPx = m.sigma * scale;
    d.limbP = m.limbP;
    d.freeAxisRatio = m.freeQ;
    d.equatorDeg = m.phiDeg;
    return d;
}

// Up to maxFrames frames spread through a SER, the sharpest `best`
// measured. The file is only read.
inline DiscResult MeasureSer(const std::string& path, int maxFrames = 2000, size_t best = 40,
                             double q = kJupiterAxisRatio) {
    DiscResult d;
    ser::Reader rd;
    if (!rd.Open(path)) { d.why = "cannot open " + path + ": " + rd.GetInfo().error; return d; }
    const ser::Info& in = rd.GetInfo();
    const int64_t n = in.frames;
    const int64_t want = (std::min<int64_t>)(n, (std::max)(5, maxFrames));
    Stacker st(best * 3);
    int scale = 1;
    std::vector<uint8_t> raw;
    std::vector<uint16_t> p16;
    int64_t last = -1;
    for (int64_t k = 0; k < want; ++k) {
        const int64_t i = want > 1 ? (int64_t)std::llround((double)k * (n - 1) / (want - 1)) : 0;
        if (i == last) continue;
        last = i;
        if (!rd.ReadFrame(i, raw)) continue;
        ser::ToPlane16(raw.data(), in, p16);
        const Image g = GreenOf(p16, in.width, in.height, in.colorId, scale);
        st.Add(g, rd.Timestamp(i));
    }
    d = MeasureStacker(st, scale, best, q);
    if (d.ok && d.midTicks == 0) d.midTicks = in.dateTimeUtc;
    return d;
}

// SER ticks to a Julian date. Tick 0 is 0001-01-01 00:00 UTC, JD 1721425.5.
inline double TicksToJd(int64_t ticks) { return 1721425.5 + (double)ticks / 864e9; }

// "2026-12-13 06:10 UTC" from SER ticks.
inline std::string TicksToUtc(int64_t ticks) {
    if (ticks <= 0) return {};
    const double jd = TicksToJd(ticks) + 0.5;
    long z = (long)jd;
    const double f = jd - z;
    long a = z;
    if (z >= 2299161) { const long al = (long)((z - 1867216.25) / 36524.25); a = z + 1 + al - al / 4; }
    const long b = a + 1524, c = (long)((b - 122.1) / 365.25), dd = (long)(365.25 * c), e = (long)((b - dd) / 30.6001);
    const int day = (int)(b - dd - (long)(30.6001 * e));
    const int mon = (int)(e < 14 ? e - 1 : e - 13);
    const int yr = (int)(mon > 2 ? c - 4716 : c - 4715);
    int mins = (int)std::lround(f * 1440.0);
    int dayAdj = day;
    if (mins >= 1440) { mins -= 1440; dayAdj += 1; }   // rare rounding at midnight; good enough for a label
    char s[40];
    std::snprintf(s, sizeof s, "%04d-%02d-%02d %02d:%02d UTC", yr, mon, dayAdj, mins / 60, mins % 60);
    return s;
}

// The arithmetic. Zero where an input is missing.
struct Focal { double arcsecPx = 0, focalMm = 0, sigmaMm = 0; };
inline Focal FocalFromDisc(double diameterPx, double sigmaPx, double diameterArcsec, double pixelUm) {
    Focal f;
    if (!(diameterPx > 0) || !(diameterArcsec > 0) || !(pixelUm > 0)) return f;
    f.arcsecPx = diameterArcsec / diameterPx;
    f.focalMm = kArcsecPerRadMm * pixelUm / f.arcsecPx;
    f.sigmaMm = f.focalMm * (sigmaPx > 0 ? sigmaPx : 0.0) / diameterPx;
    return f;
}

}  // namespace raduk::core::discfl
