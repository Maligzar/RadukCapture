#pragma once
// ============================================================
//  MoonRegister -- where on the Moon a frame is, from the picture
//  (phase 216)
//
//  A Moon footprint has come from the mount until now (LunarFootprint.h,
//  moon_pointing_source = mount): on 2026-12-19 the pointing model's rms
//  was 11 arcmin, most of a 13 x 7 arcmin frame. And the camera's angle to
//  lunar north was not measured anywhere, so the map drew a circle.
//
//  This matches the frame against tonight's Moon drawn from the LRO WAC
//  albedo map (data/moon_wac_4k.png, about 1.4" a pixel at the disc
//  centre, against 0.2" for the camera) and answers:
//
//    - the frame centre's place on the sky, from the Moon's centre, and so
//      its selenographic latitude and longitude;
//    - the camera's angle: the position angle of the frame's "up";
//    - whether the picture is mirrored (a diagonal);
//    - how sure: the best normalised correlation and how far it stands
//      above the best match anywhere else.
//
//  How. The reference is albedo x the cosine of the Sun's angle (Lambert),
//  on the sky plane, north up and east left as a straight-through camera
//  sees it. The frame is box-averaged down to the reference's scale and
//  a disc of it (radius half the short side, the part every camera angle
//  keeps) is turned through each candidate angle and slid over the
//  reference by FFT, as a masked zero-mean normalised correlation, so the
//  exposure and gain do not matter. Coarse first (8"/px, every angle when
//  the angle is unknown), then fine (2"/px, near the coarse answer), and
//  a parabola for the fraction of a pixel.
//
//  WHERE IT IS WEAK, which is why the confidence is part of the answer:
//  the map is albedo, with no shadows. At high Sun the Moon looks like its
//  albedo and the match is strong. Near the terminator the picture is
//  shadows and relief that the map does not have; the bench (tests/
//  moon_register.cpp section 4, and moon-tracking-bench in the project
//  folder) measures how far from the terminator it can be trusted.
//  SVS calls the map "optimized for aesthetics, not science": good to a
//  few arcseconds, not to an arcsecond.
//
//  Pure: no Windows, no camera, no mount. Times are UT.
// ============================================================

#include "LunarGeometry.h"
#include "LunarFootprint.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace raduk::sky {

// ── A small FFT, radix 2, in place ───────────────────────────
namespace moonreg {

using cf = std::complex<float>;

inline void Fft1(cf* a, int n, bool inverse, int stride) {
    for (int i = 1, j = 0; i < n; ++i) {
        int bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(a[(size_t)i * stride], a[(size_t)j * stride]);
    }
    for (int len = 2; len <= n; len <<= 1) {
        const double ang = 2.0 * 3.14159265358979323846 / len * (inverse ? 1 : -1);
        const cf wl((float)std::cos(ang), (float)std::sin(ang));
        for (int i = 0; i < n; i += len) {
            cf w(1.0f, 0.0f);
            for (int k = 0; k < len / 2; ++k) {
                cf& x = a[(size_t)(i + k) * stride];
                cf& y = a[(size_t)(i + k + len / 2) * stride];
                const cf u = x, v = y * w;
                x = u + v; y = u - v;
                w *= wl;
            }
        }
    }
}

// n x n, row major. The inverse is not scaled; callers divide by n*n.
inline void Fft2(std::vector<cf>& a, int n, bool inverse) {
    for (int r = 0; r < n; ++r) Fft1(a.data() + (size_t)r * n, n, inverse, 1);
    for (int c = 0; c < n; ++c) Fft1(a.data() + c, n, inverse, n);
}

inline int Pow2AtLeast(int v) { int n = 1; while (n < v) n <<= 1; return n; }

} // namespace moonreg

// ── The answer ───────────────────────────────────────────────
struct MoonRegistration {
    bool   ok = false;
    std::string why;              // when not ok: what was missing or weak
    double eastArcsec = 0.0;      // frame centre from the Moon's centre, on the sky
    double northArcsec = 0.0;
    double angleDeg = 0.0;        // position angle of the frame's up, N through E
    bool   mirrored = false;
    double score = 0.0;           // best normalised correlation, -1..1
    double margin = 0.0;          // best minus the best elsewhere
    bool   onDisc = false;
    double latDeg = 0.0, lonDeg = 0.0;   // under the frame centre
    double sunAltDeg = 0.0;              // the Sun's height there
};

