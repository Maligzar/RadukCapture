#pragma once
// ============================================================
// LiveStack.h -- Phase 183.1a: the live stack's arithmetic, finished
//
// Phase 74 stacks the preview's 8-bit display buffer at whole, even
// pixel shifts, and shows the plain mean. Three things hold it below
// what a live planetary stack can be:
//
//   - 8 bits. A mean of ten 8-bit frames has no more levels than one,
//     so the noise it removed cannot show as smoother tone, and any
//     sharpening afterwards amplifies quantisation steps.
//   - Even shifts. Snapping to 2 buffer px (one superpixel) leaves up to
//     half a superpixel of registration error per frame, which is blur
//     the stack adds itself.
//   - No sharpening. A stack is softer than its best frame by design;
//     what makes it worth looking at is that its noise is low enough to
//     sharpen. Without that step the live stack can only ever look worse
//     than the best single frame, which is what 183.0's replay shows.
//
// This file is the pure part: frames as float RGB on the SUPERPIXEL grid
// (one value per colour per 2x2 Bayer block, which is all the colour
// information a superpixel debayer has), a ring or an exponentially
// weighted mean, a cubic sub-pixel shift, and a trous wavelet
// sharpening. PreviewRenderer wires it in 183.1b. No Windows:
// tests/live_stack.cpp.
//
// The wavelet is the standard starlet: a B3 spline [1 4 6 4 1]/16
// applied separably with holes 2^k, detail k the difference between
// successive smoothings. With every gain 1 the layers sum back to the
// input exactly, so "no sharpening" is an identity, not an approximation.
// ============================================================

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

#include "FITSFormat.h"

