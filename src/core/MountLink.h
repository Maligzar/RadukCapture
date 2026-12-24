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

// Phase 219.2 (roadmap Track 0 row 4, "the mount gets no
// automatic reconnect"). MountLinkWatch sees a link come back only if the
// same serial handle answers again: a cable that was loose, a hand control
// that rebooted. A USB serial adapter that dropped off the bus and came
// back is a new device, and the old handle never answers again, so the link
// stayed lost until the app was told to disconnect and connect.
//
// MountReopenSchedule says when the driver should close its port and open
// it again while the link is lost: the first try a short while after the
// loss (the cable may simply be back), then further apart, never more than
// a minute apart, for as long as the link stays lost. A reopen only gives
// the poll a fresh port to read: the move lock is NOT lifted by it (only a
// person's STOP does that, as before), so a reopen can never move the mount.
//
// UNVERIFIED(item 177): checked over a fake port (tests/mount_reopen.cpp);
// not yet with the real adapter pulled and put back.
class MountReopenSchedule {
public:
    long long firstAfterMs = 8000;    // after the link is called lost
    long long capMs        = 60000;   // the longest gap between tries

    // Called on every poll. True when a reopen should be tried now.
    bool Due(bool lost, long long nowMs) {
        if (!lost) { m_tries = 0; m_nextMs = -1; return false; }
        if (m_nextMs < 0) { m_nextMs = nowMs + firstAfterMs; return false; }
        if (nowMs < m_nextMs) return false;
        ++m_tries;
        long long gap = firstAfterMs;
        for (int i = 0; i < m_tries && gap < capMs; ++i) gap *= 2;
        m_nextMs = nowMs + (gap < capMs ? gap : capMs);
        return true;
    }
    // Tries since the link was lost (0 once it is back).
    int Tries() const { return m_tries; }

private:
    int       m_tries  = 0;
    long long m_nextMs = -1;
};

} // namespace raduk::core