struct MoonRegisterRequest {
    // The frame. 8 or 16 bit grey (RAW16 left-aligned: the high byte is used).
    const uint8_t* data = nullptr;
    int width = 0, height = 0, bitDepth = 8;
    double plateScaleArcsecPx = 0.0;

    double jdUt = 0.0;
    LunarObserver obs;

    // Where to look: the frame centre's guess on the sky, from the Moon's
    // centre, and how far to look round it. Default: the whole disc.
    bool   haveGuess = false;
    double guessEastArcsec = 0.0, guessNorthArcsec = 0.0;
    double searchRadiusArcsec = 1100.0;

    // The camera's angle, if known (a previous answer). Otherwise all.
    bool   haveAngle = false;
    double angleDeg = 0.0;
    double angleSearchDeg = 12.0;     // either way, when known
    int    mirror = -1;               // -1 try both, 0 not mirrored, 1 mirrored

    // Albedo, 0..255, at a selenographic place (MoonRender::AlbedoAt).
    std::function<double(double latDeg, double lonDeg)> albedo;
};

// When to trust it: a correlation of 0.85, or 0.60 with a margin of 0.08
// over the best match anywhere else (a template radius away or more).
// Fitted on the bench, 120 frames from the WAC map at 80% lit, a third of
// them with crater relief added that the map does not have, Sun 1 to 90
// degrees up: those rules took 94 of the 109 right answers and none of the
// 11 wrong ones. Real shadows are not those craters, so the app also asks
// two answers in a row to agree before it moves anything (clear-night
// item 152 checks the numbers).
inline constexpr double MOON_REG_SURE_SCORE = 0.85;
inline constexpr double MOON_REG_MIN_SCORE  = 0.60;
inline constexpr double MOON_REG_MIN_MARGIN = 0.08;

