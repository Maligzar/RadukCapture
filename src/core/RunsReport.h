#pragma once
// ============================================================
// RunsReport.h -- a problem report that carries a whole RUNS night
// (2026-12-06)
//
// The owner, 2026-12-06: "I want to run this and get Report to provide
// quality feedback from 10 or more runs ... we are keeping tons of data."
// The report of 04:11 that night held the log's last 4000 lines: three and
// a half minutes, 39% of them [MOUNT-IO], so nine of the ten runs it was
// about were not in it.
//
// Three things for the report folder, all from the session log:
//   SequenceLog  -- every line about the runs, focus, recording and the
//                   lock, and every warning or failure from anywhere, for
//                   the whole session (sequence.txt).
//   RunsQuality  -- one row per run and what stands out (runs_quality.md).
//   LogTailWithout -- the tail without the high-volume tags, so the same
//                   4000 lines cover more of the night (log_tail.txt).
//
// Pure: text in, text out; tests/runs_report.cpp. Site lines are removed
// with ProblemReport.h's rule.
// ============================================================

#include "core/ProblemReport.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace raduk::core::report {

// Each line of `log`, without its '\r'.
inline std::vector<std::string> SplitLines(const std::string& log) {
    std::vector<std::string> v;
    size_t i = 0;
    while (i < log.size()) {
        size_t e = log.find('\n', i);
        if (e == std::string::npos) e = log.size();
        std::string l = log.substr(i, e - i);
        if (!l.empty() && l.back() == '\r') l.pop_back();
        v.push_back(std::move(l));
        i = e + 1;
    }
    return v;
}

inline bool HasTag(const std::string& line, const char* tag) { return line.find(tag) != std::string::npos; }

// The tags that make the log long and say little after the fact: every
// mount command and its reply, several times a second.
inline bool NoiseLine(const std::string& line) { return HasTag(line, "[MOUNT-IO]"); }

// The last maxLines lines that are not noise, with the site lines removed.
// `dropped` counts the noise lines left out of that stretch.
inline std::string LogTailWithout(const std::string& log, size_t maxLines, int* removed = nullptr,
                                  int* dropped = nullptr) {
    const auto lines = SplitLines(log);
    std::vector<size_t> keep;
    int drop = 0;
    for (size_t k = lines.size(); k-- > 0 && keep.size() < maxLines;) {
        if (NoiseLine(lines[k])) { ++drop; continue; }
        keep.push_back(k);
    }
    std::string out;
    int n = 0;
    for (size_t j = keep.size(); j-- > 0;) {
        std::string line = lines[keep[j]];
        if (SiteLine(line)) { line = "(a line naming the site, removed from the report)"; ++n; }
        out += line + "\n";
    }
    if (removed) *removed = n;
    if (dropped) *dropped = drop;
    return out;
}

// A line about the runs, focus, recording or the lock.
// 2026-12-19: REFINE's and the keeper's own lines too. On 2026-12-17 both
// AUTO FOCUS presses were refused and the report held only the refusal:
// the probes' scores, peaks and the fit were in the full log on the
// imaging PC, so why REFINE saw no peak could not be read from REPORT.
inline bool SequenceLine(const std::string& line) {
    if (NoiseLine(line)) return false;
    for (const char* t : {"[AUTORUN]", "[RUNS]", "[AF]", "[REC]", "[CAPTURE]", "[CaptureManager]", "[DEROT]",
                          "[FOCUS]", "[EAFFocuser]", "[SEEING]", "[GUIDE]", "[ALIGN]", "[REPORT]",
                          "[REFINE]", "[KEEP]", "[FOCUSHIST]"})
        if (HasTag(line, t)) return true;
    const std::string l = Lower(line);
    for (const char* w : {"error", "fail", "warn", "refused", "abandon", "lost", "timeout", "timed out"})
        if (l.find(w) != std::string::npos) return true;
    return false;
}

// The session's sequence lines, the last maxLines of them.
inline std::string SequenceLog(const std::string& log, size_t maxLines = 60000, size_t* kept = nullptr) {
    const auto lines = SplitLines(log);
    std::vector<size_t> keep;
    for (size_t k = 0; k < lines.size(); ++k)
        if (SequenceLine(lines[k])) keep.push_back(k);
    const size_t from = keep.size() > maxLines ? keep.size() - maxLines : 0;
    std::string out;
    for (size_t j = from; j < keep.size(); ++j) {
        const std::string& l = lines[keep[j]];
        out += (SiteLine(l) ? std::string("(a line naming the site, removed from the report)") : l) + "\n";
    }
    if (kept) *kept = keep.size() - from;
    return out;
}

