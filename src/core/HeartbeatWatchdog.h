#pragma once
// ============================================================
// HeartbeatWatchdog.h — stops a mount when the app stops beating
// (debt S2, 2026-12-15).
//
// The window calls IMount::Heartbeat() every frame. A backend that
// owns one of these feeds it there; a thread looks every 500 ms and,
// once the beats have stopped for longer than the timeout (the app
// froze or deadlocked), calls the fire callback once. It calls again
// only after beats have come back and stopped again. A pause covers
// intentional long work that blocks the window.
//
// NexStarMount has had its own loop since phase 5. This one is for
// the ASCOM path, which had none, and is portable so the bench can
// prove it on Linux (tests/app_headless.cpp, group watchdog).
//
// Thread-safe: Beat, Pause and Resume from any thread; the callback
// runs on the watchdog's own thread, never under its lock.
// ============================================================

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <thread>

namespace raduk::core {

class HeartbeatWatchdog {
public:
    static constexpr int kDefaultTimeoutMs = 8000;   // as NexStarMount
    static constexpr int kCheckMs = 500;

    HeartbeatWatchdog() = default;
    ~HeartbeatWatchdog() { Stop(); }
    HeartbeatWatchdog(const HeartbeatWatchdog&) = delete;
    HeartbeatWatchdog& operator=(const HeartbeatWatchdog&) = delete;

    // onFire gets how long the beats have been missing, in ms.
    void Start(std::function<void(long long staleMs)> onFire,
               int timeoutMs = kDefaultTimeoutMs, int checkMs = kCheckMs) {
        Stop();
        {
            std::lock_guard<std::mutex> lk(m_mx);
            m_stop = false;
        }
        m_onFire = std::move(onFire);
        m_timeoutMs = timeoutMs;
        m_checkMs = checkMs;
        m_fired.store(false);
        m_paused.store(false);
        m_last.store(0);   // not armed until the first beat
        m_thread = std::thread([this] { Loop(); });
    }

    void Stop() {
        {
            std::lock_guard<std::mutex> lk(m_mx);
            m_stop = true;
        }
        m_cv.notify_all();
        if (m_thread.joinable()) m_thread.join();
    }

    void Beat() { m_last.store(NowMs()); }
    void Pause() { m_paused.store(true); }
    void Resume() { Beat(); m_paused.store(false); }
    bool Fired() const { return m_fired.load(); }
    bool Running() const { return m_thread.joinable(); }

    // The rule, apart from the thread, for the bench. last 0 = never beat.
    enum class Verdict { Quiet, Fire, Restored };
    static Verdict Decide(long long lastMs, long long nowMs, int timeoutMs,
                          bool paused, bool fired) {
        if (paused || lastMs == 0) return Verdict::Quiet;
        const bool stale = nowMs - lastMs > timeoutMs;
        if (stale) return fired ? Verdict::Quiet : Verdict::Fire;
        return fired ? Verdict::Restored : Verdict::Quiet;
    }

private:
    static long long NowMs() {
        return std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now().time_since_epoch()).count();
    }

    void Loop() {
        std::unique_lock<std::mutex> lk(m_mx);
        while (!m_stop) {
            m_cv.wait_for(lk, std::chrono::milliseconds(m_checkMs), [this] { return m_stop; });
            if (m_stop) break;
            const long long last = m_last.load(), now = NowMs();
            switch (Decide(last, now, m_timeoutMs, m_paused.load(), m_fired.load())) {
            case Verdict::Fire:
                m_fired.store(true);
                lk.unlock();
                if (m_onFire) m_onFire(now - last);
                lk.lock();
                break;
            case Verdict::Restored:
                m_fired.store(false);
                break;
            case Verdict::Quiet:
                break;
            }
        }
    }

    std::function<void(long long)> m_onFire;
    int m_timeoutMs = kDefaultTimeoutMs;
    int m_checkMs = kCheckMs;
    std::atomic<long long> m_last{0};
    std::atomic<bool> m_paused{false}, m_fired{false};
    std::mutex m_mx;
    std::condition_variable m_cv;
    bool m_stop = false;
    std::thread m_thread;
};

} // namespace raduk::core