namespace moonreg {

// The sky plane at the Moon's centre (J2000, as LunarFootprint measures).
struct SkyPlane { LVec c, east, north; };

inline SkyPlane PlaneOf(const LunarView& v) {
    SkyPlane p;
    p.c = DateToJ2000(v.centre, v.jdTd).Unit();
    p.north = (LVec{0, 0, 1} - p.c * p.c.z).Unit();
    p.east  = p.north.Cross(p.c);
    return p;
}

// Brightness of tonight's Moon at a sky offset (arcsec, from the centre).
// Negative: off the disc.
inline float SkyBrightness(const LunarView& v, const SkyPlane& p, double eAs, double nAs,
                           const std::function<double(double, double)>& albedo,
                           double* sunAlt = nullptr, double* lat = nullptr, double* lon = nullptr) {
    const double e = eAs / ARCSEC_PER_RAD, n = nAs / ARCSEC_PER_RAD;
    const LVec dj = (p.c + p.east * e + p.north * n).Unit();
    LVec nrm;
    if (!LineOfSightToSurface(v, FootprintJ2000ToDate(dj, v.jdTd).Unit(), nrm)) return -1.0f;
    double la = 0.0, lo = 0.0;
    NormalToSelenographic(v, nrm, la, lo);
    const double cz = nrm.Dot(v.sunDir);
    if (sunAlt) *sunAlt = SafeAsinDeg(cz);
    if (lat) *lat = la;
    if (lon) *lon = lo;
    const double a = albedo ? albedo(la, lo) : 170.0;
    return (float)(a * ((cz > 0.0 ? cz : 0.0) + 0.02));
}

// The frame box-averaged by k, as floats.
struct Small { int w = 0, h = 0, k = 1; std::vector<float> v; };

inline Small Shrink(const uint8_t* d, int w, int h, int bitDepth, int k) {
    Small s;
    s.k = (std::max)(1, k);
    s.w = w / s.k; s.h = h / s.k;
    s.v.assign((size_t)s.w * s.h, 0.0f);
    const int bytes = bitDepth == 16 ? 2 : 1, hi = bytes - 1;
    const float inv = 1.0f / (float)(s.k * s.k);
    for (int y = 0; y < s.h * s.k; ++y) {
        const uint8_t* row = d + ((size_t)y * w) * bytes + hi;
        float* out = s.v.data() + (size_t)(y / s.k) * s.w;
        for (int x = 0; x < s.w * s.k; ++x) out[x / s.k] += row[(size_t)x * bytes];
    }
    for (auto& x : s.v) x *= inv;
    return s;
}

inline float Bilinear(const Small& s, double x, double y) {
    if (x < 0 || y < 0 || x > s.w - 1.001 || y > s.h - 1.001) return 0.0f;
    const int x0 = (int)x, y0 = (int)y;
    const float fx = (float)(x - x0), fy = (float)(y - y0);
    const float* r0 = s.v.data() + (size_t)y0 * s.w + x0;
    const float* r1 = r0 + s.w;
    return (r0[0] * (1 - fx) + r0[1] * fx) * (1 - fy) + (r1[0] * (1 - fx) + r1[1] * fx) * fy;
}

// Frame directions on the sky for a camera angle: up and right, as
// (east, north) unit vectors. Unmirrored, right is west of up, as the sky
// looks through a straight-through camera with north up.
inline void FrameAxes(double angleDeg, bool mirrored, double& ue, double& un,
                      double& re, double& rn) {
    const double t = angleDeg * 3.14159265358979323846 / 180.0;
    ue = std::sin(t); un = std::cos(t);
    if (mirrored) { re = std::cos(t);  rn = -std::sin(t); }
    else          { re = -std::cos(t); rn = std::sin(t); }
}

struct Match { double score = -2.0, dx = 0.0, dy = 0.0, second = -2.0; };

// The reference's spectra, computed once per reference.
struct RefSpectra {
    int n = 0;
    std::vector<cf> f, f2;        // FFT of the reference and of its square
    std::vector<float> valid;     // 1 where the reference is on the disc
    std::vector<cf> fv;           // FFT of valid
};

inline RefSpectra Spectra(const std::vector<float>& ref, int n) {
    RefSpectra r;
    r.n = n;
    r.f.assign((size_t)n * n, cf());
    r.f2.assign((size_t)n * n, cf());
    r.fv.assign((size_t)n * n, cf());
    r.valid.assign((size_t)n * n, 0.0f);
    for (size_t i = 0; i < ref.size(); ++i) {
        const float v = ref[i] < 0.0f ? 0.0f : ref[i];
        r.f[i] = cf(v, 0.0f);
        r.f2[i] = cf(v * v, 0.0f);
        r.valid[i] = ref[i] < 0.0f ? 0.0f : 1.0f;
        r.fv[i] = cf(r.valid[i], 0.0f);
    }
    Fft2(r.f, n, false);
    Fft2(r.f2, n, false);
    Fft2(r.fv, n, false);
    return r;
}

// What the mask alone sees of the reference at every shift, computed once
// per reference: the sums of I and I^2 under the disc, and how much of the
// disc lies on the Moon. The template's own part changes with each angle;
// this does not.
struct MaskSums {
    int n = 0;
    double cnt = 0.0;
    std::vector<float> sI, sI2, onDisc;
};

inline MaskSums MaskOver(const RefSpectra& R, const std::vector<float>& mask) {
    const int n = R.n;
    const size_t N = (size_t)n * n;
    MaskSums ms;
    ms.n = n;
    std::vector<cf> mk(N);
    for (size_t i = 0; i < N; ++i) {
        mk[i] = cf(mask[i] > 0 ? 1.0f : 0.0f, 0.0f);
        if (mask[i] > 0) ms.cnt += 1.0;
    }
    Fft2(mk, n, false);
    std::vector<cf> b(N), c(N), d(N);
    for (size_t i = 0; i < N; ++i) {
        b[i] = R.f[i]  * std::conj(mk[i]);
        c[i] = R.f2[i] * std::conj(mk[i]);
        d[i] = R.fv[i] * std::conj(mk[i]);
    }
    Fft2(b, n, true); Fft2(c, n, true); Fft2(d, n, true);
    const float sc = 1.0f / (float)N;
    ms.sI.resize(N); ms.sI2.resize(N); ms.onDisc.resize(N);
    for (size_t i = 0; i < N; ++i) {
        ms.sI[i] = b[i].real() * sc;
        ms.sI2[i] = c[i].real() * sc;
        ms.onDisc[i] = d[i].real() * sc;
    }
    return ms;
}

// Slide a template (values inside the mask MaskOver was given) over the
// reference. Returns the best match within maxShift pixels of the centre,
// and the best outside `exclude` pixels of it. Sky in the reference is
// dark, as it is in a frame at the limb, so a frame half off the disc
// still matches; under 30% on the disc it is not tried.
inline Match Correlate(const RefSpectra& R, const MaskSums& ms, const std::vector<float>& tmpl,
                       const std::vector<float>& mask, int maxShift, int exclude) {
    const int n = R.n;
    const size_t N = (size_t)n * n;
    Match m;
    if (ms.cnt < 16) return m;
    double sum = 0.0;
    for (size_t i = 0; i < N; ++i) if (mask[i] > 0) sum += tmpl[i];
    const double mean = sum / ms.cnt;
    double tss = 0.0;
    std::vector<cf> t(N);
    for (size_t i = 0; i < N; ++i) {
        const float v = mask[i] > 0 ? (float)(tmpl[i] - mean) : 0.0f;
        tss += (double)v * v;
        t[i] = cf(v, 0.0f);
    }
    if (tss <= 1e-6) return m;
    Fft2(t, n, false);
    std::vector<cf> a(N);
    for (size_t i = 0; i < N; ++i) a[i] = R.f[i] * std::conj(t[i]);
    Fft2(a, n, true);
    const float sc = 1.0f / (float)N;
    const int side = 2 * maxShift + 1;
    std::vector<float> ncc((size_t)side * side, -2.0f);
    // A shift s puts the template's (n/2, n/2) at reference (n/2 + s): the
    // correlation at index s (mod n).
    for (int sy = -maxShift; sy <= maxShift; ++sy)
        for (int sx = -maxShift; sx <= maxShift; ++sx) {
            const size_t idx = (size_t)((sy + n) % n) * n + (size_t)((sx + n) % n);
            if (ms.onDisc[idx] < ms.cnt * 0.3) continue;
            const double sI = ms.sI[idx], sI2 = ms.sI2[idx];
            const double varI = sI2 - sI * sI / ms.cnt;
            if (varI <= 1e-3 * ms.cnt) continue;   // flat: sky or a featureless patch
            const double r = a[idx].real() * sc / std::sqrt(tss * varI);
            ncc[(size_t)(sy + maxShift) * side + (sx + maxShift)] = (float)r;
        }
    int bx = 0, by = 0;
    for (int y = 0; y < side; ++y)
        for (int x = 0; x < side; ++x)
            if (ncc[(size_t)y * side + x] > m.score) { m.score = ncc[(size_t)y * side + x]; bx = x; by = y; }
    if (m.score < -1.5) return m;
    for (int y = 0; y < side; ++y)
        for (int x = 0; x < side; ++x)
            if ((std::abs(x - bx) > exclude || std::abs(y - by) > exclude) &&
                ncc[(size_t)y * side + x] > m.second)
                m.second = ncc[(size_t)y * side + x];
    // The fraction of a pixel, by a parabola each way.
    auto at = [&](int x, int y) {
        if (x < 0 || y < 0 || x >= side || y >= side) return (double)m.score;
        const float v = ncc[(size_t)y * side + x];
        return v < -1.5f ? (double)m.score : (double)v;
    };
    auto peak = [](double l, double c0, double r) {
        const double den = l - 2.0 * c0 + r;
        return std::fabs(den) < 1e-9 ? 0.0 : std::clamp(0.5 * (l - r) / den, -0.5, 0.5);
    };
    m.dx = (bx - maxShift) + peak(at(bx - 1, by), m.score, at(bx + 1, by));
    m.dy = (by - maxShift) + peak(at(bx, by - 1), m.score, at(bx, by + 1));
    return m;
}

// Tonight's Moon on an n x n grid at `scale` "/px, centred on (cE, cN)
// arcsec from the Moon's centre, north up and east left. Off the disc: -1.
inline std::vector<float> Reference(const LunarView& v, const SkyPlane& p, double cE, double cN,
                                    double scale, int n,
                                    const std::function<double(double, double)>& albedo) {
    std::vector<float> img((size_t)n * n);
    for (int j = 0; j < n; ++j)
        for (int i = 0; i < n; ++i) {
            const double e = cE - (i - n / 2) * scale;
            const double no = cN - (j - n / 2) * scale;
            img[(size_t)j * n + i] = SkyBrightness(v, p, e, no, albedo);
        }
    return img;
}

// The frame's central disc turned to the sky at a camera angle, on an
// n x n grid at `scale`, centred. Mask 1 inside the disc.
inline void Template(const Small& s, double frameScale, double angleDeg, bool mirrored,
                     double scale, int n, int radiusPx,
                     std::vector<float>& tmpl, std::vector<float>& mask) {
    tmpl.assign((size_t)n * n, 0.0f);
    mask.assign((size_t)n * n, 0.0f);
    double ue, un, re, rn;
    FrameAxes(angleDeg, mirrored, ue, un, re, rn);
    const double cx = s.w * 0.5 - 0.5, cy = s.h * 0.5 - 0.5;
    const double smallScale = frameScale * s.k;   // arcsec per shrunk pixel
    for (int j = -radiusPx; j <= radiusPx; ++j)
        for (int i = -radiusPx; i <= radiusPx; ++i) {
            if (i * i + j * j > radiusPx * radiusPx) continue;
            // This grid's pixel on the sky, from the frame centre.
            const double e = -i * scale, no = -j * scale;
            // Back into the frame: offset = u*right - v*up (v down).
            const double u = (e * re + no * rn) / smallScale;
            const double vv = -(e * ue + no * un) / smallScale;
            const size_t idx = (size_t)(j + n / 2) * n + (size_t)(i + n / 2);
            tmpl[idx] = Bilinear(s, cx + u, cy + vv);
            mask[idx] = 1.0f;
        }
}

} // namespace moonreg

