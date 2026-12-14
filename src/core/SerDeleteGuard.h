#pragma once
// ============================================================
// SerDeleteGuard.h -- phase 203.5: which SERs may go, and the record of one
// that went
// ============================================================
//
// The owner's request (2026-12-13): a way to delete SERs "while knowing
// that the data has been preserved". This is the app's copy of
// tools/ser_record.py's safe_to_delete: the same checks, in the same
// order, with the same words, so the delete screen and the tool never
// disagree. tests/telemetry.cpp 22 runs the same cases as the tool's
// self-test. A SER is held when any of these is true:
//   - it changed since it was summarised (size or mtime);
//   - its record is not complete (no trailer, or an unclosed recording);
//   - it has no sha256 yet;
//   - not every frame is scored;
//   - its best-frames clip (203.4) is not on disk;
//   - no stack is linked and it is not tagged no_stack;
//   - it was never checked for golden moments (no `scanned` tag);
//   - it is a golden candidate waiting for the owner's word;
//   - it is golden and its archived copy is not on disk at the same size;
//   - it carries any other tag (the owner's own holds).
// Only this machine's records are listed (a path read on Elminster is not
// a path here). The machine name is compared without case: the app writes
// COMPUTERNAME, which Windows keeps upper-case, and Python's
// platform.node() keeps the name as typed.
//
// Pure: the database is read through a Query function and the disk through
// a Probe, so the bench test runs both on Linux. It deletes nothing;
// core/SerDelete.h does that, on the owner's confirmation only.
// ============================================================

#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <system_error>
#include <vector>

#include "Telemetry.h"

