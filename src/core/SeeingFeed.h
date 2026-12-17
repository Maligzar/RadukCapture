#pragma once
// ============================================================
// SeeingFeed.h -- phase 188.1: the figure fed from the live camera
//
// Planet mode: the analyser's centroid every frame it scores, with the
// frame's own capture time. DIMM mode: the two split images of a star,
// found here in the raw frame (FindTwoSpots). Either way the newest
// samples are kept (up to 2048) and the figure is worked out every few
// seconds, not every frame: 188.0's arithmetic wants a run of frames,
// and the sky does not change faster than that.
//
// A gap of more than a second (a GoTo, a pause, the target lost) starts
// the run again, because the drift fit assumes one smooth stretch.
//
// FindTwoSpots: the frame is summed in 2x2 blocks (which also cancels a
// Bayer pattern), the background is the median of the blocks, and the
// two brightest separate blobs above half the peak are the two images.
// Each centroid is flux-weighted over its blob, back in full pixels.
// ============================================================

#include "SeeingArcsec.h"

#include <algorithm>
#include <cstdint>
#include <deque>
#include <string>
#include <vector>

namespace raduk::core {

struct TwoSpots {
    bool ok = false;
    double x1 = 0, y1 = 0, x2 = 0, y2 = 0;   // full pixels, spot 1 the left/upper
    const char* why = "";
};

// pixels: w*h samples of `channels` interleaved values, 8 or 16 bits.
inline TwoSpots FindTwoSpots(const void* pixels, int w, int h, int bitDepth, int channels = 1) {
    TwoSpots r;
    if (!pixels || w < 8 || h < 8 || (channels != 1 && channels != 3)) { r.why = "no frame"; return r; }
    const int bw = w / 2, bh = h / 2;
    std::vector<float> b((size_t)bw * bh, 0.0f);
    auto at = [&](int x, int y) -> float {
        const size_t i = ((size_t)y * w + x) * channels;
        if (bitDepth > 8) {
            const uint16_t* p = (const uint16_t*)pixels;
            float s = 0; for (int c = 0; c < channels; ++c) s += p[i + c]; return s;
        }
        const uint8_t* p = (const uint8_t*)pixels;
        float s = 0; for (int c = 0; c < channels; ++c) s += p[i + c]; return s;
    };
    for (int y = 0; y < bh; ++y)
        for (int x = 0; x < bw; ++x)
            b[(size_t)y * bw + x] = at(2 * x, 2 * y) + at(2 * x + 1, 2 * y) + at(2 * x, 2 * y + 1) + at(2 * x + 1, 2 * y + 1);
    std::vector<float> tmp(b);
    std::nth_element(tmp.begin(), tmp.begin() + tmp.size() / 2, tmp.end());
    const float bg = tmp[tmp.size() / 2];
    const float peak = *std::max_element(b.begin(), b.end());
    if (peak - bg < 20.0f) { r.why = "no star bright enough"; return r; }
    const float thr = bg + 0.5f * (peak - bg);
    // Connected blobs above the threshold (4-neighbour flood fill).
    std::vector<int> lab(b.size(), 0);
    struct Blob { double sw = 0, sx = 0, sy = 0; float pk = 0; int n = 0; };
    std::vector<Blob> blobs;
    std::vector<int> stack;
    for (int y = 0; y < bh; ++y)
        for (int x = 0; x < bw; ++x) {
            const size_t i = (size_t)y * bw + x;
            if (lab[i] || b[i] < thr) continue;
            blobs.push_back({});
            const int id = (int)blobs.size();
            stack.assign(1, (int)i);
            lab[i] = id;
            while (!stack.empty()) {
                const int k = stack.back(); stack.pop_back();
                const int kx = k % bw, ky = k / bw;
                Blob& bl = blobs[id - 1];
                const double wgt = b[k] - bg;
                bl.sw += wgt; bl.sx += wgt * (2.0 * kx + 1.0); bl.sy += wgt * (2.0 * ky + 1.0);   // block centre, pixel edges at integers
                bl.pk = (std::max)(bl.pk, b[k]); ++bl.n;
                const int nb[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
                for (auto& d : nb) {
                    const int nx = kx + d[0], ny = ky + d[1];
                    if (nx < 0 || ny < 0 || nx >= bw || ny >= bh) continue;
                    const size_t j = (size_t)ny * bw + nx;
                    if (!lab[j] && b[j] >= thr) { lab[j] = id; stack.push_back((int)j); }
                }
            }
        }
    if (blobs.size() < 2) { r.why = blobs.empty() ? "no star" : "one image: is the mask on and the star split?"; return r; }
    std::sort(blobs.begin(), blobs.end(), [](const Blob& a, const Blob& c) { return a.sw > c.sw; });
    if (blobs[1].sw < 0.3 * blobs[0].sw) { r.why = "the second image is too faint: check the mask"; return r; }
    double ax = blobs[0].sx / blobs[0].sw, ay = blobs[0].sy / blobs[0].sw;
    double cx = blobs[1].sx / blobs[1].sw, cy = blobs[1].sy / blobs[1].sw;
    if (cx < ax || (cx == ax && cy < ay)) { std::swap(ax, cx); std::swap(ay, cy); }
    r.x1 = ax; r.y1 = ay; r.x2 = cx; r.y2 = cy; r.ok = true;
    return r;
}

class SeeingFeed {
public:
    struct Config {
        SeeingMode mode = SeeingMode::PlanetOnly;
        double arcsecPerPx = 0, apertureMm = 0;
        double holeMm = 0, separationMm = 0;
        bool starTarget = false;       // planet mode on a star: not "rough"
        double exposureMs = 0;
        double everySec = 5.0;
        size_t keep = 2048;
    };

    void Configure(const Config& c) {
        const bool changed = c.mode != m_cfg.mode;
        m_cfg = c;
        if (changed) Reset();
    }
    void Reset() { m_t.clear(); m_a.clear(); m_b.clear(); m_c.clear(); m_d.clear(); m_lastEval = -1e9; }

    // Planet mode: one centroid.
    void Push(double tSec, double x, double y) {
        if (m_cfg.mode != SeeingMode::PlanetOnly) return;
        Gap(tSec);
        m_t.push_back(tSec); m_a.push_back(x); m_b.push_back(y);
        Trim();
    }
    // DIMM mode: the two images.
    void PushPair(double tSec, const TwoSpots& s) {
        if (m_cfg.mode != SeeingMode::DimmMask || !s.ok) return;
        Gap(tSec);
        m_t.push_back(tSec); m_a.push_back(s.x1); m_b.push_back(s.y1); m_c.push_back(s.x2); m_d.push_back(s.y2);
        Trim();
    }

    // Phase 188.1b: the camera's exposure, read by the caller only when a
    // figure is due (Due), so the camera is not asked every loop. Over
    // 10 ms the figure is marked rough in either mode.
    bool Due(double nowSec) const { return nowSec - m_lastEval >= m_cfg.everySec; }
    void SetExposureMs(double ms) { m_cfg.exposureMs = ms > 0 ? ms : 0.0; }

    // Returns true when a new figure was worked out (at most every everySec).
    bool Tick(double nowSec) {
        if (nowSec - m_lastEval < m_cfg.everySec) return false;
        m_lastEval = nowSec;
        if (m_cfg.mode == SeeingMode::PlanetOnly) {
            SeeingInput in;
            in.t.assign(m_t.begin(), m_t.end()); in.x.assign(m_a.begin(), m_a.end()); in.y.assign(m_b.begin(), m_b.end());
            in.arcsecPerPx = m_cfg.arcsecPerPx; in.apertureM = m_cfg.apertureMm / 1000.0;
            in.exposureMs = m_cfg.exposureMs; in.extendedObject = !m_cfg.starTarget;
            const SeeingResult r = MeasureSeeing(in);
            m_ok = r.ok; m_arcsec = r.seeingArcsec; m_text = r.ok ? r.summary : r.why;
            m_rough = r.rough; m_shake = r.ok && r.shake ? r.shakeHz : 0.0;
            m_shakeArcsec = r.ok && r.shake ? r.shakeArcsec : 0.0;
            m_r0 = r.ok ? r.r0Cm : 0.0;
        } else {
            DimmInput in;
            in.t.assign(m_t.begin(), m_t.end());
            in.x1.assign(m_a.begin(), m_a.end()); in.y1.assign(m_b.begin(), m_b.end());
            in.x2.assign(m_c.begin(), m_c.end()); in.y2.assign(m_d.begin(), m_d.end());
            in.arcsecPerPx = m_cfg.arcsecPerPx;
            in.holeDiameterM = m_cfg.holeMm / 1000.0; in.holeSeparationM = m_cfg.separationMm / 1000.0;
            in.exposureMs = m_cfg.exposureMs;
            const DimmResult r = MeasureSeeingDimm(in);
            m_ok = r.ok; m_arcsec = r.seeingArcsec; m_text = r.ok ? r.summary : r.why;
            m_rough = r.ok && r.rough; m_shake = 0.0; m_shakeArcsec = 0.0;   // the mask cancels the mount
            m_r0 = r.ok ? r.r0Cm : 0.0;
        }
        return true;
    }

    bool Ok() const { return m_ok; }
    double Arcsec() const { return m_arcsec; }
    bool Rough() const { return m_rough; }
    double ShakeHz() const { return m_shake; }
    double ShakeArcsec() const { return m_shakeArcsec; }
    double R0Cm() const { return m_r0; }
    const std::string& Text() const { return m_text; }
    size_t Samples() const { return m_t.size(); }
    const Config& Cfg() const { return m_cfg; }

private:
    void Gap(double t) { if (!m_t.empty() && (t - m_t.back() > 1.0 || t <= m_t.back())) Reset(); }
    void Trim() {
        while (m_t.size() > m_cfg.keep) {
            m_t.pop_front(); m_a.pop_front(); m_b.pop_front();
            if (!m_c.empty()) { m_c.pop_front(); m_d.pop_front(); }
        }
    }
    Config m_cfg;
    std::deque<double> m_t, m_a, m_b, m_c, m_d;
    double m_lastEval = -1e9;
    bool m_ok = false, m_rough = false;
    double m_arcsec = 0, m_shake = 0, m_shakeArcsec = 0, m_r0 = 0;
    std::string m_text = "collecting frames";
};

} // namespace raduk::core