// ── The whole match ──────────────────────────────────────────
inline MoonRegistration RegisterMoonFrame(const MoonRegisterRequest& q) {
    using namespace moonreg;
    MoonRegistration out;
    if (!q.data || q.width < 64 || q.height < 64 || !(q.plateScaleArcsecPx > 0.0)) {
        out.why = "no frame";
        return out;
    }
    const LunarView v = LunarViewAt(q.jdUt, q.obs);
    const SkyPlane p = PlaneOf(v);
    const double moonR = std::asin(MOON_RADIUS_KM / v.distKm) * ARCSEC_PER_RAD;
    const double shortSide = (std::min)(q.width, q.height) * q.plateScaleArcsecPx;
    const double discR = 0.5 * shortSide * 0.96;   // arcsec, the template's radius

    // Coarse: 8"/px, the whole search.
    const double cs = (std::max)(8.0, discR / 20.0);
    const int ck = (std::max)(1, (int)std::lround(cs / q.plateScaleArcsecPx / 2.0));
    const Small smallC = Shrink(q.data, q.width, q.height, q.bitDepth, ck);
    double gE = q.haveGuess ? q.guessEastArcsec : 0.0;
    double gN = q.haveGuess ? q.guessNorthArcsec : 0.0;
    const double search = q.haveGuess ? q.searchRadiusArcsec : moonR;
    const int rC = (int)std::lround(discR / cs);
    const int maxC = (int)std::ceil(search / cs);
    const int nC = Pow2AtLeast(2 * (maxC + rC) + 4);
    if (nC > 1024) { out.why = "search too wide"; return out; }
    const std::vector<float> refC = Reference(v, p, gE, gN, cs, nC, q.albedo);
    const RefSpectra RC = Spectra(refC, nC);

    double a0 = 0.0, a1 = 360.0, aStep = 6.0;
    if (q.haveAngle) { a0 = q.angleDeg - q.angleSearchDeg; a1 = q.angleDeg + q.angleSearchDeg; aStep = 2.0; }
    Match best; double bestA = 0.0; bool bestM = false;
    std::vector<float> tm, mk;
    Template(smallC, q.plateScaleArcsecPx, 0.0, false, cs, nC, rC, tm, mk);
    const MaskSums MC = MaskOver(RC, mk);
    for (int mir = 0; mir <= 1; ++mir) {
        if (q.mirror >= 0 && mir != q.mirror) continue;
        for (double a = a0; a < a1 - 1e-9; a += aStep) {
            Template(smallC, q.plateScaleArcsecPx, a, mir == 1, cs, nC, rC, tm, mk);
            const Match m = Correlate(RC, MC, tm, mk, maxC, (std::max)(2, rC));
            if (m.score > best.score) { best = m; bestA = a; bestM = mir == 1; }
        }
    }
    if (best.score < -1.5) { out.why = "the frame does not fit on the disc"; return out; }
    // The template's centre landed at reference shift (dx, dy): columns
    // run west, rows south.
    double fE = gE - best.dx * cs, fN = gN - best.dy * cs;

    // Fine: 2"/px round the coarse answer, angles either side of it.
    const double fs = (std::max)(2.0, cs / 4.0);
    const int fk = (std::max)(1, (int)std::lround(fs / q.plateScaleArcsecPx / 2.0));
    const Small smallF = Shrink(q.data, q.width, q.height, q.bitDepth, fk);
    const int rF = (int)std::lround(discR / fs);
    const int maxF = (int)std::ceil(2.5 * cs / fs);
    const int nF = Pow2AtLeast(2 * (maxF + rF) + 4);
    Match fine; double fineA = bestA;
    if (nF <= 1024) {
        const std::vector<float> refF = Reference(v, p, fE, fN, fs, nF, q.albedo);
        const RefSpectra RF = Spectra(refF, nF);
        Template(smallF, q.plateScaleArcsecPx, 0.0, false, fs, nF, rF, tm, mk);
        const MaskSums MF = MaskOver(RF, mk);
        for (double a = bestA - aStep; a <= bestA + aStep + 1e-9; a += aStep / 6.0) {
            Template(smallF, q.plateScaleArcsecPx, a, bestM, fs, nF, rF, tm, mk);
            const Match m = Correlate(RF, MF, tm, mk, maxF, (std::max)(2, rF));
            if (m.score > fine.score) { fine = m; fineA = a; }
        }
    }
    if (fine.score > -1.5) {
        fE -= fine.dx * fs; fN -= fine.dy * fs;
        out.score = fine.score;
    } else {
        out.score = best.score;
        fineA = bestA;
    }
    out.margin = best.score - best.second;   // distinctiveness, from the wide search
    out.eastArcsec = fE; out.northArcsec = fN;
    double ang = std::fmod(fineA, 360.0);
    if (ang < 0) ang += 360.0;
    out.angleDeg = ang;
    out.mirrored = bestM;
    double sunAlt = 0.0, lat = 0.0, lon = 0.0;
    out.onDisc = SkyBrightness(v, p, fE, fN, q.albedo, &sunAlt, &lat, &lon) >= 0.0f;
    out.latDeg = lat; out.lonDeg = lon; out.sunAltDeg = sunAlt;
    if (out.score < MOON_REG_MIN_SCORE) out.why = "weak match";
    else if (out.score < MOON_REG_SURE_SCORE && out.margin < MOON_REG_MIN_MARGIN)
        out.why = "another place matches nearly as well";
    else if (!out.onDisc) out.why = "the centre is off the disc";
    out.ok = out.why.empty();
    return out;
}

