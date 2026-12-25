#pragma once
// ============================================================
//  MountPosFeed.h -- phase 227.0: the mount's position read on its own
//  thread, every reading kept until the window takes it
//
//  The night of 2026-12-19/20: while a 4K Moon recording's cache was
//  flushing, the app read no mount position for about 67 s, twice
//  (22:28 and 22:33:26 to 22:34:15), and a jump of about 2' in that
//  window was never recorded. The read was started from the window's own
//  loop, every fourth pass of a 2 s gate (8 s while capturing), and the
//  recording stops that wait for the flush hold that loop: the drain hook
//  kept the mount's heartbeat going but read nothing.
//
//  Now a thread of its own reads the hand control's alt/az and the motor
//  counts every kReadMs, recording or not, flushing or not. Each reading
//  goes into Feed with the time it was taken; the window drains the feed
//  when it next runs, and HOME's count and the move log take every
//  reading at its own time, so a window that stalled for a minute loses
//  nothing. GapWatch names a stretch with no reading (a busy hand control,
//  a cable) in the log, with whether a recording was running or flushing.
//
//  Pure, no Windows: tests/mount_pos_feed.cpp.
// ============================================================

#include <cstdio>
#include <deque>
#include <mutex>
#include <string>
#include <vector>

namespace raduk::core::mountpos {

constexpr int kReadMs = 2000;   // one round of reads: the 2 s the window's poll meant to keep

struct Sample {
    double tS = 0.0;                       // steady clock, seconds
    bool   zOk = false;                    // hand control's alt/az
    double zAlt = 0.0, zAz = 0.0;
    bool   eOk = false;                    // motor counts
    double eAz = 0.0, eAlt = 0.0;
};

// Readings waiting for the window. Bounded: kMax rounds is 17 minutes at
// kReadMs, far past any flush; past that the oldest go and are counted.
class Feed {
public:
    static constexpr size_t kMax = 512;

    void Push(const Sample& s) {
        std::lock_guard<std::mutex> lk(m_mx);
        if (m_q.size() >= kMax) { m_q.pop_front(); ++m_dropped; }
        m_q.push_back(s);
        m_latest = s; m_have = true; ++m_seq;
    }
    std::vector<Sample> Drain() {
        std::lock_guard<std::mutex> lk(m_mx);
        std::vector<Sample> out(m_q.begin(), m_q.end());
        m_q.clear();
        return out;
    }
    bool Latest(Sample& s) const {
        std::lock_guard<std::mutex> lk(m_mx);
        if (m_have) s = m_latest;
        return m_have;
    }
    unsigned Seq() const { std::lock_guard<std::mutex> lk(m_mx); return m_seq; }
    size_t Waiting() const { std::lock_guard<std::mutex> lk(m_mx); return m_q.size(); }
    unsigned long long Dropped() const { std::lock_guard<std::mutex> lk(m_mx); return m_dropped; }

private:
    mutable std::mutex m_mx;
    std::deque<Sample> m_q;
    Sample m_latest;
    bool m_have = false;
    unsigned m_seq = 0;
    unsigned long long m_dropped = 0;
};

// A stretch with no position read. Ok() with each good reading's time
// returns the gap that just ended (0 if none longer than gapS).
class GapWatch {
public:
    explicit GapWatch(double gapS = 5.0) : m_gapS(gapS) {}
    double Ok(double tS) {
        double g = 0.0;
        if (m_lastS >= 0.0 && tS - m_lastS > m_gapS) g = tS - m_lastS;
        m_lastS = tS;
        if (g > m_worst) m_worst = g;
        if (g > 0.0) ++m_count;
        return g;
    }
    double Worst() const { return m_worst; }
    int Count() const { return m_count; }
private:
    double m_gapS, m_lastS = -1.0, m_worst = 0.0;
    int m_count = 0;
};

// The log's line for a gap: how long, and what the camera was doing.
inline std::string GapLine(double gapS, bool recording, unsigned long long flushPending) {
    char b[240];
    const char* during = flushPending > 0 ? " while a recording was flushing"
                       : recording ? " while recording" : "";
    std::snprintf(b, sizeof b,
                  "[MOUNT] no position read from the mount for %.1f s%s (the reads run on their own thread; "
                  "the hand control or its cable did not answer)", gapS, during);
    return b;
}

}  // namespace raduk::core::mountpos