// "HH:MM:SS.mmm ..." -> seconds of the day; -1 when the line has no time.
inline double LineTime(const std::string& l) {
    if (l.size() < 8 || l[2] != ':' || l[5] != ':') return -1.0;
    for (int i : {0, 1, 3, 4, 6, 7}) if (l[(size_t)i] < '0' || l[(size_t)i] > '9') return -1.0;
    double s = std::atoi(l.substr(0, 2).c_str()) * 3600.0 + std::atoi(l.substr(3, 2).c_str()) * 60.0 +
               std::atoi(l.substr(6, 2).c_str());
    if (l.size() >= 12 && l[8] == '.') s += std::atoi(l.substr(9, 3).c_str()) / 1000.0;
    return s;
}

inline std::string Clock(double s) {
    if (s < 0) return "?";
    const int t = (int)s % 86400;
    char b[16]; std::snprintf(b, sizeof b, "%02d:%02d:%02d", t / 3600, (t / 60) % 60, t % 60);
    return b;
}

// The number after `key` in `l`, or NaN.
inline double NumberAfter(const std::string& l, const std::string& key) {
    const size_t p = l.find(key);
    if (p == std::string::npos) return std::nan("");
    const char* s = l.c_str() + p + key.size();
    while (*s == ' ' || *s == '=' || *s == ':') ++s;
    char* end = nullptr;
    const double v = std::strtod(s, &end);
    return end == s ? std::nan("") : v;
}

inline double Percentile(std::vector<double> v, double q) {
    if (v.empty()) return std::nan("");
    std::sort(v.begin(), v.end());
    const double i = q * (double)(v.size() - 1);
    const size_t a = (size_t)i, b = (std::min)(a + 1, v.size() - 1);
    return v[a] + (i - (double)a) * (v[b] - v[a]);
}

struct RunRow {
    int    seq = 0, n = 0;
    double start = -1, stop = -1, secs = -1, mbps = -1;
    long   frames = -1, drops = -1;
    double gapBefore = -1;
    std::string focus;        // "+20" from the baseline line, or ""
    std::string sharp;        // "96%" of the baseline's sharpness, or ""
    std::string before;       // what the trim or a wait did before it
    std::vector<double> guide, seeing;
    int    notLocked = 0;
};

struct RunsNight {
    std::vector<RunRow> runs;
    std::vector<std::string> starts, ends;   // the sequences' start and end lines
    std::vector<std::string> trims;          // every trim result, in order
    std::vector<int> trimMoves;              // its move in steps, 0 for stayed
};

