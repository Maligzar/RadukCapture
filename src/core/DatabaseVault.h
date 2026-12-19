#pragma once
// ============================================================
// DatabaseVault.h -- phase 206.0: the app's databases, their sizes and
// their backups
//
// The owner (2026-12-19): "I need to be able to keep track of the
// Databases and their sizes", with backups from a DB button, an auto
// backup that is OFF by default ("most of the time I will need to connect
// a drive to do backups or send backups to Elminster"), and a warning when
// the databases grow past a size. Pruning is later debt (ROADMAP-Next.md).
//
// Pure: every disk, SQLite and clock step comes in as a function, so
// tests/database_vault.cpp runs every path on Linux; the real functions
// are core/DatabaseVaultWin.h.
//
// Invariants a backup run keeps, whatever happens:
//   1. telemetry.db is only ever READ. The snapshot is SQLite's own
//      VACUUM INTO on a read-only connection: one read transaction, so a
//      consistent copy while the writer thread keeps writing (WAL).
//   2. SQLite never touches the destination. It may be a share on
//      Elminster, where SQLite's locks are not reliable (TelemetrySqlite.h
//      refuses shares for that reason). The snapshot is made and checked
//      on the local staging folder, and only a finished, closed file is
//      copied across as plain bytes.
//   3. A backup is called good only after its copy at the destination
//      reads back with the same size and checksum as the checked snapshot.
//      Until then it is named .partial and is never counted as a backup.
//   4. Nothing it made is left behind on a failure or a cancel: the
//      staging file and the .partial are removed before the run returns.
//   5. Old backups are removed only after the new one is good, only files
//      this code names (telemetry_YYYYMMDD_HHMMSS.db), and never the new one.
//   6. It never starts during a recording, and a recording that starts
//      mid-run cancels it (VACUUM INTO is interrupted, the copy stops), so
//      a 1 GB read never competes with the SER writer for the disk.
// ============================================================

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <string>
#include <vector>

