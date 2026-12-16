#pragma once
// ============================================================
// SeeingArcsec.h -- phase 188.0: seeing in arcseconds from image motion,
// and a shake detector that keeps the mount out of the figure
//
// The app's seeing figures so far (phase 114 SeeingMonitor, the seeing
// score) are relative: tonight against tonight's best. This one is
// absolute, in the units forecasts and other observers use.
//
// The physics (RECALLED, textbook; Tyler 1994 and Sarazin and Roddier
// 1990): through Kolmogorov turbulence the one-axis variance of an image's
// centroid (gradient tilt, "G-tilt") through a full aperture D is
//
//     sigma^2 = 0.170 (lambda/D)^2 (D/r0)^(5/3)      radians^2
//
// and the seeing disc is FWHM = 0.98 lambda / r0. So a run of short
// exposures of a star gives r0 and the seeing from the centroid's jitter
// alone, with no mask. The catch, and the reason DIMMs use two holes: the
// mount shakes too, and any motion that is not the air reads as worse
// seeing. Three things here guard against that:
//
//   1. A quadratic fit over the window is removed first: drift, periodic
//      error, and slow wind push are all slower than a few seconds.
//   2. The shake detector: mechanical vibration is narrow-band (a tube
//      or tripod resonance, a few Hz), seeing tilt is broad. A spectral
//      bin standing well above the band's median, holding a real share
//      of the motion, is reported as shake at that frequency, and its
//      power is replaced by the floor before the seeing is computed.
//   3. Known measurement noise of the centroid can be subtracted.
//
// What is NOT fixed here and is said in the result:
//   - A planet's disc spans many isoplanatic patches (a few arcseconds
//     each, INFERRED typical), so its centroid averages tilts that a star
//     would show in full, so on a planet the figure reads better than the
//     truth; tracking error that slips past the filters reads worse. The
//     two pull opposite ways, so a planet figure is marked rough, not a
//     bound either way (the phase plan called it an upper bound; that
//     missed the disc averaging).
//   - Exposures longer than about 10 ms (INFERRED) smear the jitter and
//     read low as well.
//
// tests/seeing_arcsec.cpp makes jitter of a known r0, adds drift and a
// 6.3 Hz shake, and checks the seeing comes back.
// ============================================================

#include "DetailMeter.h"   // detail_meter::Fft

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdio>
#include <string>
#include <vector>