inline RunsNight ParseRuns(const std::string& log) {
    RunsNight night;
    const auto lines = SplitLines(log);
    double dayOffset = 0, lastT = -1;
    int seq = 0;
    RunRow* cur = nullptr;
    std::string pending;
    auto add = [&](const std::string& s) { if (!pending.empty()) pending += "; "; pending += s; };
    auto after = [](const std::string& l, const char* tag) {
        const size_t p = l.find(tag);
        return p == std::string::npos ? l : l.substr(p + std::string(tag).size() + 1);
    };
    for (const std::string& l : lines) {
        double t = LineTime(l);
        if (t >= 0) {
            if (lastT >= 0 && t + dayOffset < lastT - 12 * 3600) dayOffset += 86400;   // past midnight
            t += dayOffset; lastT = t;
        }
        if (NoiseLine(l)) continue;
        if (HasTag(l, "[AUTORUN] start:")) {
            ++seq; cur = nullptr; pending.clear();
            night.starts.push_back(Clock(t) + " " + after(l, "[AUTORUN]"));
            continue;
        }
        if (HasTag(l, "[AUTORUN] end:")) { night.ends.push_back(Clock(t) + " " + after(l, "[AUTORUN]")); cur = nullptr; continue; }
        if (HasTag(l, "[AUTORUN] run ") && !HasTag(l, " waits ")) {
            const int n = (int)NumberAfter(l, "[AUTORUN] run ");
            if (n > 0) {
                RunRow r; r.seq = (std::max)(seq, 1); r.n = n; r.start = t;
                r.before = pending; pending.clear();
                for (auto it = night.runs.rbegin(); it != night.runs.rend(); ++it)
                    if (it->seq == r.seq) { if (it->stop >= 0) r.gapBefore = t - it->stop; break; }
                night.runs.push_back(r);
                cur = &night.runs.back();
                continue;
            }
        }
        if (HasTag(l, " waits for ") || (HasTag(l, "[AUTORUN] seeing") && HasTag(l, "waiting"))) {
            add(after(l, "[AUTORUN]")); continue;
        }
        if (HasTag(l, "trim:") || HasTag(l, "[RUNS] refocus:")) {
            const size_t p = l.find("trim:");
            const std::string what = p != std::string::npos ? l.substr(p) : after(l, "[RUNS]");
            add(what);
            if (p != std::string::npos) {
                night.trims.push_back(Clock(t) + " " + what);
                int mv = 0;
                const size_t m = what.find("moved ");
                if (m != std::string::npos) mv = std::atoi(what.c_str() + m + 6);
                night.trimMoves.push_back(mv);
            }
            continue;
        }
        if (!cur) continue;
        if (HasTag(l, "against the baseline:")) {
            const double f = NumberAfter(l, " focus ");
            if (!std::isnan(f)) { char b[16]; std::snprintf(b, sizeof b, "%+d", (int)f); cur->focus = b; }
            const double s = NumberAfter(l, " sharpness ");
            if (!std::isnan(s)) { char b[16]; std::snprintf(b, sizeof b, "%.0f%%", s); cur->sharp = b; }
            continue;
        }
        if (HasTag(l, "This disk wrote") && cur->stop < 0) { cur->mbps = NumberAfter(l, "This disk wrote"); continue; }
        if (HasTag(l, "Recording stopped:") && cur->stop < 0) {
            cur->stop = t;
            const double fr = NumberAfter(l, "Recording stopped:");
            if (!std::isnan(fr)) cur->frames = (long)fr;
            const size_t d = l.find(" drops");
            if (d != std::string::npos) {
                size_t b = l.rfind(' ', d - 1);
                while (b != std::string::npos && b > 0 && l[b - 1] == ' ') --b;
                const size_t s = l.find_last_not_of(' ', d - 1);
                const size_t w = l.rfind(' ', s);
                cur->drops = std::atol(l.substr(w + 1, s - w).c_str());
            }
            const size_t sp = l.rfind("MB");
            if (sp != std::string::npos) cur->secs = std::strtod(l.c_str() + sp + 2, nullptr);
            continue;
        }
        const bool recording = cur->stop < 0;
        if (recording && HasTag(l, "[GUIDE]")) {
            const double e = NumberAfter(l, "LOCKED err");
            if (!std::isnan(e)) cur->guide.push_back(e); else ++cur->notLocked;
            continue;
        }
        if (recording && HasTag(l, "[SEEING]")) {
            const double s = NumberAfter(l, "seeing about");
            if (!std::isnan(s)) cur->seeing.push_back(s);
        }
    }
    return night;
}

inline std::string Num(double v, int dp) {
    if (v < 0 || std::isnan(v)) return "";
    char b[32]; std::snprintf(b, sizeof b, "%.*f", dp, v); return b;
}

