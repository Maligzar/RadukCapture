#pragma once
// ============================================================
//  SerDeleteView -- phase 203.6: the delete screen
//
//  The owner's request (2026-12-13): delete SERs "while knowing that the
//  data has been preserved". The screen lists, for this PC only, the SERs
//  core/SerDeleteGuard.h clears (the same list as `ser_record.py
//  --safe-to-delete`), and deletes them only on his confirmation:
//    1. LIST: what is cleared, by drive, and what is held and why.
//    2. DELETE... shows the confirmation: how many, how many GB, where
//       they go. Only CONFIRM deletes. CANCEL goes back.
//    3. A drive with no Recycle Bin (a USB stick, a share) is never in that
//       delete. Its SERs have their own button and their own confirmation,
//       which says plainly that they are deleted for good.
//    4. Each SER is read again from the database and the disk at the
//       moment it is deleted (DeleteCleared), so one that changed or was
//       tagged since the list was drawn is held, and the result says why.
//  The confirmation names exactly the SERs it will delete: the list is a
//  snapshot taken when DELETE... was pressed, and a refresh clears it.
//
//  Pure: the database, the disk and the delete come in as functions, so
//  tests/ser_delete_view.cpp runs every step on Linux. The work runs on a
//  thread of its own; the window reads View() at its readout rate.
// ============================================================

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "LinesView.h"
#include "../core/SerDeleteGuard.h"

