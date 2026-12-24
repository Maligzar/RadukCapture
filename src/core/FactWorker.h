#pragma once
// ============================================================
//  FactWorker.h -- phase 214.0: the object panel's facts, made off the
//  UI thread and off the capture path
//
//  One background thread does the two slow things the fact rotation needs
//  (core/ObjectFacts.h):
//
//    - reading the owner's history with a target out of telemetry.db (a
//      1.2 GB file on another drive; a small indexed read, but not one for
//      the window thread), and
//    - asking the local AI to choose one of a few facts and word it.
//
//  Every answer the AI gives passes GroundedIn before it is used. One that
//  fails, a reply that cannot be read, a model that does not answer, or a
//  request cancelled because a recording started: the fact goes up word
//  for word from the knowledge base instead. So the panel's text is
//  always either the source or a checked rewording of it.
//
//  The capture path never waits on any of this. The caller posts work and
//  polls for results; nothing here blocks the caller. While a recording
//  runs the caller posts no wording at all and cancels one in flight
//  (CancelWording), and the thread is put in background mode by the
//  caller's onStart hook (lower CPU, disk and memory priority than the SER
//  writer). After the model fails to answer, it is not asked again for
//  kBackoff (10 minutes): facts go up verbatim until then.
//
//  No Windows in this file: the transport is a function the caller gives
//  it (core/OllamaTransport.h on the rig, a fake in tests/object_facts.cpp),
//  so the whole of this logic is tested on the bench.
// ============================================================

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "ObjectFacts.h"

namespace raduk::core::objectfacts {

class FactWorker {
public:
    // Blocking: send `body`, fill `reply`. false (with `why`) on any failure.
    // `cancel` is set when a recording starts: check it before sending, and
    // return promptly once the paired CancelFn has been called.
    using Transport = std::function<bool(const std::string& body, std::string& reply, std::string& why,
                                         const std::atomic<bool>& cancel)>;
    using CancelFn  = std::function<void()>;
    using HistoryFn = std::function<std::vector<Fact>(const std::vector<std::string>& names,
                                                      const std::string& target)>;
    using LogFn     = std::function<void(const std::string&)>;

    struct Result {
        uint64_t gen = 0;
        bool history = false;            // true: `facts` holds the history facts
        std::vector<Fact> facts;
        uint32_t factId = 0;             // wording: the fact chosen
        std::string line;                // wording: the line to queue
        bool worded = false;             // the model's wording, checked; false: verbatim
        std::string why;                 // why verbatim, for the log
    };

    static constexpr std::chrono::milliseconds kBackoff{ 10 * 60 * 1000 };

    FactWorker() = default;
    ~FactWorker() { Stop(); }
    FactWorker(const FactWorker&) = delete;
    FactWorker& operator=(const FactWorker&) = delete;

    void Start(Transport t, CancelFn c, HistoryFn h, LogFn log = {},
               std::function<void()> onStart = {}) {
        Stop();
        m_transport = std::move(t);
        m_cancelFn  = std::move(c);
        m_history   = std::move(h);
        m_log       = std::move(log);
        m_stop.store(false);
        m_thread = std::thread([this, onStart] { if (onStart) onStart(); Run(); });
    }

    void Stop() {
        {
            std::lock_guard<std::mutex> lk(m_mu);
            m_stop.store(true);
            m_jobs.clear();
        }
        m_cancel.store(true);
        if (m_cancelFn) m_cancelFn();
        m_cv.notify_all();
        if (m_thread.joinable()) m_thread.join();
        m_cancel.store(false);
    }

    void SetBackoff(std::chrono::milliseconds b) { m_backoffMs.store(b.count()); }

    void PostHistory(uint64_t gen, std::vector<std::string> names, std::string target) {
        Job j;
        j.gen = gen;
        j.history = true;
        j.names = std::move(names);
        j.target = std::move(target);
        Push(std::move(j));
    }

    void PostWording(uint64_t gen, std::string target, std::vector<Fact> cands,
                     std::string model, int threads) {
        if (cands.empty()) return;
        Job j;
        j.gen = gen;
        j.target = std::move(target);
        j.cands = std::move(cands);
        j.model = std::move(model);
        j.threads = threads;
        Push(std::move(j));
    }

    // A recording started: drop any wording not yet sent and abort the one
    // being answered. Each comes back verbatim, so the queue stays filled.
    void CancelWording() {
        std::deque<Job> dropped;
        {
            std::lock_guard<std::mutex> lk(m_mu);
            for (auto it = m_jobs.begin(); it != m_jobs.end();) {
                if (!it->history) { dropped.push_back(std::move(*it)); it = m_jobs.erase(it); }
                else ++it;
            }
            if (m_wordingRunning) {
                m_cancel.store(true);
                if (m_cancelFn) m_cancelFn();
            }
        }
        for (auto& j : dropped) Deliver(Verbatim(j, 0, "cancelled: recording"));
    }

