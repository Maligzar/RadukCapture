#pragma once
// ============================================================
// DetailMeter.h -- phase 185.0: how fine the captured detail is, in
// arcseconds
//
// Every quality figure the app shows today is relative: the seeing score
// compares a frame with the best of the last few seconds, sharpness
// depends on the target, the focus and the exposure. None of them can say
// whether tonight's Jupiter carried finer detail than last week's, or how
// close the rig came to what the telescope can resolve at all.
//
// This measures it in the sky's own units. Take a square window of an
// image (a stack is best: noise falls, detail stays), and its radial power
// spectrum: how much signal there is at each spatial frequency. Detail
// gives power that falls with frequency; noise gives a flat floor. The
// finest detail recorded is where the signal meets that floor. Its period
// in pixels, times the plate scale, is the finest period in arcseconds.
//
// The telescope's own limit in the same units is the optical cutoff: no
// period finer than lambda/D reaches the sensor at all (0.56" for 203 mm at
// 550 nm). So "finest period 0.9", limit 0.56"" says the night delivered
// 62% of the instrument. Dawes' limit (116/D mm, 0.57" here) is close to
// lambda/D by coincidence of convention, which makes the number easy to
// read against the figure astronomers already know.
//
// Method choices, all INFERRED and to be calibrated against the owner's
// finished stacks on 3 to 5 nights (185.2):
//   - the floor is the median power of the outer band (0.75 to 1.0 of
//     Nyquist), where a planetary stack at this sampling holds noise only;
//   - the signal "meets" the floor where the smoothed power first falls
//     below kFloorFactor times it, walking outward from low frequency;
//   - a Hann window keeps the window's edge from posing as detail.
//
// Pure, no allocation beyond the window: tests/detail_meter.cpp.
// ============================================================

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdint>
#include <vector>

