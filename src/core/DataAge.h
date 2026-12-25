#pragma once
// ============================================================
//  DataAge.h -- phase 223.0: how old is what was fetched?
//
//  Backlog 1.6 (151.1, PRD FD-6). Phase 151.0 made the app keep what it
//  has cached and say "offline" in place of a fetch error. What it did
//  not say is how old that cache is: the moon events, the mutual events,
//  the satellite elements, the near-Earth objects, the launch schedule,
//  the Roadster's table, the aircraft and the weather were shown without
//  their age, so a screen offline for a week looked the same as one
//  fetched a minute ago.
//
//  Every screen that shows fetched data words its age here, the same way:
//
//    AgeWords(sec)      "under a minute", "12 min", "5.2 h", "3 days"
//    AgeLine(d, now, offline)
//                       "moon events 5.2 h old"
//                       "moon events 3 days old; offline, so not refreshed"
//                       "moon events not fetched yet (offline)"
//    AgeSummary(list)   the lines joined with " · ", for the log
//    AgeStrip(list)     one short line for a map's strip:
//                       "Fetched, offline: elements 45 days · NEOs none"
//
//  A cache older than its own refresh period plus a margin (staleHours)
//  is "stale": the screen draws it amber. Offline, nothing is refreshed,
//  so the age only grows; the words say so rather than leaving the reader
//  to wonder why.
//
//  Pure C++: no Windows, no clock of its own (the caller passes the time),
//  so tests/data_age.cpp reaches every line.
// ============================================================

#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <string>
#include <system_error>
#include <vector>

namespace raduk::core {

// A Julian date as Unix seconds (the desks keep JDs).
inline int64_t UnixFromJd(double jd) {
    if (jd <= 0.0) return 0;
    return (int64_t)std::llround((jd - 2440587.5) * 86400.0);
}

// When a file was last written, as Unix seconds; 0 when it is not there.
// A cache file's own time is when it was fetched: the desks write it
// only after a good reply.
inline int64_t FileFetchedUnix(const std::string& path) {
    namespace fs = std::filesystem;
    std::error_code ec;
    const auto ft = fs::last_write_time(fs::path(path), ec);
    if (ec) return 0;
    const auto sys = std::chrono::system_clock::now() +
                     std::chrono::duration_cast<std::chrono::system_clock::duration>(
                         ft - fs::file_time_type::clock::now());
    return (int64_t)std::chrono::duration_cast<std::chrono::seconds>(sys.time_since_epoch()).count();
}

// An age in words, short enough for a status strip.
inline std::string AgeWords(int64_t sec) {
    char b[48];
    if (sec < 60) return "under a minute";
    if (sec < 120 * 60) { std::snprintf(b, sizeof(b), "%lld min", (long long)(sec / 60)); return b; }
    const double h = sec / 3600.0;
    if (h < 48.0) { std::snprintf(b, sizeof(b), "%.1f h", h); return b; }
    std::snprintf(b, sizeof(b), "%lld days", (long long)std::llround(h / 24.0));
    return b;
}

struct DataAge {
    std::string what;            // "moon events", "satellite elements"
    int64_t     fetchedUnix = 0; // 0: nothing fetched yet
    double      staleHours = 0;  // older than this is stale; 0: never stale
};

inline bool AgeKnown(const DataAge& d) { return d.fetchedUnix > 0; }

inline int64_t AgeSec(const DataAge& d, int64_t nowUnix) {
    if (!AgeKnown(d)) return -1;
    return nowUnix > d.fetchedUnix ? nowUnix - d.fetchedUnix : 0;   // a clock set back reads as just now
}

// Missing, or older than its stale limit.
inline bool AgeStale(const DataAge& d, int64_t nowUnix) {
    if (!AgeKnown(d)) return true;
    return d.staleHours > 0 && AgeSec(d, nowUnix) > (int64_t)(d.staleHours * 3600.0);
}

inline std::string AgeLine(const DataAge& d, int64_t nowUnix, bool offline) {
    if (!AgeKnown(d)) return d.what + (offline ? " not fetched yet (offline)" : " not fetched yet");
    std::string s = d.what + " " + AgeWords(AgeSec(d, nowUnix)) + " old";
    if (offline && AgeStale(d, nowUnix)) s += "; offline, so not refreshed";
    return s;
}

inline std::string AgeSummary(const std::vector<DataAge>& list, int64_t nowUnix, bool offline) {
    std::string s;
    for (const auto& d : list) {
        if (!s.empty()) s += " \xC2\xB7 ";   // a middle dot, UTF-8
        s += AgeLine(d, nowUnix, offline);
    }
    return s;
}

// The short form, for a strip with room for one line. `shortWhat` names
// each layer in a word or two; the same order as `list`.
inline std::string AgeStrip(const std::vector<DataAge>& list, const std::vector<std::string>& shortWhat,
                            int64_t nowUnix, bool offline) {
    std::string s = offline ? "Fetched, offline: " : "Fetched: ";
    for (size_t i = 0; i < list.size(); ++i) {
        if (i) s += " \xC2\xB7 ";
        s += i < shortWhat.size() ? shortWhat[i] : list[i].what;
        s += AgeKnown(list[i]) ? " " + AgeWords(AgeSec(list[i], nowUnix)) : std::string(" none");
    }
    return s;
}

} // namespace raduk::core
