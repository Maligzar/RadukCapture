#pragma once
// ============================================================
// DetailRunStack.h -- phase 185.1b: the Detail meter for every run,
// whatever the preview is showing
//
// 185.1a measured the preview's own STACK, so a run recorded with no
// STACK mode on had no figure at all, and one recorded with STACK 3 or
// the exponential stack had a different figure from one with STACK 10
// for the same sky. This keeps its own small stack for the meter, the
// same way every run: the same quality gate and centroid registration as
// the quick-look stack (QuickLookStacker), the last kDepth admitted
// frames in 16 bits on the superpixel grid (LiveStack), and a reading
// every kMeasureEverySec on that mean (MeasureDetailSuper).
//
// Small on purpose. Only a kCropSuper-superpixel square around the
// target is stacked (128 for the window, 32 a side for the seeing
// shifts), so it costs about 4 MB at any sensor size, where a full-frame
// ring of ten at 3840x2160 would be 250 MB beside the write buffer. It
// takes at most one frame every kOfferEverySec: the centroid is a pass
// over the whole frame, and ten good frames in two seconds need no more.
// The crop moves only when the target has drifted kReanchorPx from its
// centre (or the stacker re-anchors on a real move), and moving it starts
// the stack again, because frames cut from two places do not register.
//
// Display only in the sense the quick-look stack is: nothing here touches
// the frames written to disk. The figure it gives goes on record.
//
// Pure: tests/detail_meter.cpp section 8.
// ============================================================

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "DetailMeter.h"
#include "LiveStack.h"
#include "QuickLookStacker.h"

namespace raduk::core {

class DetailRunStack {
public:
    static constexpr int    kDepth           = 10;     // admitted frames in the stack
    static constexpr double kMeasureEverySec = 2.0;    // as 185.1a
    static constexpr double kOfferEverySec   = 0.05;   // at most 20 frames a second
    static constexpr int    kCropSuper       = 192;    // superpixels a side
    static constexpr int    kWindowSuper     = 128;    // the meter's window, superpixels
    static constexpr int    kReanchorPx      = 48;     // buffer px of drift that moves the crop

    // A new run: nothing from before it is in the stack or the readings.
    void Reset() {
        m_ql.Reset();
        m_live.Configure(kDepth, false);
        m_live.Reset(0, 0);
        m_haveCrop = false;
        m_lastOffer = m_lastMeasure = -1e300;
        m_last = DetailResult{};
        m_readings = 0;
    }

    // One preview frame. rgb8: the preview's debayered buffer (w x h x 3),
    // which the gate scores and the centroid reads; raw: the Bayer frame
    // that debayer was made from (RGGB, as the preview assumes), 8-bit or
    // 16-bit little-endian. nowSec: any steady clock in seconds. True when
    // this call took a reading (Last() is new).
    bool Offer(const uint8_t* rgb8, const uint8_t* raw, int w, int h, int bitDepth,
               double nowSec, double sensorArcsecPerPx, double apertureMm) {
        if (!rgb8 || !raw || w < 64 || h < 64 || (bitDepth != 8 && bitDepth != 16)) return false;
        if (nowSec - m_lastOffer < kOfferEverySec) return false;
        m_lastOffer = nowSec;

        const QuickLookVerdict v = m_ql.Offer(rgb8, w, h);
        if (!v.admit) return false;
        const int refX = m_ql.RefX(), refY = m_ql.RefY();

        const int cw = (std::min)(2 * kCropSuper, w & ~1);
        const int ch = (std::min)(2 * kCropSuper, h & ~1);
        if (!m_haveCrop || m_cw != cw || m_ch != ch ||
            std::abs(refX - (m_ox + cw / 2)) > kReanchorPx ||
            std::abs(refY - (m_oy + ch / 2)) > kReanchorPx) {
            m_cw = cw; m_ch = ch;
            // Even, so the crop starts on an RGGB block like the sensor.
            m_ox = std::clamp(refX - cw / 2, 0, w - cw) & ~1;
            m_oy = std::clamp(refY - ch / 2, 0, h - ch) & ~1;
            m_live.Configure(kDepth, false);
            m_live.Reset(cw / 2, ch / 2);
            m_haveCrop = true;
        }

        // The crop as a 16-bit Bayer plane, then superpixels.
        m_raw16.resize((size_t)m_cw * m_ch);
        for (int y = 0; y < m_ch; ++y) {
            uint16_t* d = &m_raw16[(size_t)y * m_cw];
            const size_t at = (size_t)(m_oy + y) * w + m_ox;
            if (bitDepth == 16) {
                std::memcpy(d, raw + at * 2, (size_t)m_cw * 2);
            } else {
                const uint8_t* s = raw + at;
                for (int x = 0; x < m_cw; ++x) d[x] = (uint16_t)(s[x] << 8);
            }
        }
        livestack::SuperFromBayer16(m_raw16.data(), m_cw, m_ch, 0, 0, m_frame);
        // The stacker's shift is in buffer px; the stack's grid is superpixels.
        m_live.Add(m_frame, v.fdx * 0.5f, v.fdy * 0.5f);

        if (m_ql.Learning() || m_live.Filled() < kDepth) return false;
        if (nowSec - m_lastMeasure < kMeasureEverySec) return false;
        m_lastMeasure = nowSec;
        m_last = MeasureDetailSuper(m_live.Mean().data(), m_live.Width(), m_live.Height(),
                                    (refX - m_ox) / 2, (refY - m_oy) / 2,
                                    sensorArcsecPerPx, apertureMm, kWindowSuper);
        ++m_readings;
        return true;
    }

    const DetailResult& Last() const { return m_last; }
    int  Readings() const { return m_readings; }   // readings taken since Reset
    int  Admitted() const { return m_ql.Admitted(); }
    int  Filled()   const { return m_live.Filled(); }

private:
    QuickLookStacker      m_ql;
    livestack::LiveStack  m_live;
    std::vector<uint16_t> m_raw16;
    std::vector<float>    m_frame;
    bool   m_haveCrop = false;
    int    m_ox = 0, m_oy = 0, m_cw = 0, m_ch = 0;
    double m_lastOffer = -1e300, m_lastMeasure = -1e300;
    DetailResult m_last;
    int    m_readings = 0;
};

} // namespace raduk::core
