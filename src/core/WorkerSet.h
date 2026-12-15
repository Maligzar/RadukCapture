#pragma once
// ============================================================
// WorkerSet.h -- debt C4: the window's side jobs, joined at close
//
// RunApp started its short side jobs as detached threads: a wait and a
// message after a GoTo or a framing shot, the guider's resume after a
// jog, recentre pulses, the mount's position poll, a stack replay, the
// focal-length measurement, the problem report's hand-off and the retro
// save. Most held RunApp's locals by reference (the mount pointer, the
// tracker, the window), so one still running when RunApp returned read
// freed memory; and the retro save was given two minutes and then left
// behind, cutting its SER short.
//
// Now each is started here, and Cleanup calls StopAndJoin before any
// device closes: new jobs are refused, a job asleep in SleepFor wakes
// at once, and every job is waited for. A job that waits on something
// outside (a child process) asks Stopping() as it waits, and lets go.
//
// tests/app_headless.cpp, group workers.
// ============================================================

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <list>
#include <memory>
#include <mutex>
#include <thread>
#include <utility>

namespace raduk::core {

class WorkerSet {
public:
    WorkerSet() = default;
    ~WorkerSet() { StopAndJoin(); }
    WorkerSet(const WorkerSet&) = delete;
    WorkerSet& operator=(const WorkerSet&) = delete;

    // Runs fn on a thread of its own. Once stopping, refused: false, and
    // fn is not run.
    template <class F>
    bool Spawn(F&& fn) {
        std::lock_guard<std::mutex> lk(m_mx);
        if (m_stop) return false;
        Reap();
        auto done = std::make_shared<std::atomic<bool>>(false);
        Worker w;
        w.done = done;
        w.thread = std::thread([f = std::forward<F>(fn), done]() mutable {
            struct Mark {
                std::atomic<bool>& d;
                ~Mark() { d.store(true); }
            } mark{*done};
            f();
        });
        m_workers.push_back(std::move(w));
        return true;
    }

    // Sleeps ms, or less when StopAndJoin starts. False when stopping:
    // the job should leave rather than do what it was waiting to do.
    bool SleepFor(int ms) {
        std::unique_lock<std::mutex> lk(m_mx);
        m_cv.wait_for(lk, std::chrono::milliseconds(ms), [this] { return m_stop; });
        return !m_stop;
    }

    bool Stopping() const {
        std::lock_guard<std::mutex> lk(m_mx);
        return m_stop;
    }

    // Jobs started and not yet finished.
    size_t Running() const {
        std::lock_guard<std::mutex> lk(m_mx);
        size_t n = 0;
        for (const auto& w : m_workers) if (!w.done->load()) ++n;
        return n;
    }

    // Refuses new jobs, wakes the sleeping ones, and joins every job.
    // Returns how many were still running when it began. Safe to call
    // again; a job that calls it on itself is let go rather than joined.
    size_t StopAndJoin() {
        std::list<Worker> mine;
        size_t waited = 0;
        {
            std::lock_guard<std::mutex> lk(m_mx);
            m_stop = true;
            mine.swap(m_workers);
            for (const auto& w : mine) if (!w.done->load()) ++waited;
        }
        m_cv.notify_all();
        for (auto& w : mine) {
            if (!w.thread.joinable()) continue;
            if (w.thread.get_id() == std::this_thread::get_id()) w.thread.detach();
            else w.thread.join();
        }
        return waited;
    }

private:
    struct Worker {
        std::thread thread;
        std::shared_ptr<std::atomic<bool>> done;
    };

    // Joins the finished jobs (an instant join), under m_mx.
    void Reap() {
        for (auto it = m_workers.begin(); it != m_workers.end();) {
            if (it->done->load()) {
                if (it->thread.joinable()) it->thread.join();
                it = m_workers.erase(it);
            } else {
                ++it;
            }
        }
    }

    mutable std::mutex m_mx;
    std::condition_variable m_cv;
    bool m_stop = false;
    std::list<Worker> m_workers;
};

} // namespace raduk::core