namespace raduk::core::livestack {

constexpr int kLayers = 6;
using Gains = std::array<float, kLayers>;     // 1 = leave the layer alone
inline Gains NeutralGains() { Gains g; g.fill(1.0f); return g; }

// Shift+B's four steps. Most of the gain goes on the finest two layers
// (1 and 2 superpixels), where seeing-limited detail lives at planetary
// scale; layers 4 to 6 are left alone so the disc's shading is kept.
// UNVERIFIED(item 6): are these the right strengths on a real stack?
inline Gains PresetGains(int level) {
    switch (level) {
        case 1:  return {1.6f, 1.3f, 1.1f, 1.0f, 1.0f, 1.0f};
        case 2:  return {2.2f, 1.7f, 1.25f, 1.05f, 1.0f, 1.0f};
        case 3:  return {3.0f, 2.2f, 1.5f, 1.1f, 1.0f, 1.0f};
        default: return NeutralGains();
    }
}

// "g1,g2,...,g6" from rig.ini; false (and `g` untouched) unless all six
// parse as numbers from 0 to 10.
inline bool ParseGains(const std::string& text, Gains& g) {
    Gains t{};
    size_t at = 0;
    for (int i = 0; i < kLayers; ++i) {
        const size_t end = text.find(',', at);
        const std::string part = text.substr(at, end == std::string::npos ? std::string::npos : end - at);
        char* stop = nullptr;
        const float v = std::strtof(part.c_str(), &stop);
        if (part.empty() || stop == part.c_str() || !(v >= 0.0f && v <= 10.0f)) return false;
        t[(size_t)i] = v;
        if (i < kLayers - 1) { if (end == std::string::npos) return false; at = end + 1; }
        else if (end != std::string::npos) return false;
    }
    g = t;
    return true;
}

// ── Frames ──────────────────────────────────────────────────

// A Bayer plane (16-bit, left-aligned, as ser::ToPlane16 and the camera
// give it) to float RGB on the superpixel grid. redX/redY: where red sits
// in each 2x2 block (RGGB 0,0; GRBG 1,0; GBRG 0,1; BGGR 1,1). Values stay
// in 0..65535, so nothing is lost before the stack.
inline void SuperFromBayer16(const uint16_t* p, int w, int h, int redX, int redY,
                             std::vector<float>& out) {
    const int sw = w / 2, sh = h / 2;
    out.assign((size_t)sw * sh * 3, 0.0f);
    for (int j = 0; j < sh; ++j)
        for (int i = 0; i < sw; ++i) {
            auto at = [&](int dx, int dy) {
                return (float)p[(size_t)(2 * j + dy) * w + (size_t)(2 * i + dx)];
            };
            float* d = &out[((size_t)j * sw + i) * 3];
            d[0] = at(redX, redY);
            d[1] = 0.5f * (at(1 - redX, redY) + at(redX, 1 - redY));
            d[2] = at(1 - redX, 1 - redY);
        }
}

// Catmull-Rom weights. Not bilinear: at half a pixel bilinear is a
// [0.5 0.5] filter that halves the finest detail, and on a test disc that
// cost more than the half-pixel error it removed (RMS 879 against 651 for
// whole steps); cubic, 143 (tests/live_stack.cpp). It reproduces a linear
// ramp exactly and a whole-pixel shift exactly.
inline void CubicWeights(float t, float w[4]) {   // samples at -1, 0, 1, 2 around the floor
    const float t2 = t * t, t3 = t2 * t;
    w[0] = 0.5f * (-t3 + 2 * t2 - t);
    w[1] = 0.5f * (3 * t3 - 5 * t2 + 2);
    w[2] = 0.5f * (-3 * t3 + 4 * t2 + t);
    w[3] = 0.5f * (t3 - t2);
}
// dst(x,y) = src(x - dx, y - dy), zero outside; superpixel units, any
// real shift. Separable: rows into tmp, then columns into dst.
inline void ShiftCubic(const float* src, float* dst, float* tmp, int sw, int sh, float dx, float dy) {
    auto taps = [](float d, int& base, float w[4]) {
        const float u = -d, fl = std::floor(u);     // sample at x + u
        base = (int)fl;
        CubicWeights(u - fl, w);
    };
    int bx, by; float wx[4], wy[4];
    taps(dx, bx, wx); taps(dy, by, wy);
    for (int y = 0; y < sh; ++y)
        for (int x = 0; x < sw; ++x)
            for (int c = 0; c < 3; ++c) {
                float s = 0.0f;
                for (int k = 0; k < 4; ++k) {
                    const int xi = x + bx + k - 1;
                    if (xi >= 0 && xi < sw) s += wx[k] * src[((size_t)y * sw + xi) * 3 + c];
                }
                tmp[((size_t)y * sw + x) * 3 + c] = s;
            }
    for (int y = 0; y < sh; ++y)
        for (int x = 0; x < sw; ++x)
            for (int c = 0; c < 3; ++c) {
                float s = 0.0f;
                for (int k = 0; k < 4; ++k) {
                    const int yi = y + by + k - 1;
                    if (yi >= 0 && yi < sh) s += wy[k] * tmp[((size_t)yi * sw + x) * 3 + c];
                }
                dst[((size_t)y * sw + x) * 3 + c] = s;
            }
}

// ── The stack ───────────────────────────────────────────────

class LiveStack {
public:
    // depth: frames in the ring. exponential: weight new frames by alpha
    // instead, as SharpCap does, with no ring to hold.
    void Configure(int depth, bool exponential, float alpha = 0.1f) {
        m_depth = std::clamp(depth, 1, 64);
        m_exp = exponential;
        m_alpha = std::clamp(alpha, 0.01f, 1.0f);
        Reset(m_sw, m_sh);
    }
    void Reset(int sw, int sh) {
        m_sw = sw; m_sh = sh;
        const size_t n = (size_t)sw * sh * 3;
        m_sum.assign(n, 0.0);
        m_mean.assign(n, 0.0f);
        m_ring.clear();
        if (!m_exp) m_ring.assign((size_t)m_depth, std::vector<float>(n, 0.0f));
        m_head = m_filled = 0;
        m_tmp.assign(n, 0.0f);
        m_shiftTmp.assign(n, 0.0f);
    }
    int  Width()  const { return m_sw; }
    int  Height() const { return m_sh; }
    int  Filled() const { return m_filled; }
    bool Exponential() const { return m_exp; }

