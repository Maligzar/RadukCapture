#pragma once
// ============================================================
//  CollimationFrame.h -- phase 187.1: the doughnut in a live frame
//
//  187.0's MeasureDonut takes a small float image with one ring in it. A
//  camera frame is not that: it is 8 or 16 bits, often a Bayer mosaic,
//  far larger than the ring, and it has hot pixels that a threshold would
//  count as ring. So this finds the star, cuts a square around it a
//  little over twice the ring's radius, cleans it, and hands that to
//  MeasureDonut, then maps the answer back to frame pixels.
//
//    1. Bin 2x2 into superpixels (RGB24: the three channels averaged).
//       A Bayer mosaic's colours then cancel, and the noise halves.
//    2. Find the star: near the last ring when there was one, else the
//       brightest block of a coarse block-mean map, refined to the
//       centroid and spread of what stands above the background.
//    3. Crop, then a 3x3 median: a hot pixel is one superpixel, a ring
//       is many, so the median removes the first and keeps the second.
//    4. MeasureDonut on the crop.
//
//  A ring that runs off the frame is refused: half a doughnut has its
//  centroid in the wrong place, and the coach would turn screws for it.
//
//  Pure: tests/collimation_coach.cpp.
// ============================================================

#include "CollimationDonut.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace raduk::core {

struct CollimationFrameView {
    const uint8_t* data = nullptr;
    int  width = 0, height = 0;
    int  bitDepth = 8;      // 8 or 16 (little-endian words)
    bool rgb24 = false;     // packed 3 bytes a pixel
};

// The measure, in frame pixels. Valid only when the whole ring is inside
// the frame and MeasureDonut accepted it.
struct FrameDonut {
    DonutResult d;          // ringX/Y, holeX/Y, radiusPx, offsetX/Y in frame px
    bool   found = false;   // a star was found, even if not measured
    double starX = 0, starY = 0;
    std::string why;
};

namespace detail {

// One binned superpixel value for (bx, by), frame pixels 2bx..2bx+1.
inline float CollimationBin(const CollimationFrameView& f, int bx, int by) {
    const int x = bx * 2, y = by * 2;
    if (f.rgb24) {
        float s = 0;
        for (int dy = 0; dy < 2; ++dy) {
            const uint8_t* row = f.data + (size_t)(y + dy) * f.width * 3;
            for (int dx = 0; dx < 2; ++dx) {
                const uint8_t* p = row + (size_t)(x + dx) * 3;
                s += (float)p[0] + (float)p[1] + (float)p[2];
            }
        }
        return s / 12.0f;
    }
    if (f.bitDepth > 8) {
        const uint16_t* d = reinterpret_cast<const uint16_t*>(f.data);
        const size_t a = (size_t)y * f.width + x, b = a + f.width;
        return ((float)d[a] + d[a + 1] + d[b] + d[b + 1]) * 0.25f;
    }
    const size_t a = (size_t)y * f.width + x, b = a + f.width;
    return ((float)f.data[a] + f.data[a + 1] + f.data[b] + f.data[b + 1]) * 0.25f;
}

inline float CollimationMedian9(float* v) {
    std::nth_element(v, v + 4, v + 9);
    return v[4];
}

} // namespace detail