namespace raduk::app {

namespace tel = raduk::core::telemetry;

struct SerDeleteRow {
    std::string runFile, path;
    long long sizeBytes = 0;
    std::vector<std::string> why;      // empty: cleared
    tel::Bin bin = tel::Bin::Unknown;
};

struct SerDeleteState {
    enum class Step { Idle, Reading, Listed, Confirm, ConfirmPermanent, Deleting, Done, Error };
    Step step = Step::Idle;
    std::string error;
    std::vector<SerDeleteRow> rows;
    std::vector<std::string> pending;  // the run files a confirmation names
    int doneCount = 0, total = 0;
    long long doneBytes = 0;
    bool donePermanent = false;
    std::vector<std::pair<std::string, std::string>> held;   // run file, why, from the delete itself
};

inline std::string Gb(long long bytes) {
    char b[32];
    snprintf(b, sizeof(b), "%.1f GB", bytes / 1e9);
    return b;
}

inline std::string DriveOf(const std::string& path) {
    if (path.size() >= 2 && path[1] == ':') return path.substr(0, 2) + "\\";
    if (path.rfind("\\\\", 0) == 0) return "network share";
    return "other";
}

inline std::string BinWords(tel::Bin b) {
    return b == tel::Bin::On ? "to the Recycle Bin" : b == tel::Bin::Off ? "no Recycle Bin" : "Recycle Bin not known";
}

inline long long BytesOf(const SerDeleteState& s, const std::vector<std::string>& runs) {
    long long n = 0;
    for (const auto& r : s.rows)
        for (const auto& p : runs) if (p == r.runFile) n += r.sizeBytes;
    return n;
}

// Cleared SERs that a CONFIRM (bin) or a CONFIRM_PERMANENT (no bin) would delete.
inline std::vector<std::string> ClearedRuns(const SerDeleteState& s, bool toBin) {
    std::vector<std::string> out;
    for (const auto& r : s.rows)
        if (r.why.empty() && ((r.bin == tel::Bin::On) == toBin)) out.push_back(r.runFile);
    return out;
}

inline LinesView BuildSerDeleteView(const SerDeleteState& s, size_t maxFiles = 12) {
    using T = ViewLine::Tone;
    using Step = SerDeleteState::Step;
    LinesView v;
    auto line = [&](const std::string& t, ViewLine::Tone tone = ViewLine::Tone::Normal, bool heading = false) { v.lines.push_back({t, tone, heading}); };
    auto button = [&](const char* id, const std::string& label, bool on, ViewLine::Tone tone = ViewLine::Tone::Accent) {
        v.buttons.push_back({id, label, on, tone});
    };

    if (s.step == Step::Idle || s.step == Step::Reading) {
        v.headline = "Delete SERs";
        line(s.step == Step::Reading ? "Reading the telemetry database..." : "Press REFRESH to read which SERs may go.", T::Dim);
        button("REFRESH", "REFRESH", s.step == Step::Idle);
        return v;
    }
    if (s.step == Step::Error) {
        v.headline = "Delete SERs: could not read the database";
        line(s.error, T::Bad);
        line("Nothing was deleted.", T::Dim);
        button("REFRESH", "REFRESH", true);
        return v;
    }
    if (s.step == Step::Confirm || s.step == Step::ConfirmPermanent) {
        const bool perm = s.step == Step::ConfirmPermanent;
        const long long bytes = BytesOf(s, s.pending);
        v.headline = std::string(perm ? "Delete for good " : "Delete ") + std::to_string(s.pending.size()) + " SER" +
                     (s.pending.size() == 1 ? "" : "s") + ", " + Gb(bytes) + "?";
        if (perm) {
            line("These are on a drive with no Recycle Bin (or one Windows will not name). They are deleted for good: "
                 "there is no undo.", T::Bad);
        } else {
            line("They go to the Recycle Bin, so you can restore them until it is emptied.", T::Good);
        }
        line("Each one keeps its record, its stack, its best-frames clip and, if golden, its archive copy. "
             "Each is checked again just before it goes.", T::Dim);
        size_t shown = 0;
        for (const auto& r : s.rows) {
            bool named = false;
            for (const auto& p : s.pending) if (p == r.runFile) { named = true; break; }
            if (!named) continue;
            if (shown++ == maxFiles) { line("... and " + std::to_string(s.pending.size() - maxFiles) + " more", T::Dim); break; }
            line(Gb(r.sizeBytes) + "  " + r.path);
        }
        button("CONFIRM", perm ? "YES, DELETE FOR GOOD" : "YES, DELETE", true, perm ? T::Bad : T::Warn);
        button("CANCEL", "CANCEL", true, T::Normal);
        return v;
    }
    if (s.step == Step::Deleting) {
        v.headline = "Deleting " + std::to_string(s.doneCount + (int)s.held.size()) + " of " + std::to_string(s.total) + "...";
        line("Each SER is checked again before it goes.", T::Dim);
        return v;
    }

    // Listed, or Done (the list read again after the delete).
    if (s.step == Step::Done) {
        v.headline = "Deleted " + std::to_string(s.doneCount) + " SER" + (s.doneCount == 1 ? "" : "s") + ", " +
                     Gb(s.doneBytes) + (s.donePermanent ? " for good" : ", to the Recycle Bin");
        if (!s.held.empty()) {
            line(std::to_string(s.held.size()) + " held at the last moment:", T::Warn, true);
            for (const auto& h : s.held) line(h.first + ": " + h.second, T::Warn);
        }
    }
    const auto bin = ClearedRuns(s, true), nobin = ClearedRuns(s, false);
    const long long binBytes = BytesOf(s, bin), nobinBytes = BytesOf(s, nobin);
    if (s.step == Step::Listed)
        v.headline = "Safe to delete: " + std::to_string(bin.size() + nobin.size()) + " SER" +
                     (bin.size() + nobin.size() == 1 ? "" : "s") + ", " + Gb(binBytes + nobinBytes);
    if (bin.empty() && nobin.empty()) {
        line("No SER on this PC is cleared to delete yet.", T::Dim);
    } else {
        std::map<std::string, std::pair<int, long long>> drives;
        std::map<std::string, tel::Bin> driveBin;
        for (const auto& r : s.rows)
            if (r.why.empty()) {
                auto& d = drives[DriveOf(r.path)];
                d.first++; d.second += r.sizeBytes;
                driveBin[DriveOf(r.path)] = r.bin;
            }
        line("Cleared", T::Good, true);
        for (const auto& d : drives)
            line(d.first + "  " + std::to_string(d.second.first) + " SER" + (d.second.first == 1 ? "" : "s") + ", " +
                 Gb(d.second.second) + ", " + BinWords(driveBin[d.first]),
                 driveBin[d.first] == tel::Bin::On ? T::Normal : T::Warn);
    }
    // Held, by reason (the tool's own grouping: frame scores and golden
    // candidates by their first part).
    std::map<std::string, int> reasons;
    int heldN = 0;
    long long heldBytes = 0;
    for (const auto& r : s.rows) {
        if (r.why.empty()) continue;
        heldN++; heldBytes += r.sizeBytes;
        for (const auto& w : r.why) {
            const bool grouped = w.rfind("frame scores", 0) == 0 || w.rfind("golden candidate", 0) == 0;
            reasons[grouped ? w.substr(0, w.find(':')) : w]++;
        }
    }
    if (heldN) {
        line("Held back: " + std::to_string(heldN) + " SER" + (heldN == 1 ? "" : "s") + ", " + Gb(heldBytes), T::Accent, true);
        std::vector<std::pair<int, std::string>> byCount;
        for (const auto& r : reasons) byCount.push_back({r.second, r.first});
        std::stable_sort(byCount.begin(), byCount.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
        for (const auto& r : byCount) line(std::to_string(r.first) + "  " + r.second, T::Dim);
    }
    if (s.step == Step::Done && v.headline.empty()) v.headline = "Delete SERs";
    button("REFRESH", "REFRESH", true, T::Normal);
    button("DELETE", bin.empty() ? "DELETE..." : "DELETE " + std::to_string(bin.size()) + " (" + Gb(binBytes) + ")...",
           !bin.empty(), T::Warn);
    if (!nobin.empty())
        button("PERMANENT", "DELETE " + std::to_string(nobin.size()) + " FOR GOOD...", true, T::Bad);
    return v;
}

// The screen's state and its work. Every function the work needs comes in
// from the app (or a test): the database query, the disk probe, where a
// delete would go, the delete, and the record of it.
class SerDeleteController {
public:
    struct Io {
        std::function<bool(tel::Query&, std::string&)> open;   // a read-only query on telemetry.db
        std::string machine;
        tel::Probe probe;
        std::function<tel::Bin(const std::string&)> bin;
        std::function<bool(const std::string&, bool, std::string&)> remove;
        std::function<void(const tel::Record&)> emit;
        std::function<long long()> now;
    };
    explicit SerDeleteController(Io io) : m_io(std::move(io)) {}
    ~SerDeleteController() { Join(); }

    LinesView View() const {
        std::lock_guard<std::mutex> lk(m_mx);
        return BuildSerDeleteView(m_s);
    }
    SerDeleteState State() const { std::lock_guard<std::mutex> lk(m_mx); return m_s; }
    bool Busy() const { return m_busy.load(); }

    // A button's id. Returns false when the button is not on now.
    bool Press(const std::string& id) {
        const LinesView v = View();
        const auto* b = v.Button(id);
        if (!b || !b->enabled || m_busy.load()) return false;
        using Step = SerDeleteState::Step;
        if (id == "REFRESH") { Run([this] { Read(); }); return true; }
        std::lock_guard<std::mutex> lk(m_mx);
        if (id == "DELETE")    { m_s.pending = ClearedRuns(m_s, true);  m_s.step = Step::Confirm; return true; }
        if (id == "PERMANENT") { m_s.pending = ClearedRuns(m_s, false); m_s.step = Step::ConfirmPermanent; return true; }
        if (id == "CANCEL")    { m_s.pending.clear(); m_s.step = Step::Listed; return true; }
        if (id == "CONFIRM") {
            const bool perm = m_s.step == Step::ConfirmPermanent;
            const auto runs = m_s.pending;
            m_s.step = Step::Deleting;
            m_s.total = (int)runs.size();
            m_s.doneCount = 0;
            m_s.doneBytes = 0;
            m_s.held.clear();
            m_s.donePermanent = perm;
            Run([this, runs, perm] { Delete(runs, perm); });
            return true;
        }
        return false;
    }

    // Wait for the work (tests; the app's shutdown).
    void Join() { if (m_worker.joinable()) m_worker.join(); }

private:
    void Run(std::function<void()> f) {
        Join();
        m_busy = true;
        m_worker = std::thread([this, f] { f(); m_busy = false; });
    }

    void Read() {
        { std::lock_guard<std::mutex> lk(m_mx); m_s.step = SerDeleteState::Step::Reading; }
        SerDeleteState next;
        tel::Query q;
        std::string why;
        std::vector<tel::SerHold> holds;
        if (!m_io.open || !m_io.open(q, why) || !tel::LoadHolds(q, m_io.machine, m_io.probe, holds, &why)) {
            next.step = SerDeleteState::Step::Error;
            next.error = why.empty() ? "could not open telemetry.db" : why;
        } else {
            next.step = SerDeleteState::Step::Listed;
            for (const auto& h : holds) {
                SerDeleteRow r;
                r.runFile = h.runFile; r.path = h.path; r.sizeBytes = h.sizeBytes < 0 ? 0 : h.sizeBytes;
                r.why = tel::HeldBecause(h, m_io.probe);
                if (r.why.empty()) r.bin = m_io.bin(h.path);
                next.rows.push_back(std::move(r));
            }
        }
        std::lock_guard<std::mutex> lk(m_mx);
        // A delete's result stays on screen over the fresh list.
        if (m_s.step == SerDeleteState::Step::Reading && m_keepDone && next.step == SerDeleteState::Step::Listed) {
            next.step = SerDeleteState::Step::Done;
            next.doneCount = m_s.doneCount; next.doneBytes = m_s.doneBytes; next.total = m_s.total;
            next.held = m_s.held; next.donePermanent = m_s.donePermanent;
        }
        m_keepDone = false;
        m_s = std::move(next);
    }

    void Delete(const std::vector<std::string>& runs, bool permanent) {
        tel::Query q;
        std::string why;
        const bool opened = m_io.open && m_io.open(q, why);
        for (const auto& run : runs) {
            tel::DeleteOutcome o;
            if (!opened) o.why.push_back(why.empty() ? "could not open telemetry.db" : why);
            else o = tel::DeleteCleared(q, m_io.machine, run, permanent, m_io.probe, m_io.bin, m_io.remove, m_io.emit,
                                        m_io.now ? m_io.now() : 0);
            std::lock_guard<std::mutex> lk(m_mx);
            if (o.deleted) {
                m_s.doneCount++;
                for (const auto& r : m_s.rows) if (r.runFile == run) m_s.doneBytes += r.sizeBytes;
            } else {
                std::string w;
                for (const auto& x : o.why) w += (w.empty() ? "" : "; ") + x;
                m_s.held.push_back({run, w});
            }
        }
        { std::lock_guard<std::mutex> lk(m_mx); m_keepDone = true; m_s.step = SerDeleteState::Step::Reading; }
        Read();
    }

    Io m_io;
    mutable std::mutex m_mx;
    SerDeleteState m_s;
    bool m_keepDone = false;
    std::atomic<bool> m_busy{false};
    std::thread m_worker;
};

} // namespace raduk::app
