#pragma once
// ============================================================
// CacheGuard.h -- phase 210.0: stop a recording before its RAM cache
// overflows
//
// The owner, 2026-12-20: "Need a safety feature when the recording memory
// cache hits 95% it stops recording and flushes", and "It should be
// adjustable under preferences".
//
// The recording cache is the write buffer (WriteBuffer.h): the RAM between
// the capture thread and the writer thread. When the disk cannot keep up it
// fills, and once it is full every further frame is dropped while the run
// goes on (phase 157.0d). That is a run with holes in it. Now, when the
// buffer reaches the threshold, the run stops taking frames, the writer
// drains every frame already in RAM to the file (the FLUSHING line shows
// it), the file closes whole, and the bar says why.
//
// The check runs on the capture thread right after each frame is pushed:
// one subtraction and one multiply, no lock, nothing that can block. It
// only raises CaptureManager's stop flag; the render loop stops the run
// (RecordingController), as it does for a full disk.
//
// Kept in rig.ini [Rig] CacheStopPct, set from Settings (PREFS on the
// rail) in 5% steps from 50 to 100. 100 stops only when the buffer is
// completely full, which still loses no frame: the flag is raised by the
// push that fills the last slot. 0 (tests only, never from rig.ini) turns
// the guard off and brings back the old drop-and-carry-on behaviour.
//
// Pure: no Windows, so tests/cache_guard.cpp checks every rule.
// ============================================================

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cwchar>
#include <string>

namespace raduk::core {

constexpr int kCacheStopDefaultPct = 95;
constexpr int kCacheStopMinPct     = 50;
constexpr int kCacheStopMaxPct     = 100;
constexpr int kCacheStopStepPct    = 5;

// A value from rig.ini or a hand edit, into the range Settings offers.
// Anything that is not a number is the default; nothing from the file can
// turn the guard off.
inline int ClampCacheStopPct(int pct) {
    if (pct < kCacheStopMinPct) return kCacheStopMinPct;
    if (pct > kCacheStopMaxPct) return kCacheStopMaxPct;
    return pct;
}
inline int ParseCacheStopPct(const std::string& s) {
    if (s.empty()) return kCacheStopDefaultPct;
    char* end = nullptr;
    const long v = std::strtol(s.c_str(), &end, 10);
    if (!end || end == s.c_str()) return kCacheStopDefaultPct;
    return ClampCacheStopPct((int)v);
}

// Settings' minus and plus: one step, held in range. A value off the
// 5% grid (a hand edit, 97) moves to the next grid line in that direction.
inline int StepCacheStopPct(int pct, int dir) {
    pct = ClampCacheStopPct(pct);
    if (dir > 0) pct = (pct / kCacheStopStepPct + 1) * kCacheStopStepPct;
    else if (dir < 0) pct = ((pct + kCacheStopStepPct - 1) / kCacheStopStepPct - 1) * kCacheStopStepPct;
    return ClampCacheStopPct(pct);
}

// True when `pending` of `slots` is at or past `pct` percent. pct <= 0 is
// off. Integer arithmetic, so 95% of 40 slots is 38, not 37.99.
inline bool CacheAtStop(uint64_t pending, int slots, int pct) {
    if (pct <= 0 || slots <= 0) return false;
    return pending * 100u >= (uint64_t)pct * (uint64_t)slots;
}

// The fill, whole percent, for the log and the bar.
inline int CacheFillPct(uint64_t pending, int slots) {
    if (slots <= 0) return 0;
    const uint64_t p = pending * 100u / (uint64_t)slots;
    return p > 100u ? 100 : (int)p;
}

// What the log says when the guard trips (CaptureManager's [CAPTURE] line).
inline std::string CacheStopLogLine(uint64_t pending, int slots, int pct, double slotBytes) {
    char b[240];
    std::snprintf(b, sizeof(b),
                  "Recording cache %d%% full (%llu of %d frames, %.0f MB in RAM), at the %d%% "
                  "safety stop: stopping the run and writing every frame in RAM to disk",
                  CacheFillPct(pending, slots), (unsigned long long)pending, slots,
                  (double)pending * slotBytes / 1048576.0, pct);
    return b;
}

// What the notification bar says.
inline std::string CacheStopNotice(int pct) {
    char b[200];
    std::snprintf(b, sizeof(b),
                  "Recording stopped: the recording memory cache reached %d%% because the disk "
                  "could not keep up. Every frame in memory is being written to disk", pct);
    return b;
}

// How long until the safety stop, from the rate the buffer is filling: the
// panel's RAM line (ControlPanel) shows it while a run records. The rate is
// smoothed over about 10 s (the frames in less the frames written, both of
// which come and go in bursts), and nothing is shown until 2 s of samples
// or while the buffer holds steady or drains: then the disk is keeping up
// and there is no time to give. Fed twice a second from the readout.
// Seconds, or -1 when there is none.
class CacheFillWatch {
public:
    void Reset() { m_have = false; m_rate = 0.0; m_spanSec = 0.0; }
    double Update(double nowSec, uint64_t pending, int slots, int pct) {
        if (pct <= 0 || slots <= 0) { Reset(); return -1.0; }
        if (!m_have || nowSec <= m_t) {
            if (!m_have) { m_have = true; m_rate = 0.0; m_spanSec = 0.0; }
            m_t = nowSec; m_pending = pending;
            return -1.0;
        }
        const double dt = nowSec - m_t;
        const double r  = ((double)pending - (double)m_pending) / dt;   // slots a second
        const double a  = dt / (kSmoothSec + dt);
        m_rate = m_spanSec == 0.0 ? r : m_rate + a * (r - m_rate);
        m_spanSec += dt;
        m_t = nowSec; m_pending = pending;
        if (m_spanSec < kMinSpanSec || m_rate <= 0.0) return -1.0;
        const double stopAt = (double)pct * (double)slots / 100.0;
        const double left = (stopAt - (double)pending) / m_rate;
        return left > 0.0 ? left : 0.0;
    }
private:
    static constexpr double kSmoothSec  = 10.0;
    static constexpr double kMinSpanSec = 2.0;
    bool     m_have = false;
    double   m_t = 0.0, m_rate = 0.0, m_spanSec = 0.0;
    uint64_t m_pending = 0;
};

// The RAM line's addition: "  stop at 95% in ~3:42", or nothing.
inline std::wstring CacheStopEta(int pct, double leftSec) {
    if (leftSec < 0.0) return std::wstring();
    const int s = (int)(leftSec + 0.5);
    wchar_t b[64];
    std::swprintf(b, 64, L"  stop at %d%% in ~%d:%02d", pct, s / 60, s % 60);
    return b;
}

// Settings' label for the value.
inline std::wstring CacheStopLabel(int pct) {
    return L"Stop at " + std::to_wstring(ClampCacheStopPct(pct)) + L"% full";
}

} // namespace raduk::core
