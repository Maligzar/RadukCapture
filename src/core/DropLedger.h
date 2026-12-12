#pragma once
// ============================================================
//  DropLedger.h -- phase 146.0: every frame a run did not keep, accounted
//
//  A frame can be lost in four places, and until now only two were
//  counted, and only as running totals:
//
//    the camera or USB   ASIGetDroppedFrames, cumulative since the camera
//                        opened (so a run is charged its own delta here)
//    by choice           the quality gate shut, or the run paused: skipped
//                        on purpose, never a loss
//    our buffer          the write buffer was full
//    nowhere reported    a hole in the frame timestamps that none of the
//                        above explains
//
//  The fourth is found from the timestamps the writer sees: an interval
//  over 1.5x the run's median is a gap, and it implies round(gap/median)-1
//  frames missing. Every missing frame then has a home:
//
//  2026-12-12: those timestamps are taken on arrival (QPC, Timestamp.h),
//  not at the sensor, so a pause on our side (Windows, a disk flush, a
//  USB batch) makes one long interval followed by a burst of short ones
//  as the queued frames come in. Nothing was lost: the clock caught up.
//  So a long interval is first given kCatchUpWindow intervals to catch
//  up; when the late frames' total comes back within half a median of
//  the frames counted, the gap is CAUGHT UP and implies none missing.
//  It still counts as a gap (the log says how many caught up). Seen on
//  2026-12-11, Saturn at 215 fps: 10 gaps, 11 "unexplained", in a run
//  whose frames over its span matched the gapless runs either side.
//
//    implied missing = SDK drops + skipped + buffer drops + unexplained
//
//  so "unexplained" is what the first three cannot account for, floored
//  at 0. A run whose median interval is within 15% of its exposure was
//  limited by the exposure; otherwise by transfer (USB, the camera's read
//  out, or our side). Deep-sky runs (phase 149.3) are exposure-limited by
//  nature, and there only the drops and gaps matter, not the rate.
//
//  Per run and per camera (the caller keys it by CameraInfo.name, rule 1
//  of phase 149). Pure: tests/drop_ledger.cpp.
// ============================================================

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace raduk::core {

struct DropReport {
    uint64_t framesWritten   = 0;
    uint64_t droppedSdk      = 0;   // this run's share of the SDK's count
    uint64_t droppedBuffer   = 0;
    uint64_t skippedByChoice = 0;   // gate shut or paused
    uint64_t gaps            = 0;   // intervals over 1.5x the median
    uint64_t caughtUp        = 0;   // gaps the next intervals made up: late, not lost
    uint64_t impliedMissing  = 0;   // frames those gaps imply
    uint64_t unexplained     = 0;   // implied missing nobody else accounts for
    double   medianIntervalMs = 0.0;
    double   effectiveFps     = 0.0;   // frames written over the run's span
    double   nominalFps       = 0.0;   // 1000 / median interval
    bool     exposureLimited  = false;
    bool     haveTiming       = false; // at least 3 frames
};

class DropLedger {
public:
    static constexpr double kGapFactor = 1.5;
    static constexpr size_t kCatchUpWindow = 64;   // intervals a late arrival has to catch up
    static constexpr size_t kMaxIntervals = 2000000;   // ~11 h at 50 fps

    void Begin(int sdkDropsNow) {
        m_sdkAtStart = sdkDropsNow;
        m_frames = 0;
        m_lastUs = 0;
        m_firstUs = 0;
        m_intervals.clear();
    }

    // Each frame the writer kept, with its capture timestamp in us.
    void OnWritten(uint64_t timestampUs) {
        if (m_frames == 0) m_firstUs = timestampUs;
        else if (timestampUs > m_lastUs && m_intervals.size() < kMaxIntervals)
            m_intervals.push_back((uint32_t)(std::min<uint64_t>)(timestampUs - m_lastUs, 0xFFFFFFFFu));
        m_lastUs = timestampUs;
        ++m_frames;
    }

    DropReport Finish(int sdkDropsNow, uint64_t bufferDrops, uint64_t skipped,
                      double exposureMs) const {
        DropReport r;
        r.framesWritten   = m_frames;
        r.droppedSdk      = sdkDropsNow > m_sdkAtStart ? (uint64_t)(sdkDropsNow - m_sdkAtStart) : 0;
        r.droppedBuffer   = bufferDrops;
        r.skippedByChoice = skipped;
        if (m_intervals.size() >= 2) {
            std::vector<uint32_t> s(m_intervals);
            std::nth_element(s.begin(), s.begin() + (std::ptrdiff_t)(s.size() / 2), s.end());
            const double med = s[s.size() / 2];
            if (med > 0) {
                r.haveTiming = true;
                r.medianIntervalMs = med / 1000.0;
                r.nominalFps = 1e6 / med;
                const size_t n = m_intervals.size();
                for (size_t i = 0; i < n; ++i) {
                    const uint32_t d = m_intervals[i];
                    if (d > kGapFactor * med) {
                        ++r.gaps;
                        if (CaughtUp(i, med)) { ++r.caughtUp; continue; }
                        const double k = std::floor((double)d / med + 0.5) - 1.0;
                        if (k > 0) r.impliedMissing += (uint64_t)k;
                    }
                }
                const double spanS = (double)(m_lastUs - m_firstUs) / 1e6;
                if (spanS > 0) r.effectiveFps = (double)(m_frames - 1) / spanS;
                r.exposureLimited = exposureMs > 0 &&
                    std::fabs(r.medianIntervalMs - exposureMs) <= 0.15 * exposureMs;
            }
        }
        const uint64_t known = r.droppedSdk + r.skippedByChoice + r.droppedBuffer;
        r.unexplained = r.impliedMissing > known ? r.impliedMissing - known : 0;
        return r;
    }

    uint64_t Frames() const { return m_frames; }

private:
    // The long interval at i and the ones after it: does their total come
    // back within half a median of one median per interval before another
    // long interval or the window's end, and is it the queued frames' burst
    // (intervals under 3/4 of the median) that made the time up? Then the
    // frames were late, not lost. Ordinary jitter around the median cannot
    // pass for a burst, so a real hole followed by jitter stays a hole.
    static constexpr double kBurstFactor = 0.75;
    bool CaughtUp(size_t i, double med) const {
        const double late = (double)m_intervals[i] - med;
        double excess = late, burst = 0.0;
        const size_t end = (std::min)(m_intervals.size(), i + 1 + kCatchUpWindow);
        for (size_t j = i + 1; j < end; ++j) {
            const double d = (double)m_intervals[j];
            if (d > kGapFactor * med) return false;   // another gap first: judge that one alone
            excess += d - med;
            if (d < kBurstFactor * med) burst += med - d;
            if (excess < 0.5 * med && burst >= late - 0.5 * med) return true;
        }
        return false;
    }

    int      m_sdkAtStart = 0;
    uint64_t m_frames = 0, m_lastUs = 0, m_firstUs = 0;
    std::vector<uint32_t> m_intervals;
};

// One log line. camera: CameraInfo.name, so each camera keeps its own figures.
inline std::string DropLine(const DropReport& r, const std::string& camera) {
    char b[400];
    if (r.haveTiming) {
        snprintf(b, sizeof(b),
                 "%s: %llu frames at %.1f fps (nominal %.1f, median %.2f ms, %s-limited); "
                 "dropped: camera/USB %llu, our buffer %llu; skipped by choice %llu; "
                 "timestamp gaps %llu (%llu caught up) implying %llu missing, %llu unexplained",
                 camera.empty() ? "camera" : camera.c_str(),
                 (unsigned long long)r.framesWritten, r.effectiveFps, r.nominalFps, r.medianIntervalMs,
                 r.exposureLimited ? "exposure" : "transfer",
                 (unsigned long long)r.droppedSdk, (unsigned long long)r.droppedBuffer,
                 (unsigned long long)r.skippedByChoice, (unsigned long long)r.gaps,
                 (unsigned long long)r.caughtUp, (unsigned long long)r.impliedMissing, (unsigned long long)r.unexplained);
    } else {
        snprintf(b, sizeof(b),
                 "%s: %llu frames (too few to time); dropped: camera/USB %llu, our buffer %llu; "
                 "skipped by choice %llu",
                 camera.empty() ? "camera" : camera.c_str(),
                 (unsigned long long)r.framesWritten, (unsigned long long)r.droppedSdk,
                 (unsigned long long)r.droppedBuffer, (unsigned long long)r.skippedByChoice);
    }
    return b;
}

}  // namespace raduk::core
