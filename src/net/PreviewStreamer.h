#pragma once
// ============================================================
// PreviewStreamer.h -- B3
//
// JPEG-encodes the dashboard preview and hands it to the WebSocket
// server, on a thread of its own.
//
// The render loop calls SubmitRaw() with the newest raw frame, which
// costs it one copy, and returns at once. Decimating (PreviewFrame.h),
// encoding and sending all happen on this thread: since the sharper
// feed (2026-12-12) the decimation reads the whole frame, 10-15 ms on
// a desktop core, which the render loop should not spend. Submit()
// still takes a finished PreviewImage, for tests. The thread keeps
// only the LATEST picture: if encoding or sending falls behind, older
// pictures are replaced, never queued. Nothing here touches the
// capture thread or the recording path, and nothing on the render loop
// waits for it -- so a slow browser costs preview frames, which nobody
// records, and never camera frames.
// ============================================================

#include "PreviewFrame.h"

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

namespace raduk::net {

// BGR24 in, a complete JPEG file out. Empty on any failure. Quality is
// WIC's 0..1 scale. Exposed so tests/preview_frame.cpp can round-trip
// it. Initialises COM on the calling thread if it is not already.
// 0.9 since the sharper feed: planet detail survives it, and a real
// frame is still tens of KB.
std::vector<uint8_t> EncodeJpeg(const PreviewImage& img, float quality = 0.9f);

class PreviewStreamer {
public:
    using Sink = std::function<void(const std::vector<uint8_t>& jpeg)>;

    PreviewStreamer() = default;
    ~PreviewStreamer() { Stop(); }
    PreviewStreamer(const PreviewStreamer&) = delete;
    PreviewStreamer& operator=(const PreviewStreamer&) = delete;

    void Start(Sink sink);
    void Stop();

    // Replaces whatever is waiting. Never blocks for longer than a swap.
    void Submit(PreviewImage&& img);

    // Copies one raw frame (8 bits a pixel, or RAW16) and replaces
    // whatever is waiting; the thread decimates it. Costs the caller the
    // copy and a swap, nothing more. Refuses, copying nothing, a frame
    // DecimateFrame could not use.
    bool SubmitRaw(const uint8_t* data, int w, int h, int bitDepth, bool bayer);

    // Counters for the session summary and the test.
    uint64_t Encoded()  const { return m_encoded.load(); }
    uint64_t Replaced() const { return m_replaced.load(); }
    // Last JPEG size, for the log: the figure that decides bandwidth.
    size_t   LastBytes() const { return m_lastBytes.load(); }

private:
    void Run();

    Sink                    m_sink;
    std::thread             m_thread;
    std::mutex              m_mutex;
    std::condition_variable m_cv;
    PreviewImage            m_pending;
    // A raw frame waiting to be decimated, when m_pendingIsRaw.
    std::vector<uint8_t>    m_raw;
    int                     m_rawW = 0, m_rawH = 0, m_rawDepth = 8;
    bool                    m_rawBayer = false;
    bool                    m_pendingIsRaw = false;
    bool                    m_have = false;
    bool                    m_stop = false;
    std::atomic<uint64_t>   m_encoded{0};
    std::atomic<uint64_t>   m_replaced{0};
    std::atomic<size_t>     m_lastBytes{0};
};

} // namespace raduk::net
