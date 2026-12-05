#pragma once
// ============================================================
// RetroRing.h -- phase 186.0: the last minutes, kept in RAM
//
// The moments that matter in planetary imaging are rarely announced: a
// second of steady air, a flash on Jupiter, the ISS crossing the frame. By
// the time anyone presses RECORD they are over. SharpCap's seeing modes
// keep the best frames as they come; nothing keeps the moment itself.
//
// This keeps every frame of the last N seconds in a fixed pool of RAM,
// overwriting the oldest, so a key press or an event can commit what
// already happened -- time-contiguous, with each frame's own timestamp, so
// WinJUPOS derotation and drop accounting work on it exactly as on a
// recording.
//
// The pool is allocated once (no allocation per frame, no fragmentation
// over a night) and sized from a RAM budget, not a frame count, because
// the frame size changes with the ROI and the bit depth:
//   capacity = min(seconds x fps, budget / frame bytes)
//
// Thread model: Push() from the capture thread; Commit() from anywhere
// copies the selected frames out under the lock, oldest first, so the
// writer can drain them at disk speed while capture carries on. Push never
// waits on the disk.
//
// Pure: tests/retro_ring.cpp. 186.1 wires it to the capture thread and the
// SER writer; 186.2 adds the triggers.
// ============================================================

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <vector>

namespace raduk::core {

struct RetroSizing {
    size_t frames = 0;         // slots
    double seconds = 0.0;      // what that holds at the given rate
    bool   ramLimited = false; // the budget, not the asked-for seconds, set it
};

// How many frames to keep: the seconds asked for at this rate, unless the
// RAM budget runs out first.
inline RetroSizing SizeRetroRing(double seconds, double fps, size_t frameBytes, uint64_t ramBudgetBytes) {
    RetroSizing s;
    if (!(seconds > 0.0) || !(fps > 0.0) || frameBytes == 0) return s;
    const double want = std::ceil(seconds * fps);
    const double fit = std::floor((double)ramBudgetBytes / (double)frameBytes);
    s.ramLimited = fit < want;
    s.frames = (size_t)(std::max)(0.0, (std::min)(want, fit));
    s.seconds = s.frames / fps;
    return s;
}

struct RetroFrame {
    std::vector<uint8_t> data;
    double timestamp = 0.0;    // seconds, the capture thread's own clock
    uint64_t sequence = 0;     // monotonically increasing per Push
};

class RetroRing {
public:
    // Allocate the pool. Returns false (and holds nothing) when it cannot.
    bool Configure(size_t frames, size_t frameBytes) {
        std::lock_guard<std::mutex> lk(m_mx);
        m_pool.clear(); m_stamps.clear(); m_seq.clear();
        m_frames = m_frameBytes = 0; m_head = m_count = 0;
        if (frames == 0 || frameBytes == 0) return false;
        try {
            m_pool.assign(frames * frameBytes, 0);
            m_stamps.assign(frames, 0.0);
            m_seq.assign(frames, 0);
        } catch (...) {
            m_pool.clear(); m_stamps.clear(); m_seq.clear();
            return false;
        }
        m_frames = frames; m_frameBytes = frameBytes;
        return true;
    }

    // From the capture thread. A frame of another size (the ROI changed
    // under a configured ring) is not kept, and clears the ring: frames of
    // two sizes can never go into one SER.
    bool Push(const uint8_t* frame, size_t bytes, double timestamp) {
        std::lock_guard<std::mutex> lk(m_mx);
        if (!m_frames) return false;
        if (bytes != m_frameBytes) { m_count = 0; m_head = 0; ++m_sizeResets; return false; }
        std::memcpy(&m_pool[m_head * m_frameBytes], frame, bytes);
        m_stamps[m_head] = timestamp;
        m_seq[m_head] = ++m_nextSeq;
        m_head = (m_head + 1) % m_frames;
        if (m_count < m_frames) ++m_count;
        return true;
    }

    // Copy out the frames whose timestamps fall in the last `seconds`
    // before `now` (all of them for seconds <= 0), oldest first.
    std::vector<RetroFrame> Commit(double now, double seconds) const {
        std::lock_guard<std::mutex> lk(m_mx);
        std::vector<RetroFrame> out;
        if (!m_count) return out;
        const size_t first = (m_head + m_frames - m_count) % m_frames;
        out.reserve(m_count);
        for (size_t i = 0; i < m_count; ++i) {
            const size_t slot = (first + i) % m_frames;
            if (seconds > 0.0 && m_stamps[slot] < now - seconds) continue;
            RetroFrame f;
            f.data.assign(m_pool.begin() + slot * m_frameBytes, m_pool.begin() + (slot + 1) * m_frameBytes);
            f.timestamp = m_stamps[slot];
            f.sequence = m_seq[slot];
            out.push_back(std::move(f));
        }
        return out;
    }

    size_t Count() const { std::lock_guard<std::mutex> lk(m_mx); return m_count; }
    size_t Capacity() const { std::lock_guard<std::mutex> lk(m_mx); return m_frames; }
    size_t FrameBytes() const { std::lock_guard<std::mutex> lk(m_mx); return m_frameBytes; }
    uint64_t SizeResets() const { std::lock_guard<std::mutex> lk(m_mx); return m_sizeResets; }
    // Seconds the ring holds right now: newest stamp minus oldest.
    double SpanSeconds() const {
        std::lock_guard<std::mutex> lk(m_mx);
        if (m_count < 2) return 0.0;
        const size_t first = (m_head + m_frames - m_count) % m_frames;
        const size_t last = (m_head + m_frames - 1) % m_frames;
        return m_stamps[last] - m_stamps[first];
    }

private:
    mutable std::mutex   m_mx;
    std::vector<uint8_t> m_pool;
    std::vector<double>  m_stamps;
    std::vector<uint64_t> m_seq;
    size_t m_frames = 0, m_frameBytes = 0, m_head = 0, m_count = 0;
    uint64_t m_nextSeq = 0, m_sizeResets = 0;
};

} // namespace raduk::core