// The frame centre's guess on the sky from where the mount points (J2000),
// for the request: arcsec east and north of the Moon's centre.
inline void MountGuessOnMoon(double jdUt, const LunarObserver& obs, double raJ2000Hours,
                             double decJ2000Deg, double& eastAs, double& northAs) {
    const LunarView v = LunarViewAt(jdUt, obs);
    const moonreg::SkyPlane p = moonreg::PlaneOf(v);
    const LVec pj = RaDecToVec(raJ2000Hours, decJ2000Deg);
    eastAs  = pj.Dot(p.east)  * ARCSEC_PER_RAD;
    northAs = pj.Dot(p.north) * ARCSEC_PER_RAD;
}

// Where a selenographic place is on the sky tonight, arcsec east and north
// of the Moon's centre; false when it is turned away from us.
inline bool PlaceOnSky(double jdUt, const LunarObserver& obs, double latDeg, double lonDeg,
                       double& eastAs, double& northAs) {
    const LunarView v = LunarViewAt(jdUt, obs);
    const double b = DegToRad(latDeg), l = DegToRad(lonDeg);
    const LVec nb{std::cos(b) * std::cos(l), std::cos(b) * std::sin(l), std::sin(b)};
    const LVec n = BodyToEquatorial(v, nb);
    if (n.Dot((v.centre * -1.0).Unit()) <= 0.0) return false;
    const LVec pt = v.centre + n * MOON_RADIUS_KM;         // equator of date, from the observer
    const moonreg::SkyPlane p = moonreg::PlaneOf(v);
    const LVec dj = DateToJ2000(pt, v.jdTd).Unit();
    eastAs  = dj.Dot(p.east)  * ARCSEC_PER_RAD;
    northAs = dj.Dot(p.north) * ARCSEC_PER_RAD;
    return true;
}