namespace raduk::core::telemetry {

// What the database holds about one SER on this machine.
struct SerHold {
    std::string runFile, path, sha256, clipPath;
    long long sizeBytes = -1, mtimeUtcMs = -1, frames = -1, scored = 0;
    bool complete = false, stackLinked = false;
    std::map<std::string, std::string> tags;   // tag -> note
};

// What the disk says about a path now.
struct FileFacts {
    bool exists = false, statOk = false;
    long long sizeBytes = -1, mtimeUtcMs = -1;
};
using Probe = std::function<FileFacts(const std::string&)>;

inline FileFacts ProbeDisk(const std::string& path) {
    namespace fs = std::filesystem;
    FileFacts f;
    std::error_code ec;
    const fs::path p(path);   // the app's paths are narrow, as fopen takes them
    if (!fs::exists(p, ec) || ec) return f;
    f.exists = true;
    const auto sz = fs::file_size(p, ec);
    if (ec) return f;
    const auto t = fs::last_write_time(p, ec);
    if (ec) return f;
    // file_time_type to Unix ms, the way Python's st_mtime reads it.
    const auto sys = std::chrono::time_point_cast<std::chrono::milliseconds>(
        std::chrono::clock_cast<std::chrono::system_clock>(t));
    f.statOk = true;
    f.sizeBytes = (long long)sz;
    f.mtimeUtcMs = (long long)sys.time_since_epoch().count();
    return f;
}

// Tags that release a SER rather than hold it (ser_record.py RELEASING_TAGS),
// and the two the guard reads itself.
inline bool ReleasingTag(const std::string& t) {
    static const std::set<std::string> k = {"no_stack", "scanned", "not_golden", "archived", "golden", "golden_candidate"};
    return k.count(t) != 0;
}

// Why a SER is held; empty: it is safe to delete. The words match the tool.
// mtimeSlackMs: Python truncates st_mtime to whole ms and the app's own
// clock conversion can land one ms either side, so a 1 ms difference is
// the same file. (The tool compares exactly; it reads what it wrote.)
inline std::vector<std::string> HeldBecause(const SerHold& h, const Probe& probe, long long mtimeSlackMs = 1) {
    std::vector<std::string> why;
    const FileFacts f = probe(h.path);
    if (!f.statOk) {
        why.push_back("cannot read the file's size");
    } else if (f.sizeBytes != h.sizeBytes ||
               (h.mtimeUtcMs >= 0 && std::llabs(f.mtimeUtcMs - h.mtimeUtcMs) > mtimeSlackMs)) {
        why.push_back("the file changed since it was summarised: run the import again");
    }
    if (!h.complete) why.push_back("record not complete (no trailer, or an unclosed recording)");
    if (h.sha256.empty()) why.push_back("no sha256 yet: run the import without --no-hash");
    if (h.frames <= 0 || h.scored != h.frames)
        why.push_back("frame scores: " + std::to_string(h.scored) + " of " +
                      (h.frames < 0 ? std::string("None") : std::to_string(h.frames)));
    if (h.clipPath.empty() || !probe(h.clipPath).exists) why.push_back("no best-frames clip kept: run --keep-clips");
    if (!h.stackLinked && !h.tags.count("no_stack")) why.push_back("no stack linked and not tagged no_stack");
    if (!h.tags.count("scanned")) why.push_back("not checked for golden moments yet: run --find-golden");
    if (auto it = h.tags.find("golden_candidate"); it != h.tags.end())
        why.push_back("golden candidate, waiting for your word: " + it->second);
    if (h.tags.count("golden")) {
        bool ok = false;
        if (auto it = h.tags.find("archived"); it != h.tags.end() && !it->second.empty()) {
            const FileFacts a = probe(it->second);
            ok = a.statOk && a.sizeBytes == h.sizeBytes;
        }
        if (!ok) why.push_back("golden, and not yet archived: run --archive");
    }
    std::string held;
    for (const auto& t : h.tags)          // std::map: already sorted, as the tool sorts
        if (!ReleasingTag(t.first)) held += (held.empty() ? "" : ", ") + t.first;
    if (!held.empty()) why.push_back("tagged " + held);
    return why;
}

// Rows from a query; a NULL is "". false on an error.
using Rows = std::vector<std::vector<std::string>>;
using Query = std::function<bool(const std::string& sql, Rows& out)>;

inline long long ToLL(const std::string& s, long long dflt = -1) {
    if (s.empty()) return dflt;
    char* end = nullptr;
    const long long v = std::strtoll(s.c_str(), &end, 10);
    return (end && *end == 0) ? v : dflt;
}

// Every SER recorded on this machine and still on disk, with what the
// database holds about it. Five queries, not five per SER. false: the
// database could not be read (the screen says so and lists nothing).
inline bool LoadHolds(const Query& q, const std::string& machine, const Probe& probe,
                      std::vector<SerHold>& out, std::string* why = nullptr) {
    out.clear();
    const std::string m = SqlQuote(machine);
    const std::string mine = "SELECT run_file FROM ser_record WHERE machine = " + m + " COLLATE NOCASE";
    Rows r;
    if (!q("SELECT run_file, path, size_bytes, mtime_utc_ms, sha256, complete, frames FROM ser_record "
           "WHERE machine = " + m + " COLLATE NOCASE ORDER BY run_file;", r)) {
        if (why) *why = "could not read ser_record";
        return false;
    }
    std::map<std::string, size_t> at;
    for (const auto& row : r) {
        if (row.size() < 7 || row[1].empty() || !probe(row[1]).exists) continue;
        SerHold h;
        h.runFile = row[0]; h.path = row[1];
        h.sizeBytes = ToLL(row[2]); h.mtimeUtcMs = ToLL(row[3]);
        h.sha256 = row[4]; h.complete = ToLL(row[5], 0) != 0; h.frames = ToLL(row[6]);
        at[h.runFile] = out.size();
        out.push_back(std::move(h));
    }
    if (out.empty()) return true;
    auto each = [&](const std::string& sql, const std::function<void(SerHold&, const std::vector<std::string>&)>& f) {
        Rows rr;
        if (!q(sql, rr)) return false;
        for (const auto& row : rr)
            if (!row.empty())
                if (auto it = at.find(row[0]); it != at.end()) f(out[it->second], row);
        return true;
    };
    const bool ok =
        each("SELECT run_file, COUNT(*) FROM frame WHERE run_file IN (" + mine + ") GROUP BY run_file;",
             [](SerHold& h, const auto& row) { if (row.size() > 1) h.scored = ToLL(row[1], 0); }) &&
        each("SELECT run_file, path FROM sample WHERE kind = 'best_clip' AND run_file IN (" + mine + ");",
             [](SerHold& h, const auto& row) { if (row.size() > 1 && h.clipPath.empty()) h.clipPath = row[1]; }) &&
        each("SELECT DISTINCT run_file FROM stack WHERE run_file IN (" + mine + ");",
             [](SerHold& h, const auto&) { h.stackLinked = true; }) &&
        each("SELECT run_file, tag, note FROM run_tag WHERE run_file IN (" + mine + ");",
             [](SerHold& h, const auto& row) { if (row.size() > 2) h.tags[row[1]] = row[2]; });
    if (!ok) {
        if (why) *why = "could not read the frame scores, clips, stacks or tags";
        out.clear();
        return false;
    }
    return true;
}

// The record of a deleted SER: the run says its raw file is gone, and a
// `deleted` tag says how (recycle_bin or permanent) and when. A pseudo-
// table, expanded by the store; the ser_record row is kept, which is the
// point of phase 203.
inline Record SerDeleted(const std::string& runFile, const std::string& how, long long tUtcMs) {
    Record r;
    r.table = "ser_deleted";
    r.Set("run_file", Value::T(runFile)).Set("how", Value::T(how)).Set("t_utc_ms", Value::I(tUtcMs));
    return r;
}

inline std::string SqlForSerDeleted(const Record& r) {
    std::string run, how;
    long long t = 0;
    for (const auto& c : r.cols) {
        if (c.first == "run_file") run = c.second.s;
        else if (c.first == "how") how = c.second.s;
        else if (c.first == "t_utc_ms") t = c.second.i;
    }
    if (run.empty() || (how != "recycle_bin" && how != "permanent")) return "";
    const std::string rf = SqlQuote(run);
    return "UPDATE run SET raw_deleted = 1 WHERE file = " + rf + "; "
           "INSERT OR REPLACE INTO run_tag (run_file, tag, set_by, t_utc_ms, note, source) VALUES (" +
           rf + ", 'deleted', 'owner', " + std::to_string(t) + ", " + SqlQuote(how) + ", 'app');";
}

// Where a deleted file goes: the Recycle Bin, nowhere (a drive with no
// Recycle Bin: USB sticks, network shares), or not known.
enum class Bin { On, Off, Unknown };

struct DeleteOutcome {
    bool deleted = false;
    std::string how;                  // "recycle_bin" or "permanent" when deleted
    std::vector<std::string> why;     // why not, in the guard's words or the remover's
};

// One SER, deleted only if it is still cleared at this moment: the guard is
// read again from the database and the disk right before the delete, so a
// file that changed, or a tag set since the screen was drawn, holds it.
// A drive with no Recycle Bin is refused unless the owner confirmed a
// permanent delete for this file. After the remover, the file must be gone
// from disk before anything is recorded. Nothing here asks the owner: the
// screen asked, and permanentConfirmed carries his answer.
//   bin(path)               where a delete of path would go
//   remove(path, toBin)     the delete itself; false and a reason on failure
//   emit(record)            the record of it (telemetry::Emit in the app)
inline DeleteOutcome DeleteCleared(const Query& q, const std::string& machine, const std::string& runFile,
                                   bool permanentConfirmed, const Probe& probe,
                                   const std::function<Bin(const std::string&)>& bin,
                                   const std::function<bool(const std::string&, bool, std::string&)>& remove,
                                   const std::function<void(const Record&)>& emit, long long nowUtcMs) {
    DeleteOutcome o;
    std::vector<SerHold> holds;
    std::string why;
    if (!LoadHolds(q, machine, probe, holds, &why)) { o.why.push_back(why); return o; }
    const SerHold* h = nullptr;
    for (const auto& x : holds) if (x.runFile == runFile) { h = &x; break; }
    if (!h) { o.why.push_back("not recorded on this machine, or no longer on disk"); return o; }
    o.why = HeldBecause(*h, probe);
    if (!o.why.empty()) return o;
    const Bin b = bin(h->path);
    const bool toBin = b == Bin::On;
    if (!toBin && !permanentConfirmed) {
        o.why.push_back(b == Bin::Off ? "this drive has no Recycle Bin: a delete here is permanent"
                                      : "cannot tell whether this drive has a Recycle Bin: a delete here may be permanent");
        return o;
    }
    std::string err;
    if (!remove(h->path, toBin, err)) { o.why.push_back(err.empty() ? "the delete failed" : err); return o; }
    if (probe(h->path).exists) { o.why.push_back("the file is still on disk after the delete"); return o; }
    o.deleted = true;
    o.how = toBin ? "recycle_bin" : "permanent";
    emit(SerDeleted(h->runFile, o.how, nowUtcMs));
    return o;
}

} // namespace raduk::core::telemetry