    // One admitted frame, superpixel float RGB, with the shift that
    // registers it (superpixels; the stacker's buffer-pixel shift / 2).
    void Add(const std::vector<float>& frame, float dx, float dy) {
        const size_t n = (size_t)m_sw * m_sh * 3;
        if (frame.size() != n || n == 0) return;
        ShiftCubic(frame.data(), m_tmp.data(), m_shiftTmp.data(), m_sw, m_sh, dx, dy);
        if (m_exp) {
            const float a = m_filled == 0 ? 1.0f : m_alpha;
            for (size_t k = 0; k < n; ++k) m_mean[k] += a * (m_tmp[k] - m_mean[k]);
            if (m_filled < 1000000) ++m_filled;
            return;
        }
        std::vector<float>& slot = m_ring[(size_t)m_head];
        if (m_filled >= m_depth) for (size_t k = 0; k < n; ++k) m_sum[k] -= slot[k];
        slot.swap(m_tmp);
        for (size_t k = 0; k < n; ++k) m_sum[k] += slot[k];
        if (m_tmp.size() != n) m_tmp.assign(n, 0.0f);
        m_head = (m_head + 1) % m_depth;
        if (m_filled < m_depth) ++m_filled;
        const double inv = 1.0 / (double)m_filled;
        for (size_t k = 0; k < n; ++k) m_mean[k] = (float)(m_sum[k] * inv);
    }
    // Double sums: a float running sum that adds and subtracts thousands
    // of 16-bit frames drifts; a double does not at this scale.
    const std::vector<float>& Mean() const { return m_mean; }

private:
    int m_sw = 0, m_sh = 0, m_depth = 10, m_head = 0, m_filled = 0;
    bool m_exp = false;
    float m_alpha = 0.1f;
    std::vector<double> m_sum;
    std::vector<float> m_mean, m_tmp, m_shiftTmp;
    std::vector<std::vector<float>> m_ring;
};

// ── Sharpening ──────────────────────────────────────────────

// One B3-spline smoothing with holes of `step`, separable, edges mirrored.
inline void SmoothB3(const float* in, float* out, float* tmp, int sw, int sh, int step) {
    static const float k[5] = {1.0f / 16, 4.0f / 16, 6.0f / 16, 4.0f / 16, 1.0f / 16};
    auto mir = [](int v, int n) {
        if (n == 1) return 0;
        while (v < 0 || v >= n) v = v < 0 ? -v : 2 * (n - 1) - v;
        return v;
    };
    for (int y = 0; y < sh; ++y)
        for (int x = 0; x < sw; ++x)
            for (int c = 0; c < 3; ++c) {
                float s = 0.0f;
                for (int t = -2; t <= 2; ++t) s += k[t + 2] * in[((size_t)y * sw + mir(x + t * step, sw)) * 3 + c];
                tmp[((size_t)y * sw + x) * 3 + c] = s;
            }
    for (int y = 0; y < sh; ++y)
        for (int x = 0; x < sw; ++x)
            for (int c = 0; c < 3; ++c) {
                float s = 0.0f;
                for (int t = -2; t <= 2; ++t) s += k[t + 2] * tmp[((size_t)mir(y + t * step, sh) * sw + x) * 3 + c];
                out[((size_t)y * sw + x) * 3 + c] = s;
            }
}

// out = residual + sum(gain_k * detail_k). Layer 0 is the finest (1
// superpixel), layer 5 the coarsest (32). Gains of 1 return the input.
inline void Sharpen(const std::vector<float>& in, std::vector<float>& out, int sw, int sh,
                    const Gains& g) {
    const size_t n = (size_t)sw * sh * 3;
    out.assign(n, 0.0f);
    if (in.size() != n || n == 0) return;
    int last = -1;                                   // the coarsest layer that changes anything
    for (int L = 0; L < kLayers; ++L) if (g[(size_t)L] != 1.0f) last = L;
    if (last < 0) { out = in; return; }
    std::vector<float> cur(in), next(n), tmp(n);
    for (int L = 0; L <= last; ++L) {
        SmoothB3(cur.data(), next.data(), tmp.data(), sw, sh, 1 << L);
        const float gl = g[(size_t)L];
        for (size_t q = 0; q < n; ++q) out[q] += gl * (cur[q] - next[q]);
        cur.swap(next);
    }
    for (size_t q = 0; q < n; ++q) out[q] += cur[q];   // the residual
}

// ── Display ─────────────────────────────────────────────────

// Superpixel float RGB (0..65535) back to the preview's full-size 8-bit
// buffer, each superpixel written to its 2x2 block as the preview's own
// debayer does. Clipped, never wrapped.
inline void ToPreview8(const std::vector<float>& img, int sw, int sh, uint8_t* rgb, int w, int h) {
    for (int y = 0; y + 1 < h && y / 2 < sh; y += 2)
        for (int x = 0; x + 1 < w && x / 2 < sw; x += 2) {
            const float* s = &img[((size_t)(y / 2) * sw + (size_t)(x / 2)) * 3];
            uint8_t v[3];
            for (int c = 0; c < 3; ++c) v[c] = (uint8_t)std::clamp(s[c] / 256.0f + 0.5f, 0.0f, 255.0f);
            for (int dy = 0; dy < 2; ++dy)
                for (int dx = 0; dx < 2; ++dx) {
                    uint8_t* d = &rgb[((size_t)(y + dy) * w + (size_t)(x + dx)) * 3];
                    d[0] = v[0]; d[1] = v[1]; d[2] = v[2];
                }
        }
}

// The superpixel image as 16-bit RGB, for SAVE (FITS, 16-bit PNG).
inline void To16(const std::vector<float>& img, std::vector<uint16_t>& out) {
    out.resize(img.size());
    for (size_t q = 0; q < img.size(); ++q)
        out[q] = (uint16_t)std::clamp(img[q] + 0.5f, 0.0f, 65535.0f);
}

// A 16-bit RGB image as one FITS file: NAXIS3 = 3 planes, red, green,
// blue, BITPIX 16 with BZERO 32768 as the capture's own FITS does.
// `img` is interleaved RGB, sw*sh*3.
// `type`, when given, replaces the live stack's STACKTYP and CREATOR
// note (phase 183.7's archive stack writes "best-N%").
inline std::vector<uint8_t> RgbFits16(const std::vector<uint16_t>& img, int sw, int sh,
                                      int frames, bool exponential, const char* type = nullptr) {
    namespace fx = raduk::core::fits;
    std::string h;
    h += fx::CardBool("SIMPLE", true, "conforms to FITS");
    h += fx::CardInt("BITPIX", 16, "16-bit samples");
    h += fx::CardInt("NAXIS", 3);
    h += fx::CardInt("NAXIS1", sw);
    h += fx::CardInt("NAXIS2", sh);
    h += fx::CardInt("NAXIS3", 3, "planes: red, green, blue");
    h += fx::CardInt("BZERO", 32768, "unsigned 16-bit");
    h += fx::CardInt("BSCALE", 1);
    if (type) {
        h += fx::CardInt("STACKCNT", frames, "frames in the mean");
        h += fx::CardString("STACKTYP", type, "RadukCapture archive stack");
        h += fx::CardString("CREATOR", "RadukCapture", "phase 183.7, unsharpened");
    } else {
        h += fx::CardInt("STACKCNT", frames, exponential ? "frames in the weighted mean" : "frames in the ring");
        h += fx::CardString("STACKTYP", exponential ? "exponential" : "ring", "RadukCapture live stack");
        h += fx::CardString("CREATOR", "RadukCapture", "phase 183.1b, unsharpened");
    }
    h += fx::CardEnd();
    h.append(fx::PaddingFor(h.size()), ' ');
    std::vector<uint8_t> out(h.begin(), h.end());
    const size_t px = (size_t)sw * sh;
    if (img.size() != px * 3) return out;
    const size_t dataAt = out.size();
    out.resize(dataAt + px * 3 * 2);
    for (int c = 0; c < 3; ++c)
        for (size_t i = 0; i < px; ++i) {
            const uint16_t v = (uint16_t)(img[i * 3 + (size_t)c] ^ 0x8000);   // minus BZERO
            uint8_t* d = &out[dataAt + ((size_t)c * px + i) * 2];
            d[0] = (uint8_t)(v >> 8); d[1] = (uint8_t)(v & 0xFF);            // big-endian
        }
    out.resize(out.size() + fx::PaddingFor(out.size() - dataAt), 0);
    return out;
}

} // namespace raduk::core::livestack