// Where a sky offset (arcsec east and north of the Moon's centre) is in
// the frame, in frame pixels from the frame centre (x right, y down), for
// a frame centred at (fE, fN) at a camera angle.
inline void SkyToFrame(double eAs, double nAs, double fE, double fN, double angleDeg,
                       bool mirrored, double plateArcsecPx, double& x, double& y) {
    double ue, un, re, rn;
    moonreg::FrameAxes(angleDeg, mirrored, ue, un, re, rn);
    const double de = eAs - fE, dn = nAs - fN;
    x = (de * re + dn * rn) / plateArcsecPx;
    y = -(de * ue + dn * un) / plateArcsecPx;
}

// Phase 216: a footprint from a measured place and angle. The centre and
// the edge (the frame's own rectangle, 6 points a side) are worked out
// again from where the picture says the frame is; the rest of `f` (the
// night's geometry, the frame size) is kept. obs: the site f was made for.
inline void MeasureFootprint(LunarFootprint& f, const LunarObserver& obs, double eAs, double nAs,
                             double angleDeg, bool mirrored, double score) {
    if (!f.valid || !(f.frameWArcmin > 0.0) || !(f.frameHArcmin > 0.0)) return;
    const LunarView v = LunarViewAt(f.jdUt, obs);
    const moonreg::SkyPlane p = moonreg::PlaneOf(v);
    double sunAlt = 0.0, lat = 0.0, lon = 0.0;
    f.onDisc = moonreg::SkyBrightness(v, p, eAs, nAs, nullptr, &sunAlt, &lat, &lon) >= 0.0f;
    f.centreLatDeg = lat; f.centreLonDeg = lon; f.sunAltDeg = sunAlt;
    f.centreEastArcmin = eAs / 60.0; f.centreNorthArcmin = nAs / 60.0;
    double ue, un, re, rn;
    moonreg::FrameAxes(angleDeg, mirrored, ue, un, re, rn);
    const double hw = f.frameWArcmin * 30.0, hh = f.frameHArcmin * 30.0;   // half, arcsec
    f.edge.clear();
    f.limbPoints = 0;
    // Round the rectangle: top edge left to right, then down, back, up.
    const double cx[4] = {-hw, hw, hw, -hw}, cy[4] = {hh, hh, -hh, -hh};
    for (int side = 0; side < 4; ++side)
        for (int k = 0; k < LUNAR_FOOTPRINT_POINTS / 4; ++k) {
            const double t = (double)k / (LUNAR_FOOTPRINT_POINTS / 4);
            const double x = cx[side] + (cx[(side + 1) % 4] - cx[side]) * t;   // along right
            const double y = cy[side] + (cy[(side + 1) % 4] - cy[side]) * t;   // along up
            const double e = eAs + x * re + y * ue, n = nAs + x * rn + y * un;
            double la = 0.0, lo = 0.0;
            if (moonreg::SkyBrightness(v, p, e, n, nullptr, nullptr, &la, &lo) < 0.0f) {
                ++f.limbPoints;
                // Off the disc: onto the limb along the same line of sight.
                const LVec dj = (p.c + p.east * (e / ARCSEC_PER_RAD) + p.north * (n / ARCSEC_PER_RAD)).Unit();
                LVec nrm;
                LineOfSightToSurface(v, FootprintJ2000ToDate(dj, v.jdTd).Unit(), nrm);
                NormalToSelenographic(v, nrm, la, lo);
            }
            f.edge.push_back({la, lo});
        }
    f.measured = true;
    f.frameAngleDeg = angleDeg;
    f.mirrored = mirrored;
    f.matchScore = score;
}

} // namespace raduk::sky