    bool Poll(Result& r) {
        std::lock_guard<std::mutex> lk(m_resMu);
        if (m_results.empty()) return false;
        r = std::move(m_results.front());
        m_results.pop_front();
        return true;
    }

    bool WordingBusy() const {
        std::lock_guard<std::mutex> lk(m_mu);
        if (m_wordingRunning) return true;
        for (const auto& j : m_jobs) if (!j.history) return true;
        return false;
    }

    // Counts for the log and the tests.
    int Worded()   const { return m_nWorded.load(); }
    int Refused()  const { return m_nRefused.load(); }
    int Failed()   const { return m_nFailed.load(); }

private:
    struct Job {
        uint64_t gen = 0;
        bool history = false;
        std::vector<std::string> names;
        std::string target;
        std::vector<Fact> cands;
        std::string model;
        int threads = 0;
    };

    void Push(Job j) {
        {
            std::lock_guard<std::mutex> lk(m_mu);
            if (m_stop.load()) return;
            m_jobs.push_back(std::move(j));
        }
        m_cv.notify_one();
    }

    void Deliver(Result r) {
        std::lock_guard<std::mutex> lk(m_resMu);
        m_results.push_back(std::move(r));
    }

    static Result Verbatim(const Job& j, size_t index, const std::string& why) {
        Result r;
        r.gen = j.gen;
        r.factId = j.cands[index].id;
        r.line = j.cands[index].text;
        r.worded = false;
        r.why = why;
        return r;
    }

    void Log(const std::string& s) { if (m_log) m_log(s); }

    void Run() {
        for (;;) {
            Job j;
            {
                std::unique_lock<std::mutex> lk(m_mu);
                m_cv.wait(lk, [this] { return m_stop.load() || !m_jobs.empty(); });
                if (m_stop.load()) return;
                j = std::move(m_jobs.front());
                m_jobs.pop_front();
                if (!j.history) { m_wordingRunning = true; m_cancel.store(false); }
            }
            if (j.history) {
                Result r;
                r.gen = j.gen;
                r.history = true;
                if (m_history) r.facts = m_history(j.names, j.target);
                Deliver(std::move(r));
                continue;
            }
            Result r = Word(j);
            {
                std::lock_guard<std::mutex> lk(m_mu);
                m_wordingRunning = false;
            }
            Deliver(std::move(r));
        }
    }

    Result Word(const Job& j) {
        const auto now = std::chrono::steady_clock::now();
        if (now < m_downUntil) return Verbatim(j, 0, "the model is not answering; asking again later");
        if (!m_transport) return Verbatim(j, 0, "no model configured");

        std::string reply, why;
        const bool ok = m_transport(RequestBody(j.model, j.threads, j.target, j.cands), reply, why, m_cancel);
        if (m_cancel.load()) return Verbatim(j, 0, "cancelled: recording");
        if (!ok) {
            m_downUntil = std::chrono::steady_clock::now() + std::chrono::milliseconds(m_backoffMs.load());
            ++m_nFailed;
            Log("[FACTS] the model did not answer (" + why + "); facts go up word for word for "
                + std::to_string(m_backoffMs.load() / 60000) + " min");
            return Verbatim(j, 0, "the model did not answer: " + why);
        }
        std::string content;
        if (!ReplyContent(reply, content)) { ++m_nFailed; return Verbatim(j, 0, "unreadable reply"); }
        const Choice c = ParseChoice(content, j.cands.size());
        if (!c.ok) { ++m_nRefused; return Verbatim(j, 0, "the reply named no fact"); }
        const Verdict v = GroundedIn(c.line, j.cands[(size_t)c.index].text, { j.target });
        if (!v.ok) {
            ++m_nRefused;
            Log("[FACTS] a line was refused (" + v.why + "); its source goes up word for word");
            // The model's choice stands; its words do not.
            return Verbatim(j, (size_t)c.index, "refused: " + v.why);
        }
        ++m_nWorded;
        Result r;
        r.gen = j.gen;
        r.factId = j.cands[(size_t)c.index].id;
        r.line = c.line;
        r.worded = true;
        return r;
    }

    Transport m_transport;
    CancelFn  m_cancelFn;
    HistoryFn m_history;
    LogFn     m_log;

    std::thread m_thread;
    mutable std::mutex m_mu;
    std::condition_variable m_cv;
    std::deque<Job> m_jobs;
    bool m_wordingRunning = false;
    std::atomic<bool> m_stop{ false };
    std::atomic<bool> m_cancel{ false };

    std::mutex m_resMu;
    std::deque<Result> m_results;

    std::chrono::steady_clock::time_point m_downUntil{};   // worker thread only
    std::atomic<long long> m_backoffMs{ kBackoff.count() };
    std::atomic<int> m_nWorded{ 0 }, m_nRefused{ 0 }, m_nFailed{ 0 };
};

} // namespace raduk::core::objectfacts
