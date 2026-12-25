#pragma once
// ============================================================
//  ReadyRecheck.h -- phase 199.4: READY's "Re-check now" asks the hand
//  control, and says what it answered
//
//  The owner, 2026-12-25: "whenever I have tried to use the recheck button
//  it never works. It would be helpful if an indicator was shown while
//  rechecking - pulsing green like the pulsing red we do for autofocus".
//
//  What it did: the button repainted the list from what the app already
//  held, at once and with nothing to show it had run, so a press looked
//  like nothing. Worse, the dialog holds the UI thread in its own message
//  loop, and the mount's watchdog is fed from the main loop: left open
//  for 8 seconds it stopped the mount and locked moves until STOP. The
//  dialog now keeps the heartbeat going (it is the app, alive, waiting on
//  the person), and a press runs this:
//
//    Start   note how many alignment answers the hand control has given.
//    Step    Running until a new answer arrives, then Aligned or NotAligned
//            from that answer itself (not the app's filtered state, which
//            believes a loss only after three answers); NoAnswer after
//            kTimeoutMs; NoMount when none is connected. A backend with no
//            answers to count (-1) gives its IsAligned at once.
//    Words   the dialog's end line, and the log's.
//
//  While Running the dialog pulses green, breathing as autofocus's red
//  glow does (core/BusyGlow.h, the same period and floor).
//
//  Pure: tests/ready_recheck.cpp.
// ============================================================

#include <cstdio>
#include <string>

namespace raduk::core::recheck {

struct Probe {
    bool      connected = false;
    bool      aligned = false;        // IMount::IsAligned, the app's view
    long long answers = -1;           // IMount::AlignmentAnswers; -1: none to count
    bool      lastAnswerAligned = false;
};

enum class State { Idle, Running, Aligned, NotAligned, NoAnswer, NoMount };

class Run {
public:
    static constexpr long long kTimeoutMs = 5000;   // ten polls of the hand control

    void Start(long long nowMs, const Probe& p) {
        m_startMs = nowMs;
        m_answers0 = p.answers;
        m_counted = p.answers >= 0;
        m_state = State::Running;
        Step(nowMs, p);
    }
    State Step(long long nowMs, const Probe& p) {
        if (m_state != State::Running) return m_state;
        m_elapsedMs = nowMs - m_startMs;
        if (!p.connected) return m_state = State::NoMount;
        if (!m_counted || p.answers < 0) return m_state = p.aligned ? State::Aligned : State::NotAligned;
        if (p.answers > m_answers0) return m_state = p.lastAnswerAligned ? State::Aligned : State::NotAligned;
        if (m_elapsedMs >= kTimeoutMs) return m_state = State::NoAnswer;
        return m_state;
    }
    State state() const { return m_state; }
    bool Running() const { return m_state == State::Running; }
    bool Counted() const { return m_counted; }
    long long ElapsedMs() const { return m_elapsedMs; }

private:
    State m_state = State::Idle;
    long long m_startMs = 0, m_elapsedMs = 0, m_answers0 = -1;
    bool m_counted = false;
};

// The end line: the dialog shows it under the list, the log takes it whole.
inline std::string Words(const Run& r) {
    char b[64];
    std::snprintf(b, sizeof(b), "%.1f s", (double)r.ElapsedMs() / 1000.0);
    const std::string took = b;
    switch (r.state()) {
        case State::Idle:    return "";
        case State::Running: return "Re-checking: asking the hand control whether it is aligned...";
        case State::Aligned:
            return r.Counted() ? "Alignment re-checked: ALIGNED (the hand control answered in " + took + ")."
                               : "Alignment re-checked: ALIGNED (as the mount driver reports it).";
        case State::NotAligned:
            return std::string(r.Counted() ? "Alignment re-checked: NOT aligned (the hand control answered in " + took + "). "
                                           : "Alignment re-checked: NOT aligned (as the mount driver reports it). ") +
                   "Run Align > Quick Align on the hand control; the Alignment row turns green when it finishes.";
        case State::NoAnswer:
            return "Alignment re-check: the hand control did not answer in 5 s (busy in a menu, or its cable). "
                   "Its last answer stands; press Re-check now again in a moment.";
        case State::NoMount: return "Alignment re-check: no mount connected.";
    }
    return "";
}

}  // namespace raduk::core::recheck