namespace raduk::core {

struct SeeingInput {
    std::vector<double> t;   // seconds, one per frame
    std::vector<double> x;   // centroid, pixels
    std::vector<double> y;
    double arcsecPerPx    = 0.0;
    double apertureM      = 0.0;
    double wavelengthM    = 550e-9;
    double exposureMs     = 0.0;   // 0 = unknown
    double centroidNoisePx = 0.0;  // one-axis rms, 0 = unknown
    bool   extendedObject = false; // a planet's disc, not a star
};

struct SeeingResult {
    bool   ok = false;
    std::string why;            // when !ok
    double fps = 0.0;
    double jitterArcsec = 0.0;  // one-axis rms after drift and shake removed
    double r0Cm = 0.0;
    double seeingArcsec = 0.0;  // FWHM
    bool   rough = false;  // planet disc or long exposure: not a clean figure
    bool   shake = false;
    double shakeHz = 0.0;
    double shakeArcsec = 0.0;   // rms of the shake's own motion, one axis
    std::string summary;
};

namespace seeing_arcsec {

constexpr double kGTilt = 0.170;           // RECALLED coefficient
constexpr double kRadToArcsec = 206264.806;
constexpr double kLongExposureMs = 10.0;   // INFERRED
constexpr double kShakePeakOverMedian = 12.0;
constexpr double kShakeShare = 0.15;
constexpr double kMinShakeHz = 0.5;

// Removes the least-squares quadratic in t from v, in place.
inline void RemoveQuadratic(const std::vector<double>& t, std::vector<double>& v) {
    const size_t n = v.size();
    if (n < 3) return;
    const double t0 = t.front();
    double S[5] = {0, 0, 0, 0, 0}, B[3] = {0, 0, 0};
    for (size_t i = 0; i < n; ++i) {
        const double u = t[i] - t0;
        double p = 1.0;
        for (int k = 0; k < 5; ++k) { S[k] += p; if (k < 3) B[k] += p * v[i]; p *= u; }
    }
    double M[3][4] = {{S[0], S[1], S[2], B[0]}, {S[1], S[2], S[3], B[1]}, {S[2], S[3], S[4], B[2]}};
    for (int c = 0; c < 3; ++c) {
        int piv = c;
        for (int r = c + 1; r < 3; ++r) if (std::fabs(M[r][c]) > std::fabs(M[piv][c])) piv = r;
        if (std::fabs(M[piv][c]) < 1e-300) return;
        for (int k = 0; k < 4; ++k) std::swap(M[c][k], M[piv][k]);
        for (int r = 0; r < 3; ++r) if (r != c) {
            const double f = M[r][c] / M[c][c];
            for (int k = 0; k < 4; ++k) M[r][k] -= f * M[c][k];
        }
    }
    const double a = M[0][3] / M[0][0], b = M[1][3] / M[1][1], c = M[2][3] / M[2][2];
    for (size_t i = 0; i < n; ++i) { const double u = t[i] - t0; v[i] -= a + b * u + c * u * u; }
}

inline double R0FromVariance(double sigma2Rad, double D, double lambda) {
    if (sigma2Rad <= 0 || D <= 0 || lambda <= 0) return 0.0;
    // sigma2 = k lambda^2 D^(-1/3) r0^(-5/3)
    return std::pow(kGTilt * lambda * lambda * std::pow(D, -1.0 / 3.0) / sigma2Rad, 3.0 / 5.0);
}

inline double SeeingFwhmArcsec(double r0, double lambda) {
    return r0 > 0 ? 0.98 * lambda / r0 * kRadToArcsec : 0.0;
}

} // namespace seeing_arcsec

inline SeeingResult MeasureSeeing(const SeeingInput& in) {
    using namespace seeing_arcsec;
    SeeingResult r;
    const size_t n0 = (std::min)({in.t.size(), in.x.size(), in.y.size()});
    if (in.arcsecPerPx <= 0 || in.apertureM <= 0) { r.why = "plate scale or aperture unknown"; return r; }
    // The FFT wants a power of two; the newest frames are kept.
    size_t N = 1;
    while (N * 2 <= n0) N *= 2;
    if (N < 128) { r.why = "too few frames (need 128)"; return r; }
    const size_t off = n0 - N;
    std::vector<double> t(in.t.begin() + off, in.t.begin() + off + N);
    std::vector<double> x(in.x.begin() + off, in.x.begin() + off + N);
    std::vector<double> y(in.y.begin() + off, in.y.begin() + off + N);
    std::vector<double> dt(N - 1);
    for (size_t i = 1; i < N; ++i) dt[i - 1] = t[i] - t[i - 1];
    std::nth_element(dt.begin(), dt.begin() + dt.size() / 2, dt.end());
    const double med = dt[dt.size() / 2];
    if (med <= 0) { r.why = "timestamps not increasing"; return r; }
    r.fps = 1.0 / med;

    RemoveQuadratic(t, x);
    RemoveQuadratic(t, y);

    std::vector<std::complex<double>> X(N), Y(N);
    for (size_t i = 0; i < N; ++i) { X[i] = x[i]; Y[i] = y[i]; }
    detail_meter::Fft(X);
    detail_meter::Fft(Y);
    const size_t H = N / 2;
    // One-sided power per bin k = 1..H (the mirror folded in).
    std::vector<double> P(H + 1, 0.0);
    for (size_t k = 1; k <= H; ++k) {
        double p = std::norm(X[k]) + std::norm(Y[k]);
        if (k != H) p *= 2.0;
        P[k] = p;
    }
    const double binHz = r.fps / (double)N;
    const size_t kMin = (std::max)(size_t(1), (size_t)std::ceil(kMinShakeHz / binHz));
    double total = 0.0;
    for (size_t k = 1; k <= H; ++k) total += P[k];
    std::vector<double> band(P.begin() + kMin, P.end());
    std::nth_element(band.begin(), band.begin() + band.size() / 2, band.end());
    const double floor = band[band.size() / 2];
    size_t kPk = kMin;
    for (size_t k = kMin; k <= H; ++k) if (P[k] > P[kPk]) kPk = k;
    // The peak and its leakage, two bins either side.
    const size_t lo = (std::max)(kMin, kPk >= 2 ? kPk - 2 : (size_t)1), hi = (std::min)(H, kPk + 2);
    double peak = 0.0;
    for (size_t k = lo; k <= hi; ++k) peak += P[k];
    const double excess = peak - floor * (double)(hi - lo + 1);
    if (floor > 0 && P[kPk] > kShakePeakOverMedian * floor && excess > kShakeShare * total) {
        r.shake = true;
        // Parabolic interpolation of the peak's frequency.
        double frac = 0.0;
        if (kPk > 1 && kPk < H) {
            const double a = P[kPk - 1], b = P[kPk], c = P[kPk + 1];
            const double d = a - 2 * b + c;
            if (d != 0) frac = 0.5 * (a - c) / d;
        }
        r.shakeHz = ((double)kPk + frac) * binHz;
        r.shakeArcsec = std::sqrt(excess / (2.0 * (double)N * (double)N)) * in.arcsecPerPx;
        total -= excess;
    }
    // Parseval: sum of one-sided power = N * sum(v^2); two axes averaged.
    double var1Px = total / (2.0 * (double)N * (double)N);
    var1Px -= in.centroidNoisePx * in.centroidNoisePx;
    if (var1Px <= 0) { r.why = "no motion above the centroid noise"; return r; }
    r.jitterArcsec = std::sqrt(var1Px) * in.arcsecPerPx;
    const double sigma2Rad = std::pow(r.jitterArcsec / kRadToArcsec, 2);
    const double r0 = R0FromVariance(sigma2Rad, in.apertureM, in.wavelengthM);
    r.r0Cm = r0 * 100.0;
    r.seeingArcsec = SeeingFwhmArcsec(r0, in.wavelengthM);
    r.rough = in.extendedObject || in.exposureMs > kLongExposureMs;
    r.ok = true;

    char buf[256];
    std::snprintf(buf, sizeof buf, "seeing %s%.2f\" (r0 %.1f cm, jitter %.2f\" rms)",
                  r.rough ? "about " : "", r.seeingArcsec, r.r0Cm, r.jitterArcsec);
    r.summary = buf;
    if (r.shake) {
        std::snprintf(buf, sizeof buf, "; shake at %.1f Hz, %.2f\" rms, left out", r.shakeHz, r.shakeArcsec);
        r.summary += buf;
    }
    if (in.extendedObject) r.summary += "; measured on a disc: rough, the disc averages the air out but any mount motion left in adds to it";
    else if (in.exposureMs > kLongExposureMs) r.summary += "; exposure over 10 ms smears the jitter";
    return r;
}

// ── Phase 188.0b: the two modes the owner asked for (2026-12-05) ──────
//
// Planet only (no mask): MeasureSeeing above, on the planet's centroid.
// Rough, as said there, but needs nothing on the telescope.
//
// Printed DIMM mask: two holes of diameter Dsub, centres d apart, on a
// mask over the aperture (a wedge or a slight defocus splits the star
// into two images; both move with the mount, so the mount drops out of
// their DIFFERENCE). Sarazin and Roddier 1990 (RECALLED, the standard
// DIMM relations) give the variances of the difference, in radians^2:
//
//   longitudinal (along the line joining the holes):
//       sigma_l^2 = 2 lambda^2 r0^(-5/3) (0.179 Dsub^(-1/3) - 0.0968 d^(-1/3))
//   transverse:
//       sigma_t^2 = 2 lambda^2 r0^(-5/3) (0.179 Dsub^(-1/3) - 0.145  d^(-1/3))
//
// Each gives an r0; the two should agree, and the measured ratio
// sigma_t^2 / sigma_l^2 is a check on the setup: from the coefficients
// alone it is 0.71 for 5 cm holes 14 cm apart. The figure reported is
// the mean of the two r0.

enum class SeeingMode { PlanetOnly, DimmMask };

inline const char* SeeingModeName(SeeingMode m) {
    return m == SeeingMode::DimmMask ? "dimm" : "planet";
}
inline SeeingMode ParseSeeingMode(const std::string& s) {
    return (s == "dimm" || s == "DIMM" || s == "mask") ? SeeingMode::DimmMask : SeeingMode::PlanetOnly;
}

struct DimmInput {
    std::vector<double> t;
    std::vector<double> x1, y1, x2, y2;   // the two spots' centroids, pixels
    double arcsecPerPx = 0.0;
    double holeDiameterM = 0.0;           // Dsub
    double holeSeparationM = 0.0;         // d, centre to centre
    double wavelengthM = 550e-9;
    double centroidNoisePx = 0.0;         // one spot, one axis
    double exposureMs = 0.0;              // phase 188.1b; 0 = unknown
};

struct DimmResult {
    bool ok = false;
    std::string why;
    double r0LongCm = 0, r0TransCm = 0, r0Cm = 0;
    double seeingArcsec = 0;
    double ratioTransLong = 0;            // sigma_t^2 / sigma_l^2 measured
    // Phase 188.1b: an exposure over 10 ms smears the differential motion
    // the same way it smears a single image's (INFERRED, as for 188.0), so
    // the figure reads better than the air and is marked rough.
    bool rough = false;
    std::string summary;
};

inline DimmResult MeasureSeeingDimm(const DimmInput& in) {
    using namespace seeing_arcsec;
    DimmResult r;
    const size_t n = (std::min)({in.t.size(), in.x1.size(), in.y1.size(), in.x2.size(), in.y2.size()});
    if (in.arcsecPerPx <= 0 || in.holeDiameterM <= 0 || in.holeSeparationM <= in.holeDiameterM) {
        r.why = "mask geometry or plate scale unknown (holes must be apart by more than their size)";
        return r;
    }
    if (n < 100) { r.why = "too few frames (need 100)"; return r; }
    // The baseline direction from the mean separation of the two spots.
    double mx = 0, my = 0;
    for (size_t i = 0; i < n; ++i) { mx += in.x2[i] - in.x1[i]; my += in.y2[i] - in.y1[i]; }
    mx /= n; my /= n;
    const double L = std::hypot(mx, my);
    if (L < 3.0) { r.why = "the two images are not apart: split them further"; return r; }
    const double ux = mx / L, uy = my / L;
    std::vector<double> lo(n), tr(n);
    for (size_t i = 0; i < n; ++i) {
        const double dx = (in.x2[i] - in.x1[i]) - mx, dy = (in.y2[i] - in.y1[i]) - my;
        lo[i] = dx * ux + dy * uy;
        tr[i] = -dx * uy + dy * ux;
    }
    // Slow drift of the split (focus creep, a wedge warming) removed.
    std::vector<double> tt(in.t.begin(), in.t.begin() + n);
    RemoveQuadratic(tt, lo);
    RemoveQuadratic(tt, tr);
    auto var = [](const std::vector<double>& v) { double s = 0; for (double a : v) s += a * a; return s / v.size(); };
    // A difference of two spots carries twice one spot's noise variance.
    const double noise2 = 2.0 * in.centroidNoisePx * in.centroidNoisePx;
    const double vl = var(lo) - noise2, vt = var(tr) - noise2;
    if (vl <= 0 || vt <= 0) { r.why = "no motion above the centroid noise"; return r; }
    const double k = std::pow(in.arcsecPerPx / kRadToArcsec, 2);
    const double sl = vl * k, st = vt * k;
    const double lam2 = in.wavelengthM * in.wavelengthM;
    const double Ds = std::pow(in.holeDiameterM, -1.0 / 3.0), ds = std::pow(in.holeSeparationM, -1.0 / 3.0);
    const double Kl = 2.0 * lam2 * (0.179 * Ds - 0.0968 * ds);
    const double Kt = 2.0 * lam2 * (0.179 * Ds - 0.145 * ds);
    if (Kl <= 0 || Kt <= 0) { r.why = "mask geometry outside the formula's range"; return r; }
    const double r0l = std::pow(Kl / sl, 3.0 / 5.0), r0t = std::pow(Kt / st, 3.0 / 5.0);
    r.r0LongCm = r0l * 100; r.r0TransCm = r0t * 100;
    r.r0Cm = 0.5 * (r.r0LongCm + r.r0TransCm);
    r.seeingArcsec = SeeingFwhmArcsec(r.r0Cm / 100.0, in.wavelengthM);
    r.ratioTransLong = st / sl;
    r.rough = in.exposureMs > kLongExposureMs;
    r.ok = true;
    char b[220];
    std::snprintf(b, sizeof b, "seeing %s%.2f\" by DIMM mask (r0 %.1f cm; along %.1f, across %.1f)",
                  r.rough ? "about " : "", r.seeingArcsec, r.r0Cm, r.r0LongCm, r.r0TransCm);
    r.summary = b;
    if (std::fabs(r.r0LongCm - r.r0TransCm) > 0.3 * r.r0Cm)
        r.summary += "; the two directions disagree: check the split and the exposure";
    if (r.rough) r.summary += "; exposure over 10 ms smears the jitter";
    return r;
}

} // namespace raduk::core