// hintX/hintY/hintR: the last ring, in frame pixels (hintR <= 0: none).
inline FrameDonut MeasureDonutInFrame(const CollimationFrameView& f,
                                      double hintX = 0, double hintY = 0,
                                      double hintR = 0) {
    FrameDonut out;
    if (!f.data || f.width < 64 || f.height < 64) { out.why = "no frame"; return out; }
    const int gw = f.width / 2, gh = f.height / 2;

    // Background of the whole binned frame, from a sparse sample.
    std::vector<float> sample;
    const int step = (std::max)(1, (int)std::sqrt((double)gw * gh / 4096.0));
    for (int by = 0; by < gh; by += step)
        for (int bx = 0; bx < gw; bx += step)
            sample.push_back(detail::CollimationBin(f, bx, by));
    const double bg = DonutMedian(sample);
    std::vector<float> dev(sample.size());
    for (size_t i = 0; i < sample.size(); ++i) dev[i] = std::fabs(sample[i] - (float)bg);
    const double mad = (std::max)(0.5, DonutMedian(dev) * 1.4826);

    // A first guess at the centre and the radius, in superpixels.
    double cx = 0, cy = 0, half = 0;
    if (hintR > 0) {
        cx = hintX / 2.0; cy = hintY / 2.0;
        half = (std::max)(24.0, hintR / 2.0 * 2.2);
    } else {
        const int B = (std::max)(2, (int)std::ceil((std::max)(gw, gh) / 128.0));
        const int nx = gw / B, ny = gh / B;
        double best = -1; int bxBest = 0, byBest = 0;
        for (int j = 0; j < ny; ++j)
            for (int i = 0; i < nx; ++i) {
                double s = 0;
                for (int y = j * B; y < (j + 1) * B; ++y)
                    for (int x = i * B; x < (i + 1) * B; ++x)
                        s += detail::CollimationBin(f, x, y);
                if (s > best) { best = s; bxBest = i; byBest = j; }
            }
        if (best / ((double)B * B) - bg < 3.0 * mad) { out.why = "no star in the frame"; return out; }
        cx = (bxBest + 0.5) * B; cy = (byBest + 0.5) * B;
        half = (std::max)(24.0, 4.0 * B);
    }

    // Refine: centroid and spread of what stands above the background,
    // twice, the window following the star's size.
    double radius = 0;
    for (int pass = 0; pass < 3; ++pass) {
        const int x0 = (std::max)(0, (int)(cx - half)), x1 = (std::min)(gw - 1, (int)(cx + half));
        const int y0 = (std::max)(0, (int)(cy - half)), y1 = (std::min)(gh - 1, (int)(cy + half));
        double peak = bg;
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x) peak = (std::max)(peak, (double)detail::CollimationBin(f, x, y));
        const double thr = bg + (std::max)(5.0 * mad, 0.2 * (peak - bg));
        double sw = 0, sx = 0, sy = 0;
        std::vector<std::pair<int, int>> hits;
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x) {
                const double v = detail::CollimationBin(f, x, y);
                if (v <= thr) continue;
                // A lone bright superpixel is a hot pixel, not star.
                int nb = 0;
                for (int dy = -1; dy <= 1; ++dy)
                    for (int dx = -1; dx <= 1; ++dx) {
                        if (!dx && !dy) continue;
                        const int xx = x + dx, yy = y + dy;
                        if (xx < 0 || yy < 0 || xx >= gw || yy >= gh) continue;
                        if (detail::CollimationBin(f, xx, yy) > thr) ++nb;
                    }
                if (nb < 2) continue;
                sw += v - bg; sx += (v - bg) * x; sy += (v - bg) * y;
                hits.emplace_back(x, y);
            }
        if (sw <= 0 || hits.size() < 6) {
            if (hintR > 0 && pass == 0) { out.why = "the star left the place it was"; return out; }
            out.why = "no star in the frame"; return out;
        }
        cx = sx / sw; cy = sy / sw;
        std::vector<double> dist;
        dist.reserve(hits.size());
        for (auto& h : hits) dist.push_back(std::hypot(h.first - cx, h.second - cy));
        std::sort(dist.begin(), dist.end());
        radius = dist[(size_t)(dist.size() * 0.98)];
        const double want = (std::max)(24.0, radius * 2.2 + 4.0);
        if (std::fabs(want - half) < 2.0 && pass > 0) break;
        half = want;
    }
    out.found = true;
    out.starX = cx * 2.0 + 0.5; out.starY = cy * 2.0 + 0.5;

    // The ring must be whole, with a margin of background around it.
    if (cx - radius * 1.25 < 0 || cy - radius * 1.25 < 0 ||
        cx + radius * 1.25 > gw - 1 || cy + radius * 1.25 > gh - 1) {
        out.why = "the ring runs off the frame: recentre the star";
        return out;
    }

    // Crop and clean.
    const int x0 = (std::max)(0, (int)std::floor(cx - half)), x1 = (std::min)(gw - 1, (int)std::ceil(cx + half));
    const int y0 = (std::max)(0, (int)std::floor(cy - half)), y1 = (std::min)(gh - 1, (int)std::ceil(cy + half));
    const int cw = x1 - x0 + 1, ch = y1 - y0 + 1;
    std::vector<float> raw((size_t)cw * ch), clean((size_t)cw * ch);
    for (int y = 0; y < ch; ++y)
        for (int x = 0; x < cw; ++x)
            raw[(size_t)y * cw + x] = detail::CollimationBin(f, x0 + x, y0 + y);
    for (int y = 0; y < ch; ++y)
        for (int x = 0; x < cw; ++x) {
            float v[9]; int k = 0;
            for (int dy = -1; dy <= 1; ++dy)
                for (int dx = -1; dx <= 1; ++dx) {
                    const int xx = (std::clamp)(x + dx, 0, cw - 1), yy = (std::clamp)(y + dy, 0, ch - 1);
                    v[k++] = raw[(size_t)yy * cw + xx];
                }
            clean[(size_t)y * cw + x] = detail::CollimationMedian9(v);
        }

    DonutResult d = MeasureDonut(clean.data(), cw, ch);
    if (!d.valid) { out.why = d.why; out.d = d; return out; }
    auto fx = [&](double v) { return (x0 + v) * 2.0 + 0.5; };
    auto fy = [&](double v) { return (y0 + v) * 2.0 + 0.5; };
    d.ringX = fx(d.ringX); d.ringY = fy(d.ringY);
    d.holeX = fx(d.holeX); d.holeY = fy(d.holeY);
    d.radiusPx *= 2.0; d.offsetX *= 2.0; d.offsetY *= 2.0;
    out.d = d;
    return out;
}

} // namespace raduk::core
