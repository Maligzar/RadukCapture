#pragma once
// ============================================================
//  ReportOutbox.h -- a REPORT that could not be sent is kept and sent again
//
//  The owner, 2026-12-23: on 2026-12-21 he pressed REPORT several times
//  (autofocus, LOCATE, tracking) and none reached GitHub. A send that
//  fails must not be lost: it is retried, and the screen says so.
//
//  Each report folder (reports\<stamp>) carries one marker file while it is
//  owed to GitHub:
//    send.pending  written the moment SEND is pressed, before anything else;
//                  "attempts=N", "next_utc=<unix s>", "last=<why it failed>"
//  When the hand-off pushes it, send.pending becomes send.done (the same
//  lines and "sent_utc="), so the folder says what happened, and nothing is
//  deleted. A folder with neither marker is an older report: it is left as
//  it was, never re-sent.
//
//  Pure, and tested in tests/report_outbox.cpp.
// ============================================================

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace raduk::core::report {

inline constexpr const char* kPendingFile = "send.pending";
inline constexpr const char* kDoneFile    = "send.done";

struct Pending {
    int         attempts = 0;     // hand-offs tried and failed so far
    int64_t     nextUtc  = 0;     // unix seconds; not tried again before this
    std::string last;             // the last failure, one line
};

// Wait after the n-th failure: 1, 2, 5, 10, then every 15 minutes. A
// network that is down at the scope comes back; a send never gives up.
inline int RetryDelaySec(int attempts) {
    static const int kSteps[] = {60, 120, 300, 600};
    if (attempts <= 0) return 0;
    if (attempts <= 4) return kSteps[attempts - 1];
    return 900;
}

inline std::string OneLine(std::string s) {
    for (char& c : s) if (c == '\r' || c == '\n') c = ' ';
    if (s.size() > 300) s.resize(300);
    return s;
}

inline std::string FormatPending(const Pending& p) {
    char b[64];
    std::string out;
    snprintf(b, sizeof b, "attempts=%d\n", p.attempts);        out += b;
    snprintf(b, sizeof b, "next_utc=%lld\n", (long long)p.nextUtc); out += b;
    out += "last=" + OneLine(p.last) + "\n";
    return out;
}

inline Pending ParsePending(const std::string& text) {
    Pending p;
    size_t at = 0;
    while (at < text.size()) {
        size_t e = text.find('\n', at);
        if (e == std::string::npos) e = text.size();
        std::string line = text.substr(at, e - at);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const size_t eq = line.find('=');
        if (eq != std::string::npos) {
            const std::string k = line.substr(0, eq), v = line.substr(eq + 1);
            if (k == "attempts")      p.attempts = std::max(0, atoi(v.c_str()));
            else if (k == "next_utc") p.nextUtc  = std::max<int64_t>(0, (int64_t)_atoi64(v.c_str()));
            else if (k == "last")     p.last     = v;
        }
        at = e + 1;
    }
    return p;
}

// The marker after one more failed hand-off at `nowUtc`.
inline Pending AfterFailure(Pending p, int64_t nowUtc, const std::string& why) {
    p.attempts += 1;
    p.nextUtc = nowUtc + RetryDelaySec(p.attempts);
    p.last = OneLine(why);
    return p;
}

inline bool Due(const Pending& p, int64_t nowUtc) { return nowUtc >= p.nextUtc; }

// What the REPORT button says while reports wait: the rail is 64 px wide.
inline const wchar_t* WaitingLabel(int waiting) { return waiting > 0 ? L"UNSENT" : L"REPORT"; }

}  // namespace raduk::core::report