namespace raduk::core::vault {

// ── Settings: rig.ini [Databases] ──────────────────────────

inline constexpr double kWarnPresetsGb[] = { 10, 25, 50, 100, 250 };
inline constexpr double kDefaultWarnGb   = 25;   // see WarnLevel
inline constexpr int    kDefaultKeep     = 5;
inline constexpr int    kDefaultEveryH   = 24;
inline constexpr const char* kFolderName = "RadukCaptureBackups";

struct Settings {
    std::string destination;        // a folder: a drive (E:\Backups) or a share (\\ELMINSTER\Backups)
    bool   autoOn     = false;      // the owner: default off
    double warnGb     = kDefaultWarnGb;
    int    keep       = kDefaultKeep;     // backups kept at the destination; 0 keeps all
    int    everyHours = kDefaultEveryH;   // auto: at most this often
    long long lastOkMs   = 0;       // the last good backup (UTC ms), 0 never
    long long lastBytes  = 0;
    std::string lastFile;           // its full path
    long long lastTryMs  = 0;       // the last attempt of any outcome
    std::string lastResult;         // one line, for the panel
};

using IniGet = std::function<std::string(const char* key)>;            // "" when absent
using IniSet = std::function<void(const char* key, const std::string&)>;

inline long long ParseLL(const std::string& s, long long def) {
    if (s.empty()) return def;
    char* end = nullptr;
    const long long v = std::strtoll(s.c_str(), &end, 10);
    return (end && *end == 0) ? v : def;
}

inline Settings LoadSettings(const IniGet& get) {
    Settings s;
    s.destination = get("Destination");
    s.autoOn      = ParseLL(get("AutoBackup"), 0) != 0;
    const std::string w = get("WarnGb");
    if (!w.empty()) { const double v = std::atof(w.c_str()); if (v > 0) s.warnGb = v; }
    const long long k = ParseLL(get("Keep"), kDefaultKeep);
    s.keep = k < 0 ? kDefaultKeep : (int)(std::min<long long>)(k, 1000);
    const long long e = ParseLL(get("AutoEveryHours"), kDefaultEveryH);
    s.everyHours = e < 1 ? kDefaultEveryH : (int)(std::min<long long>)(e, 24 * 365);
    s.lastOkMs   = ParseLL(get("LastBackupUtcMs"), 0);
    s.lastBytes  = ParseLL(get("LastBackupBytes"), 0);
    s.lastFile   = get("LastBackupFile");
    s.lastTryMs  = ParseLL(get("LastTryUtcMs"), 0);
    s.lastResult = get("LastResult");
    return s;
}

inline std::string GbText(double gb) {
    char b[32];
    if (gb == (long long)gb) snprintf(b, sizeof(b), "%lld", (long long)gb);
    else snprintf(b, sizeof(b), "%.1f", gb);
    return b;
}

inline void SaveSettings(const Settings& s, const IniSet& set) {
    set("Destination", s.destination);
    set("AutoBackup", s.autoOn ? "1" : "0");
    set("WarnGb", GbText(s.warnGb));
    set("Keep", std::to_string(s.keep));
    set("AutoEveryHours", std::to_string(s.everyHours));
    set("LastBackupUtcMs", std::to_string(s.lastOkMs));
    set("LastBackupBytes", std::to_string(s.lastBytes));
    set("LastBackupFile", s.lastFile);
    set("LastTryUtcMs", std::to_string(s.lastTryMs));
    set("LastResult", s.lastResult);
}

// The next preset after the current threshold (the WARN button cycles).
inline double NextWarnGb(double cur) {
    for (double p : kWarnPresetsGb) if (p > cur + 1e-9) return p;
    return kWarnPresetsGb[0];
}

// ── Sizes and the warning ───────────────────────────────────
//
// Why 25 GB by default: SQLite itself is comfortable far past this, so the
// threshold is about the owner, not the engine. telemetry.db was 1.2 GB
// after its first two weeks on the rig (73 sessions); 25 GB is years of
// nights at that pace, and a backup of it still fits a USB stick and copies
// in minutes. It is a setting (the WARN button) because the pace is not
// known yet.

enum class Warn { None, Near, Over };
inline constexpr double kNearFraction = 0.8;

inline Warn WarnLevel(long long bytes, double warnGb) {
    if (warnGb <= 0 || bytes <= 0) return Warn::None;
    const double limit = warnGb * 1e9;
    if ((double)bytes >= limit) return Warn::Over;
    if ((double)bytes >= limit * kNearFraction) return Warn::Near;
    return Warn::None;
}

inline std::string SizeText(long long bytes) {
    char b[32];
    if (bytes < 0) return "?";
    if (bytes >= 1000000000LL) snprintf(b, sizeof(b), "%.2f GB", bytes / 1e9);
    else if (bytes >= 1000000LL) snprintf(b, sizeof(b), "%.0f MB", bytes / 1e6);
    else if (bytes >= 1000LL) snprintf(b, sizeof(b), "%.0f KB", bytes / 1e3);
    else snprintf(b, sizeof(b), "%lld B", bytes);
    return b;
}

// One database on the panel.
struct DbFile {
    std::string name;        // telemetry.db
    std::string path;        // full path
    std::string role;        // what it is, in a few words
    bool exists = false;
    long long bytes = 0;     // the file
    long long walBytes = 0;  // its -wal beside it (WAL mode): part of its size until a checkpoint
    bool backedUp = false;   // true: BACK UP NOW copies it; false: nothing to back up (in the repository)
    long long Total() const { return bytes + walBytes; }
};

// What the warning counts: only the databases that grow (the ones backed up).
inline long long GrowingBytes(const std::vector<DbFile>& files) {
    long long n = 0;
    for (const auto& f : files) if (f.exists && f.backedUp) n += f.Total();
    return n;
}

// ── Names ───────────────────────────────────────────────────

inline std::string JoinPath(const std::string& dir, const std::string& leaf) {
    if (dir.empty()) return leaf;
    const char last = dir.back();
    return (last == '\\' || last == '/') ? dir + leaf : dir + "\\" + leaf;
}

inline bool IsNetworkPath(const std::string& p) {
    return p.size() >= 2 && ((p[0] == '\\' && p[1] == '\\') || (p[0] == '/' && p[1] == '/'));
}

// stamp: YYYYMMDD_HHMMSS (local time, from the app).
inline std::string BackupName(const std::string& stamp) { return "telemetry_" + stamp + ".db"; }

// True only for a name BackupName makes: the retention never touches anything else.
inline bool IsBackupName(const std::string& n) {
    // telemetry_ + 8 digits + _ + 6 digits + .db
    if (n.size() != 10 + 8 + 1 + 6 + 3) return false;
    if (n.compare(0, 10, "telemetry_") != 0 || n.compare(n.size() - 3, 3, ".db") != 0) return false;
    for (size_t i = 10; i < 18; i++) if (n[i] < '0' || n[i] > '9') return false;
    if (n[18] != '_') return false;
    for (size_t i = 19; i < 25; i++) if (n[i] < '0' || n[i] > '9') return false;
    return true;
}

// Which backups to remove, oldest first, keeping the newest `keep` and
// always keeping `keepAlways` (the one just made). keep <= 0 removes none.
inline std::vector<std::string> ToRemove(std::vector<std::string> names, int keep, const std::string& keepAlways) {
    std::vector<std::string> out;
    if (keep <= 0) return out;
    names.erase(std::remove_if(names.begin(), names.end(), [](const std::string& n) { return !IsBackupName(n); }),
                names.end());
    std::sort(names.begin(), names.end());   // the stamp sorts by time
    const int extra = (int)names.size() - keep;
    for (int i = 0; i < extra; i++) if (names[(size_t)i] != keepAlways) out.push_back(names[(size_t)i]);
    return out;
}

// ── The checksum: 64-bit, word-wise ─────────────────────────
//
// Not a security hash: it only has to notice a copy that differs from the
// snapshot (a truncated write, a flaky share). Fed in chunks of any size.
struct Checksum {
    uint64_t h = 0x9E3779B97F4A7C15ULL;
    uint64_t n = 0;
    void Add(const unsigned char* p, size_t len) {
        for (size_t i = 0; i < len; i++) {
            h ^= (uint64_t)p[i] << ((n & 7) * 8);
            if ((n & 7) == 7) { h *= 0x100000001B3ULL; h ^= h >> 29; }
            n++;
        }
    }
    uint64_t Value() const { uint64_t x = h ^ n; x ^= x >> 33; x *= 0xFF51AFD7ED558CCDULL; x ^= x >> 33; return x; }
};

// ── Auto backup: when ───────────────────────────────────────

struct AutoInput {
    bool on = false;
    bool destinationSet = false;
    bool recording = false;
    bool busy = false;
    long long nowMs = 0, lastOkMs = 0, lastTryMs = 0;
    int everyHours = kDefaultEveryH;
};
inline constexpr long long kRetryMs = 30LL * 60 * 1000;   // after a try that did not make a backup

struct AutoDecision { bool go = false; std::string why; };

inline AutoDecision DecideAuto(const AutoInput& in) {
    if (!in.on) return {false, "auto backup is off"};
    if (!in.destinationSet) return {false, "no destination chosen"};
    if (in.recording) return {false, "waiting: a recording is running"};
    if (in.busy) return {false, "a backup is running"};
    const long long every = (long long)in.everyHours * 3600 * 1000;
    if (in.lastOkMs > 0 && in.nowMs - in.lastOkMs < every) return {false, "the last backup is recent"};
    if (in.lastTryMs > in.lastOkMs && in.nowMs - in.lastTryMs < kRetryMs) return {false, "waiting before trying again"};
    return {true, "due"};
}

// ── A backup run ────────────────────────────────────────────

struct Io {
    std::function<long long(const std::string&)> fileSize;   // -1: missing
    std::function<long long(const std::string&)> freeBytes;  // free bytes on the drive holding a folder, -1: unknown
    // Whether a folder answers, bounded in time (a share on a PC that is
    // off can take a minute to say no). False with why on no or no answer.
    std::function<bool(const std::string&, std::string&)> reachable;
    std::function<bool(const std::string&, std::string&)> makeDir;
    // VACUUM INTO: src (read only) to a new file dst. Returns false on cancel.
    std::function<bool(const std::string&, const std::string&, const std::atomic<bool>&, std::string&)> snapshot;
    // PRAGMA integrity_check on a closed file: true when "ok".
    std::function<bool(const std::string&, const std::atomic<bool>&, std::string&)> check;
    // A plain byte copy, with progress (done, total).
    std::function<bool(const std::string&, const std::string&, const std::atomic<bool>&,
                       const std::function<void(long long, long long)>&, std::string&)> copy;
    std::function<bool(const std::string&, const std::atomic<bool>&, uint64_t&, std::string&)> checksum;
    std::function<bool(const std::string&, const std::string&, std::string&)> rename;
    std::function<bool(const std::string&)> remove;
    std::function<std::vector<std::string>(const std::string&)> list;   // file names in a folder
    std::function<std::string()> stamp;                                 // YYYYMMDD_HHMMSS
};

struct Request {
    std::string database;     // telemetry.db, full path
    std::string stagingDir;   // a local folder (the data root's drive)
    std::string destination;  // the folder the owner chose
    int keep = kDefaultKeep;
};

enum class Stage { Checking, Snapshot, Verify, Copy, Compare, Tidy, Done };

inline const char* StageText(Stage s) {
    switch (s) {
        case Stage::Checking: return "checking the destination";
        case Stage::Snapshot: return "making a consistent copy";
        case Stage::Verify:   return "checking the copy";
        case Stage::Copy:     return "copying to the destination";
        case Stage::Compare:  return "reading the backup back";
        case Stage::Tidy:     return "removing old backups";
        case Stage::Done:     return "done";
    }
    return "";
}

struct Progress {
    std::function<void(Stage)> stage;
    std::function<void(long long, long long)> bytes;
};

struct Result {
    bool ok = false;
    bool cancelled = false;
    bool unreachable = false;     // the destination did not answer: auto stays quiet about it
    std::string why;              // on failure, one line
    std::string file;             // the backup, on success
    long long bytes = 0;
    std::vector<std::string> removedOld;
    std::vector<std::string> leftBehind;   // a cleanup that failed (named, so the owner can delete it)
};

// The margin a copy needs beyond its own size on each drive.
inline long long NeededFree(long long srcBytes) { return srcBytes + srcBytes / 10 + 64LL * 1000 * 1000; }

inline Result RunBackup(const Io& io, const Request& rq, const std::atomic<bool>& cancel,
                        const std::function<std::string()>& cancelWhy, const Progress& pr = {}) {
    Result r;
    auto stage = [&](Stage s) { if (pr.stage) pr.stage(s); };
    std::vector<std::string> made;   // what to remove if the run fails
    auto fail = [&](const std::string& why) {
        for (const auto& p : made)
            if (io.fileSize(p) >= 0 && !io.remove(p)) r.leftBehind.push_back(p);
        r.ok = false;
        r.why = why;
        return r;
    };
    auto stopped = [&]() -> bool { return cancel.load(); };
    auto stopWhy = [&] {
        r.cancelled = true;
        const std::string w = cancelWhy ? cancelWhy() : "";
        return "stopped" + (w.empty() ? std::string() : ": " + w);
    };

    stage(Stage::Checking);
    const long long dbBytes = io.fileSize(rq.database);
    if (dbBytes < 0) return fail("there is no telemetry.db yet at " + rq.database);
    const long long walBytes = (std::max)(0LL, io.fileSize(rq.database + "-wal"));
    const long long srcBytes = dbBytes + walBytes;
    if (rq.destination.empty()) return fail("choose a destination first (DESTINATION...)");
    std::string why;
    if (!io.reachable(rq.destination, why)) {
        r.unreachable = true;
        return fail("the destination " + rq.destination + " is not connected" + (why.empty() ? "" : " (" + why + ")"));
    }
    const std::string folder = JoinPath(rq.destination, kFolderName);
    if (!io.makeDir(folder, why)) return fail("could not make " + folder + (why.empty() ? "" : ": " + why));
    if (!io.makeDir(rq.stagingDir, why)) return fail("could not make the staging folder " + rq.stagingDir);
    const long long need = NeededFree(srcBytes);
    const long long freeStage = io.freeBytes(rq.stagingDir);
    if (freeStage >= 0 && freeStage < need)
        return fail("not enough room to stage the copy: " + rq.stagingDir + " has " + SizeText(freeStage) +
                    " free, needs " + SizeText(need));
    const long long freeDest = io.freeBytes(folder);
    if (freeDest >= 0 && freeDest < need)
        return fail("not enough room at the destination: " + SizeText(freeDest) + " free, needs " + SizeText(need));
    if (stopped()) return fail(stopWhy());

    const std::string name = BackupName(io.stamp());
    const std::string staged = JoinPath(rq.stagingDir, name + ".staging");
    const std::string partial = JoinPath(folder, name + ".partial");
    const std::string final_ = JoinPath(folder, name);
    if (io.fileSize(final_) >= 0) return fail("a backup named " + name + " is already there");
    if (io.fileSize(staged) >= 0 && !io.remove(staged)) return fail("could not clear an old staging file " + staged);
    made.push_back(staged);
    // SQLite's own files beside the staged copy, if a step ever leaves one.
    for (const char* side : {"-wal", "-shm", "-journal"}) made.push_back(staged + side);

    stage(Stage::Snapshot);
    if (!io.snapshot(rq.database, staged, cancel, why))
        return fail(stopped() ? stopWhy() : "the copy could not be made: " + why);
    if (stopped()) return fail(stopWhy());

    stage(Stage::Verify);
    if (!io.check(staged, cancel, why))
        return fail(stopped() ? stopWhy() : "the copy failed SQLite's integrity check: " + why);
    uint64_t sumStaged = 0;
    if (!io.checksum(staged, cancel, sumStaged, why))
        return fail(stopped() ? stopWhy() : "could not read the copy: " + why);
    const long long stagedBytes = io.fileSize(staged);
    if (stopped()) return fail(stopWhy());

    stage(Stage::Copy);
    if (io.fileSize(partial) >= 0 && !io.remove(partial)) return fail("could not clear an old " + partial);
    made.push_back(partial);
    if (!io.copy(staged, partial, cancel, pr.bytes ? pr.bytes : [](long long, long long) {}, why))
        return fail(stopped() ? stopWhy() : "the copy to the destination failed: " + why);
    if (stopped()) return fail(stopWhy());

    stage(Stage::Compare);
    const long long partialBytes = io.fileSize(partial);
    if (partialBytes != stagedBytes)
        return fail("the backup at the destination is " + std::to_string(partialBytes) + " bytes, not " +
                    std::to_string(stagedBytes));
    uint64_t sumDest = 0;
    if (!io.checksum(partial, cancel, sumDest, why))
        return fail(stopped() ? stopWhy() : "could not read the backup back: " + why);
    if (sumDest != sumStaged) return fail("the backup at the destination does not match the checked copy");
    if (!io.rename(partial, final_, why)) return fail("could not name the backup: " + why);
    made.pop_back();   // the partial is the backup now: never removed by a later failure

    stage(Stage::Tidy);
    for (const auto& p : made)
        if (io.fileSize(p) >= 0 && !io.remove(p)) r.leftBehind.push_back(p);
    made.clear();
    for (const auto& old : ToRemove(io.list(folder), rq.keep, name))
        if (io.remove(JoinPath(folder, old))) r.removedOld.push_back(old);
        else r.leftBehind.push_back(JoinPath(folder, old));

    stage(Stage::Done);
    r.ok = true;
    r.file = final_;
    r.bytes = stagedBytes;
    return r;
}

} // namespace raduk::core::vault