namespace raduk::core {

struct DetailResult {
    bool   valid = false;
    double cutoffCyclesPerPx = 0.0;   // where signal meets the floor
    double finestPeriodPx = 0.0;      // 1 / cutoff
    double finestPeriodArcsec = 0.0;  // times the plate scale (0 if none given)
    double opticalLimitArcsec = 0.0;  // lambda / D (0 if no aperture given)
    double fractionOfLimit = 0.0;     // limit / finest, 1.0 = everything the optics pass
    double floorPower = 0.0;
    int    windowPx = 0;
    const char* why = "";             // when !valid
};

struct DetailInput {
    const float* pixels = nullptr;    // luminance, row-major
    int    width = 0, height = 0;
    int    centerX = -1, centerY = -1;   // the target; -1 = the frame's centre
    int    windowPx = 256;            // a power of two, 32..1024
    double arcsecPerPx = 0.0;         // the solved plate scale (phase 110)
    double apertureMm = 0.0;
    double wavelengthNm = 550.0;
};

namespace detail_meter {
constexpr double kPi = 3.14159265358979323846;
constexpr double kFloorFactor = 4.0;   // power: twice the floor in amplitude

inline bool IsPow2(int n) { return n > 0 && (n & (n - 1)) == 0; }

// In-place iterative radix-2 FFT.
inline void Fft(std::vector<std::complex<double>>& a) {
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i) {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(a[i], a[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1) {
        const double ang = -2.0 * kPi / (double)len;
        const std::complex<double> wl(std::cos(ang), std::sin(ang));
        for (size_t i = 0; i < n; i += len) {
            std::complex<double> w(1.0, 0.0);
            for (size_t k = 0; k < len / 2; ++k) {
                const auto u = a[i + k], v = a[i + k + len / 2] * w;
                a[i + k] = u + v;
                a[i + k + len / 2] = u - v;
                w *= wl;
            }
        }
    }
}
} // namespace detail_meter

// The radial power spectrum of an N x N Hann-windowed patch, mean removed.
// Bin r holds frequencies in [r, r+1) cycles per window, r = 0 .. N/2.
inline std::vector<double> RadialPowerSpectrum(const DetailInput& in, int& usedN) {
    using namespace detail_meter;
    std::vector<double> out;
    int n = in.windowPx;
    while (n > 32 && (n > in.width || n > in.height)) n >>= 1;
    if (!IsPow2(n) || n < 32 || n > in.width || n > in.height || !in.pixels) { usedN = 0; return out; }
    usedN = n;
    int cx = in.centerX < 0 ? in.width / 2 : in.centerX;
    int cy = in.centerY < 0 ? in.height / 2 : in.centerY;
    const int x0 = std::clamp(cx - n / 2, 0, in.width - n);
    const int y0 = std::clamp(cy - n / 2, 0, in.height - n);

    double mean = 0.0;
    for (int y = 0; y < n; ++y)
        for (int x = 0; x < n; ++x) mean += in.pixels[(size_t)(y0 + y) * in.width + (x0 + x)];
    mean /= (double)n * n;

    std::vector<double> hann(n);
    for (int i = 0; i < n; ++i) hann[i] = 0.5 - 0.5 * std::cos(2.0 * kPi * i / (n - 1));

    std::vector<std::complex<double>> grid((size_t)n * n);
    for (int y = 0; y < n; ++y)
        for (int x = 0; x < n; ++x)
            grid[(size_t)y * n + x] = (in.pixels[(size_t)(y0 + y) * in.width + (x0 + x)] - mean) * hann[x] * hann[y];

    std::vector<std::complex<double>> line(n);
    for (int y = 0; y < n; ++y) {                       // rows
        for (int x = 0; x < n; ++x) line[x] = grid[(size_t)y * n + x];
        Fft(line);
        for (int x = 0; x < n; ++x) grid[(size_t)y * n + x] = line[x];
    }
    for (int x = 0; x < n; ++x) {                       // columns
        for (int y = 0; y < n; ++y) line[y] = grid[(size_t)y * n + x];
        Fft(line);
        for (int y = 0; y < n; ++y) grid[(size_t)y * n + x] = line[y];
    }

    const int half = n / 2;
    out.assign(half + 1, 0.0);
    std::vector<int> count(half + 1, 0);
    for (int y = 0; y < n; ++y) {
        const int fy = y <= half ? y : y - n;
        for (int x = 0; x < n; ++x) {
            const int fx = x <= half ? x : x - n;
            const int r = (int)std::floor(std::sqrt((double)fx * fx + (double)fy * fy));
            if (r > half) continue;
            out[r] += std::norm(grid[(size_t)y * n + x]);
            ++count[r];
        }
    }
    for (int r = 0; r <= half; ++r) if (count[r]) out[r] /= count[r];
    return out;
}

inline DetailResult MeasureDetail(const DetailInput& in) {
    using namespace detail_meter;
    DetailResult res;
    int n = 0;
    const std::vector<double> ps = RadialPowerSpectrum(in, n);
    res.windowPx = n;
    if (ps.empty()) { res.why = "the image is smaller than a 32 px window"; return res; }
    const int half = n / 2;

    // The floor: the median of the outer band.
    std::vector<double> outer(ps.begin() + (3 * half) / 4, ps.end());
    std::nth_element(outer.begin(), outer.begin() + outer.size() / 2, outer.end());
    res.floorPower = outer[outer.size() / 2];
    if (!(res.floorPower > 0.0)) { res.why = "no noise floor (a blank or synthetic-flat image)"; return res; }

    // Walk outward over a 3-bin running mean, from bin 2 (bins 0-1 are the
    // window and the target's outline, not detail).
    auto smooth = [&](int r) {
        const int a = (std::max)(1, r - 1), b = (std::min)(half, r + 1);
        double s = 0.0; for (int k = a; k <= b; ++k) s += ps[k];
        return s / (b - a + 1);
    };
    if (smooth(2) < kFloorFactor * res.floorPower) { res.why = "no detail above the noise"; return res; }
    int cut = 2;
    while (cut < half && smooth(cut + 1) >= kFloorFactor * res.floorPower) ++cut;

    res.valid = true;
    res.cutoffCyclesPerPx = (double)cut / n;
    res.finestPeriodPx = (double)n / cut;
    if (in.arcsecPerPx > 0.0) res.finestPeriodArcsec = res.finestPeriodPx * in.arcsecPerPx;
    if (in.apertureMm > 0.0 && in.wavelengthNm > 0.0)
        res.opticalLimitArcsec = (in.wavelengthNm * 1e-9) / (in.apertureMm * 1e-3) * 206264.806;
    if (res.finestPeriodArcsec > 0.0 && res.opticalLimitArcsec > 0.0)
        res.fractionOfLimit = (std::min)(1.0, res.opticalLimitArcsec / res.finestPeriodArcsec);
    return res;
}

namespace detail_meter {
// The window cropped around (cx, cy) from an interleaved RGB buffer of
// any sample type, as Rec. 601 luminance, then measured.
template <typename T>
inline DetailResult MeasureRgbCrop(const T* rgb, int w, int h, int cx, int cy,
                                   double arcsecPerPx, double apertureMm, int windowPx) {
    DetailResult res;
    if (!rgb || w <= 0 || h <= 0) { res.why = "no image"; return res; }
    int n = windowPx;
    while (n > 32 && (n > w || n > h)) n >>= 1;
    if (n < 32 || n > w || n > h) { res.why = "the image is smaller than a 32 px window"; return res; }
    if (cx < 0) cx = w / 2;
    if (cy < 0) cy = h / 2;
    const int x0 = std::clamp(cx - n / 2, 0, w - n), y0 = std::clamp(cy - n / 2, 0, h - n);
    std::vector<float> lum((size_t)n * n);
    for (int y = 0; y < n; ++y) {
        const T* row = rgb + ((size_t)(y0 + y) * w + x0) * 3;
        for (int x = 0; x < n; ++x)
            lum[(size_t)y * n + x] = 0.299f * (float)row[3 * x] + 0.587f * (float)row[3 * x + 1] +
                                     0.114f * (float)row[3 * x + 2];
    }
    DetailInput in;
    in.pixels = lum.data(); in.width = n; in.height = n; in.windowPx = n;
    in.arcsecPerPx = arcsecPerPx; in.apertureMm = apertureMm;
    return MeasureDetail(in);
}
} // namespace detail_meter

// Phase 185.1: the measure on an 8-bit RGB buffer, cropped around (cx, cy)
// to a window that fits. Luminance as Rec. 601 weights; an 8-bit image's
// quantisation floor is part of the noise floor. Kept for 8-bit sources;
// since 185.1b the stacks are measured with MeasureDetailSuper below.
inline DetailResult MeasureDetailRgb8(const uint8_t* rgb, int w, int h, int cx, int cy,
                                      double arcsecPerPx, double apertureMm, int windowPx = 256) {
    return detail_meter::MeasureRgbCrop(rgb, w, h, cx, cy, arcsecPerPx, apertureMm, windowPx);
}

// Phase 185.1b: the measure on a 16-bit stack's own mean (core/LiveStack.h:
// float RGB, 0..65535, on the superpixel grid), so no 8-bit quantisation
// joins the floor. (cx, cy) and the window are in SUPERPIXELS, and
// arcsecPerPx is the SENSOR's plate scale: a superpixel is two sensor
// pixels, so the scale doubles here. The default 128-superpixel window is
// the same patch of sky as 185.1a's 256 px one.
//
// Why not the 8-bit preview any more: ToPreview8 writes each superpixel
// to a 2x2 block, so the outer quarter of that image's band, where the
// floor is read, holds the block lattice's images of the spectrum, not
// the stack's noise. On the superpixel grid the outer quarter is noise.
inline DetailResult MeasureDetailSuper(const float* rgb, int sw, int sh, int cx, int cy,
                                       double sensorArcsecPerPx, double apertureMm,
                                       int windowSuperPx = 128) {
    return detail_meter::MeasureRgbCrop(rgb, sw, sh, cx, cy,
                                        sensorArcsecPerPx > 0.0 ? 2.0 * sensorArcsecPerPx : 0.0,
                                        apertureMm, windowSuperPx);
}

// Phase 185.1b: a run's best reading. The finest period is the figure
// that goes on record (observation record, FITS header, [STATS]); the
// fraction of the optical limit goes with that same reading, never a
// best taken from a different one.
struct DetailRunBest {
    int    measured = 0;          // valid readings offered this run
    double finestArcsec = 0.0;    // 0 = none yet
    double fraction = 0.0;        // of lambda/D, at that reading; 0 = no aperture
    double limitArcsec = 0.0;

    void Begin() { *this = DetailRunBest{}; }
    bool Has() const { return finestArcsec > 0.0; }
    // True when this reading is the run's new best.
    bool Offer(const DetailResult& r) {
        if (!r.valid || !(r.finestPeriodArcsec > 0.0)) return false;
        ++measured;
        if (finestArcsec > 0.0 && r.finestPeriodArcsec >= finestArcsec) return false;
        finestArcsec = r.finestPeriodArcsec;
        fraction = r.fractionOfLimit;
        limitArcsec = r.opticalLimitArcsec;
        return true;
    }
};

} // namespace raduk::core
