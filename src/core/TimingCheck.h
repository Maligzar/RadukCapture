#pragma once
// ============================================================
// TimingCheck.h -- phase 191.0: how far the frame stamps are from true
// time, measured with a GPS pulse-per-second LED in the light path
//
// Timing science (PHEMU, occultations, phase 141) needs stamps good to a
// few milliseconds, and SNTP only says the PC's clock is right. What it
// cannot say is how late the camera's stamp is against the photons: USB
// transfer, driver buffering and where in the exposure the stamp sits.
// The only honest answer is a measurement. A GPS receiver's PPS output
// lights an LED at the start of every UTC second, to well under a
// microsecond (RECALLED, typical of timing GPS modules). Recorded through
// the camera, each switch-on is a known instant.
//
// The arithmetic. The stamp s says an exposure of length E started at s;
// it really started at s + delta, and delta is what is measured. The LED
// comes on at a whole second k. The frame whose exposure straddles k is
// partly lit, by the fraction f of its exposure after k:
//
//     f = (s + delta + E - k) / E    so    delta = k - s - E + f E
//
// f comes from the frame's brightness between the dark and lit levels,
// and k is the whole second nearest s + E - f E (|delta| < 0.5 s). A
// switch-on that falls in the gap between frames lights the next frame
// fully and gives only a bound, so it is left out and counted.
//
// The result is delta's median and spread over every usable switch-on.
// It assumes the camera stamps the exposure's start, the convention the
// app records (if it stamps the end, delta is off by E, and the report
// says the assumption).
//
// tests/timing_check.cpp: a simulated LED, a set offset of -37 ms with
// 0.3 ms jitter, sensor noise; the offset comes back.
// ============================================================

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace raduk::core {

struct TimingFrame {
    double stampSec = 0.0;   // the camera's stamp, UTC seconds of day or any epoch on whole UTC seconds
    double level = 0.0;      // mean brightness of the LED region
};

struct TimingResult {
    bool   ok = false;
    std::string why;
    int    onsets = 0;          // switch-ons seen
    int    used = 0;            // partly lit, so measurable
    int    inGap = 0;           // fell between frames: a bound only
    double offsetMs = 0.0;      // median delta: true start minus stamp
    double spreadMs = 0.0;      // robust sigma (1.4826 x MAD)
    double minMs = 0.0, maxMs = 0.0;
    std::vector<double> eachMs;
    std::string summary;
};

namespace timing_detail {
inline double Median(std::vector<double> v) {
    if (v.empty()) return 0.0;
    const size_t m = v.size() / 2;
    std::nth_element(v.begin(), v.begin() + m, v.end());
    double x = v[m];
    if (v.size() % 2 == 0) { std::nth_element(v.begin(), v.begin() + m - 1, v.end()); x = 0.5 * (x + v[m - 1]); }
    return x;
}
inline double Quantile(std::vector<double> v, double q) {
    if (v.empty()) return 0.0;
    const size_t k = (size_t)std::clamp(q * (double)(v.size() - 1), 0.0, (double)(v.size() - 1));
    std::nth_element(v.begin(), v.begin() + k, v.end());
    return v[k];
}
} // namespace timing_detail

inline TimingResult MeasureTiming(const std::vector<TimingFrame>& f, double exposureSec) {
    using namespace timing_detail;
    TimingResult r;
    if (exposureSec <= 0) { r.why = "exposure unknown"; return r; }
    if (f.size() < 20) { r.why = "too few frames"; return r; }
    std::vector<double> lv;
    lv.reserve(f.size());
    for (const auto& x : f) lv.push_back(x.level);
    const double lo = Quantile(lv, 0.10), hi = Quantile(lv, 0.90);
    if (hi - lo <= 0) { r.why = "no LED seen: brightness never changes"; return r; }
    const double mid = 0.5 * (lo + hi);
    // The two levels, from frames clearly on each side.
    std::vector<double> dark, lit;
    for (double v : lv) (v < mid ? dark : lit).push_back(v);
    const double off = Median(dark), on = Median(lit);
    const double span = on - off;
    // Noise from frame-to-frame steps: switch-ons are rare, so the median
    // step is the sensor's (divided by sqrt 2 for the difference).
    std::vector<double> dif;
    for (size_t i = 1; i < lv.size(); ++i) dif.push_back(std::fabs(lv[i] - lv[i - 1]));
    const double noise = 1.4826 * Median(dif) / 1.4142135623730951;
    if (span < 8.0 * (std::max)(noise, 1e-9)) { r.why = "the LED is too faint against the noise"; return r; }

    // Frame gap: the median stamp step minus the exposure.
    std::vector<double> steps;
    for (size_t i = 1; i < f.size(); ++i) steps.push_back(f[i].stampSec - f[i - 1].stampSec);
    const double step = Median(steps);

    for (size_t i = 1; i < f.size(); ++i) {
        const double fa = (f[i - 1].level - off) / span;
        const double fb = (f[i].level - off) / span;
        if (!(fa < 0.05 && fb > 0.05)) continue;      // not a switch-on
        ++r.onsets;
        if (f[i].stampSec - f[i - 1].stampSec > 1.5 * step) continue;   // a dropped frame hides it
        double frac = fb;
        size_t j = i;
        if (fb >= 0.95) {
            // Fully lit at once: the switch-on fell between frames.
            ++r.inGap;
            continue;
        }
        frac = std::clamp(frac, 0.0, 1.0);
        const double s = f[j].stampSec;
        const double kGuess = s + exposureSec - frac * exposureSec;
        const double k = std::round(kGuess);
        const double delta = k - s - exposureSec + frac * exposureSec;
        r.eachMs.push_back(delta * 1000.0);
    }
    r.used = (int)r.eachMs.size();
    if (r.used < 3) { r.why = "fewer than 3 measurable switch-ons (need the LED to come on mid-exposure; try a longer exposure)"; return r; }
    r.offsetMs = Median(r.eachMs);
    std::vector<double> dev;
    for (double d : r.eachMs) dev.push_back(std::fabs(d - r.offsetMs));
    r.spreadMs = 1.4826 * Median(dev);
    r.minMs = *std::min_element(r.eachMs.begin(), r.eachMs.end());
    r.maxMs = *std::max_element(r.eachMs.begin(), r.eachMs.end());
    r.ok = true;
    char b[320];
    std::snprintf(b, sizeof b,
                  "true start is %+.2f ms from the stamp (spread %.2f ms, %d of %d switch-ons measured, %d between frames); "
                  "assumes the stamp marks the exposure's start",
                  r.offsetMs, r.spreadMs, r.used, r.onsets, r.inGap);
    r.summary = b;
    return r;
}

} // namespace raduk::core