// The markdown summary: a table of runs, then what stands out.
inline std::string RunsQuality(const std::string& log) {
    const RunsNight night = ParseRuns(log);
    std::string o = "# RUNS quality\n\n";
    if (night.runs.empty()) {
        o += "No `[AUTORUN] run` lines in this session's log: no runs to judge.\n";
        return o;
    }
    int seq = 0;
    long frames = 0, drops = 0;
    std::vector<int> dropRuns;
    std::vector<std::string> slowGaps, lockNotes;
    double worstP90 = -1; int worstRun = 0, worstSeq = 0;
    for (const auto& r : night.runs) {
        if (r.seq != seq) {
            seq = r.seq;
            o += "\n## Sequence " + std::to_string(seq);
            if ((size_t)(seq - 1) < night.starts.size()) o += ": " + night.starts[(size_t)seq - 1];
            o += "\n\n| run | start | length s | frames | drops | disk MB/s | gap before s | lock err median / p90 \" | not locked | seeing \" | focus vs baseline | sharpness vs baseline | before it |\n";
            o += "|---|---|---|---|---|---|---|---|---|---|---|---|---|\n";
        }
        const double gm = Percentile(r.guide, 0.5), g9 = Percentile(r.guide, 0.9);
        o += "| " + std::to_string(r.n) + " | " + Clock(r.start) + " | " + Num(r.secs, 1) + " | " +
             (r.frames >= 0 ? std::to_string(r.frames) : "") + " | " + (r.drops >= 0 ? std::to_string(r.drops) : "") +
             " | " + Num(r.mbps, 0) + " | " + Num(r.gapBefore, 0) + " | " +
             (r.guide.empty() ? std::string() : Num(gm, 1) + " / " + Num(g9, 1)) + " | " +
             (r.notLocked ? std::to_string(r.notLocked) : "") + " | " + Num(Percentile(r.seeing, 0.5), 2) + " | " +
             r.focus + " | " + r.sharp + " | " + r.before + " |\n";
        if (r.frames > 0) frames += r.frames;
        if (r.drops > 0) { drops += r.drops; dropRuns.push_back(r.n); }
        if (r.gapBefore > 30.0)
            slowGaps.push_back("run " + std::to_string(r.n) + " started " + Num(r.gapBefore, 0) + " s after the last" +
                               (r.before.empty() ? std::string(" (no wait named in the log)") : " (" + r.before + ")"));
        if (!std::isnan(g9) && g9 > worstP90) { worstP90 = g9; worstRun = r.n; worstSeq = r.seq; }
        if (r.notLocked) lockNotes.push_back("run " + std::to_string(r.n) + ": " + std::to_string(r.notLocked) +
                                             " guide line(s) not LOCKED while recording");
    }

    o += "\n## What stands out\n\n";
    o += "- " + std::to_string(night.runs.size()) + " run(s) in " + std::to_string((std::max)(seq, 1)) +
         " sequence(s), " + std::to_string(frames) + " frames, " + std::to_string(drops) + " dropped" +
         (dropRuns.empty() ? std::string(".") : std::string(": runs with drops listed in the table.")) + "\n";
    if (slowGaps.empty()) o += "- Every run started within 30 s of the one before.\n";
    for (const auto& s : slowGaps) o += "- Slow start: " + s + ".\n";
    if (worstP90 >= 0) {
        char b[160];
        std::snprintf(b, sizeof b, "- Lock: the worst run was %d (sequence %d), 90%% of its guide errors under %.1f\".\n",
                      worstRun, worstSeq, worstP90);
        o += b;
    } else {
        o += "- Lock: no `[GUIDE] LOCKED` lines during the runs.\n";
    }
    for (const auto& s : lockNotes) o += "- " + s + ".\n";
    if (night.trims.empty()) {
        o += "- Focus: no trims in the log (AutorunRefocusEvery=0, or none fell due).\n";
    } else {
        int moved = 0, sum = 0, flips = 0;
        for (size_t i = 0; i < night.trimMoves.size(); ++i) {
            const int m = night.trimMoves[i];
            if (m) { ++moved; sum += m; }
            if (i && m && night.trimMoves[i - 1] && (m > 0) != (night.trimMoves[i - 1] > 0)) ++flips;
        }
        char b[220];
        std::snprintf(b, sizeof b, "- Focus: %zu trim(s), %d moved, %+d steps in all%s.\n", night.trims.size(), moved, sum,
                      flips ? "" : "; no back-and-forth");
        o += b;
        if (flips) {
            std::snprintf(b, sizeof b, "- **Focus went back and forth %d time(s)** (+ then -, or - then +): the trim may be "
                                      "following noise, not the focus.\n", flips);
            o += b;
        }
        if (moved * 2 > (int)night.trims.size() && night.trims.size() >= 4)
            o += "- **Most trims moved.** On a steady night most should stay; worth a look.\n";
    }
    for (const auto& e : night.ends) o += "- End: " + e + "\n";
    if (!night.trims.empty()) {
        o += "\n## Trims\n\n";
        for (const auto& t : night.trims) o += "- " + t + "\n";
    }
    return o;
}

// An autorun ranking file of this night: "autorun_YYYYMMDD_HHMMSS.txt"
// dated `night` (the evening) or the morning after.
inline bool NightRankingFile(const std::string& name, const std::string& night, const std::string& morning) {
    if (name.size() < 12 || name.rfind("autorun_", 0) != 0) return false;
    if (name.size() < 4 || name.substr(name.size() - 4) != ".txt") return false;
    const std::string d = name.substr(8, 8);
    return (!night.empty() && d == night) || (!morning.empty() && d == morning);
}

}  // namespace raduk::core::report
