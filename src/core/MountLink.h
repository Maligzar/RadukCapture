#pragma once
// ============================================================
// MountLink.h -- is the mount still answering, and may it move?
//
// Debt S5 (2026-12-13). The NexStar driver only ever learned that the
// serial link was gone when the app disconnected it: a hand control
// that stopped answering (a cable pulled, the hand control rebooted, a
// USB adapter that dropped off the bus) left m_connected true and the
// last position cached as current, and a jog or a GoTo was still
// accepted and queued. A move already running when the link died ran
// on, and the watchdog's emergency stop, once the app recovered, let
// motion straight back in.
//
// Two small pieces, both pure so the bench can check them:
//
//   MountLinkWatch  counts the position poll's failures and the age of
//                   the last good reply, and says once when the link is
//                   lost and once when it comes back.
//
//   MoveLock        a latched "do not move" with its reason. Set when the
//                   link is lost or the watchdog fires; NOT lifted by the
//                   link coming back. Only a person lifts it (the app's
//                   STOP, which halts every automatic mover first), and
//                   only while the mount answers again. Stops are never
//                   refused: the lock is on moves, not on stopping.
//
// Thread-safe: the poll thread, the watchdog thread, the motion sender
// and the UI thread all touch these.
// ============================================================

#include <cstdio>
#include <mutex>
#include <string>

namespace raduk::core {

class MountLinkWatch {
public:
    // Position reads in a row with no reply before the link is called
    // lost. The poll runs every 4 s, so this is about 12 s of silence:
    // one dropped reply is noise (the hand control is busy), three in a
    // row is a cable or a hand control that is gone.
    static constexpr int       kFailLimit = 3;
    // No good reply of ANY kind for this long is lost too, whatever the
    // poll says. Checked from the watchdog thread, so a poll that is
    // itself stuck cannot hide it. Longer than three poll cycles with
    // their read timeouts, so it never fires before the count does.
    static constexpr long long kSilentMs  = 20000;

    enum class Edge { None, Lost, Restored };

    // The link is good as of now (a fresh connect).
    void Reset(long long nowMs) {
        std::lock_guard<std::mutex> lk(m_mutex);
        m_lastGoodMs = nowMs;
        m_fails = 0;
        m_lost = false;
        m_why.clear();
    }

    // Any reply that came back whole, from any command.
    Edge Good(long long nowMs) {
        std::lock_guard<std::mutex> lk(m_mutex);
        m_lastGoodMs = nowMs;
        m_fails = 0;
        if (!m_lost) return Edge::None;
        m_lost = false;
        m_why.clear();
        return Edge::Restored;
    }

    // The poll's position read got no reply, or one that was not a
    // position (phase 157.0: a garbled reply counts the same).
    Edge PollFailed(long long nowMs) {
        std::lock_guard<std::mutex> lk(m_mutex);
        (void)nowMs;
        if (++m_fails < kFailLimit || m_lost) return Edge::None;
        m_lost = true;
        char b[96];
        std::snprintf(b, sizeof(b), "no usable answer to %d position reads in a row", m_fails);
        m_why = b;
        return Edge::Lost;
    }

    // The clock alone: nothing good for kSilentMs.
    Edge Tick(long long nowMs) {
        std::lock_guard<std::mutex> lk(m_mutex);
        if (m_lost || m_lastGoodMs == 0) return Edge::None;
        const long long silent = nowMs - m_lastGoodMs;
        if (silent <= kSilentMs) return Edge::None;
        m_lost = true;
        char b[96];
        std::snprintf(b, sizeof(b), "no answer of any kind for %lld s", silent / 1000);
        m_why = b;
        return Edge::Lost;
    }

    bool Lost() const { std::lock_guard<std::mutex> lk(m_mutex); return m_lost; }
    std::string Why() const { std::lock_guard<std::mutex> lk(m_mutex); return m_why; }
    long long LastGoodMs() const { std::lock_guard<std::mutex> lk(m_mutex); return m_lastGoodMs; }
    int Failures() const { std::lock_guard<std::mutex> lk(m_mutex); return m_fails; }

private:
    mutable std::mutex m_mutex;
    long long   m_lastGoodMs = 0;
    int         m_fails = 0;
    bool        m_lost = false;
    std::string m_why;
};

class MoveLock {
public:
    // True when this call set it (the first reason is kept: it is the
    // cause, and later ones are consequences of it).
    bool Latch(const std::string& why) {
        std::lock_guard<std::mutex> lk(m_mutex);
        if (m_locked) return false;
        m_locked = true;
        m_why = why;
        return true;
    }
    bool Locked() const { std::lock_guard<std::mutex> lk(m_mutex); return m_locked; }
    std::string Why() const { std::lock_guard<std::mutex> lk(m_mutex); return m_locked ? m_why : std::string(); }
    // True when it was locked.
    bool Clear() {
        std::lock_guard<std::mutex> lk(m_mutex);
        const bool was = m_locked;
        m_locked = false;
        m_why.clear();
        return was;
    }

private:
    mutable std::mutex m_mutex;
    bool        m_locked = false;
    std::string m_why;
};

} // namespace raduk::core
