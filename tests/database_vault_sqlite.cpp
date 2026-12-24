// ============================================================
//  Phase 206.0: a real backup of a database that is being written
//  (core/DatabaseVaultWin.h with sqlite3.dll)
//
//  tests/database_vault.cpp proves the run's logic on a fake disk. This
//  proves the real functions do what that logic assumes:
//    1. A backup made while a writer thread keeps committing (WAL, as the
//       telemetry store does) is consistent: every transaction is in it
//       whole or not at all, and it passes integrity_check.
//    2. telemetry.db's writer is never blocked or broken by it.
//    3. A cancel interrupts VACUUM INTO and the run leaves nothing behind.
//    4. A share that does not answer is given up on within the bound.
//  Needs sqlite3.dll beside the exe (run-tests.ps1 copies it).
// ============================================================

#include "core/DatabaseVaultWin.h"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <string>
#include <thread>

namespace vlt = raduk::core::vault;
namespace sq = raduk::core::telemetry::sq;
namespace fs = std::filesystem;

static int g_fail = 0;
static void Check(bool ok, const std::string& what, const std::string& detail = "") {
    printf("  [%s] %-64s %s\n", ok ? "PASS" : "FAIL", what.c_str(), detail.c_str());
    if (!ok) g_fail++;
}

static bool Exec(sq::sqlite3* db, const std::string& sql) {
    char* err = nullptr;
    const int rc = sq::Load().exec(db, sql.c_str(), nullptr, nullptr, &err);
    if (err) { printf("    sqlite: %s\n", err); sq::Load().free_(err); }
    return rc == 0;
}

static std::string One(sq::sqlite3* db, const std::string& sql) {
    std::string out;
    sq::Load().exec(db, sql.c_str(), [](void* p, int n, char** v, char**) -> int {
        if (n > 0 && v[0]) *static_cast<std::string*>(p) = v[0];
        return 0;
    }, &out, nullptr);
    return out;
}

static sq::sqlite3* Open(const std::string& p, int flags) {
    sq::sqlite3* db = nullptr;
    if (sq::Load().open(p.c_str(), &db, flags, nullptr) != 0) { if (db) sq::Load().close(db); return nullptr; }
    if (sq::Load().busy) sq::Load().busy(db, 10000);
    return db;
}

int main() {
    printf("Phase 206.0: a real backup while the database is written\n");
    if (!sq::Load().ok) { printf("  [FAIL] sqlite3.dll not found beside the exe\n"); return 1; }

    std::error_code ec;
    const fs::path root = fs::temp_directory_path() / ("raduk_vault_" + std::to_string(GetCurrentProcessId()));
    fs::remove_all(root, ec);
    fs::create_directories(root / "telemetry", ec);
    fs::create_directories(root / "dest", ec);
    const std::string dbPath = (root / "telemetry" / "telemetry.db").string();
    const std::string staging = (root / "staging").string();
    const std::string dest = (root / "dest").string();

    // A WAL database like telemetry.db: rows, and a tally kept in the same
    // transaction, so a torn snapshot would show tally != count.
    sq::sqlite3* w = Open(dbPath, sq::OPEN_READWRITE | sq::OPEN_CREATE | sq::OPEN_FULLMUTEX);
    Check(w != nullptr, "the database opens");
    if (!w) return 1;
    Exec(w, raduk::core::telemetry::kOpenPragmas);
    Exec(w, "CREATE TABLE rows(id INTEGER PRIMARY KEY, blob BLOB); CREATE TABLE tally(n INTEGER); INSERT INTO tally VALUES(0);");
    Exec(w, "BEGIN; WITH RECURSIVE c(x) AS (SELECT 1 UNION ALL SELECT x+1 FROM c WHERE x < 400) "
            "INSERT INTO rows(blob) SELECT randomblob(100000) FROM c; UPDATE tally SET n = (SELECT COUNT(*) FROM rows); COMMIT;");
    Check(One(w, "PRAGMA journal_mode;") == "wal", "in WAL mode, as the store opens it");

    std::atomic<bool> stopWriter{false};
    std::atomic<int> commits{0}, writeErrors{0};
    std::thread writer([&] {
        while (!stopWriter) {
            if (Exec(w, "BEGIN; INSERT INTO rows(blob) VALUES(randomblob(2000)); INSERT INTO rows(blob) VALUES(randomblob(2000));"
                        " UPDATE tally SET n = n + 2; COMMIT;")) commits++;
            else { writeErrors++; Exec(w, "ROLLBACK;"); }
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
    });

    vlt::Io io = vlt::WindowsIo();
    vlt::Request rq;
    rq.database = dbPath; rq.stagingDir = staging; rq.destination = dest; rq.keep = 2;
    std::atomic<bool> cancel{false};
    const int before = commits.load();
    const vlt::Result r = vlt::RunBackup(io, rq, cancel, nullptr);
    const int during = commits.load() - before;
    Check(r.ok, "a backup is made while the writer commits", r.why);
    Check(during > 0, "and the writer kept committing meanwhile", std::to_string(during) + " commits");

    if (r.ok) {
        sq::sqlite3* b = Open(r.file, sq::OPEN_READONLY);
        Check(b != nullptr, "the backup opens");
        if (b) {
            Check(One(b, "PRAGMA integrity_check;") == "ok", "it passes integrity_check");
            const std::string n = One(b, "SELECT COUNT(*) FROM rows;"), t = One(b, "SELECT n FROM tally;");
            Check(!n.empty() && n == t, "it is consistent: every transaction whole", n + " rows, tally " + t);
            Check(One(b, "PRAGMA journal_mode;") == "delete", "it is a standalone, one-file database");
            sq::Load().close(b);
        }
        Check(!fs::exists(r.file + "-wal", ec) && !fs::exists(r.file + "-shm", ec), "a single file: no WAL beside it");
    }
    int left = 0;
    for (auto& e : fs::directory_iterator(staging, ec)) { (void)e; left++; }
    Check(left == 0, "nothing left in staging");

    // Keep 2: two more runs leave two.
    std::this_thread::sleep_for(std::chrono::milliseconds(1100));
    vlt::RunBackup(io, rq, cancel, nullptr);
    std::this_thread::sleep_for(std::chrono::milliseconds(1100));
    const vlt::Result r3 = vlt::RunBackup(io, rq, cancel, nullptr);
    int kept = 0;
    for (auto& e : fs::directory_iterator(fs::path(dest) / vlt::kFolderName, ec))
        if (vlt::IsBackupName(e.path().filename().string())) kept++;
    Check(r3.ok && kept == 2, "keeps the newest 2", std::to_string(kept));

    // A cancel during VACUUM INTO.
    std::atomic<bool> c2{false};
    std::thread canceller([&] { std::this_thread::sleep_for(std::chrono::milliseconds(150)); c2 = true; });
    const auto t0 = std::chrono::steady_clock::now();
    const vlt::Result rc = vlt::RunBackup(io, rq, c2, [] { return std::string("a recording started"); });
    const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    canceller.join();
    Check(!rc.ok && rc.cancelled, "a cancel stops the run", rc.why);
    int partials = 0, staged = 0;
    for (auto& e : fs::directory_iterator(fs::path(dest) / vlt::kFolderName, ec))
        if (e.path().extension() == ".partial") partials++;
    for (auto& e : fs::directory_iterator(staging, ec)) { (void)e; staged++; }
    Check(partials == 0 && staged == 0, "and leaves nothing behind");
    printf("    (stopped after %.2f s)\n", secs);

    stopWriter = true;
    writer.join();
    Check(writeErrors.load() == 0, "the writer never failed", std::to_string(writeErrors.load()) + " errors");
    sq::Load().close(w);

    // A share that is not there is given up on within the bound.
    std::string why;
    const auto t1 = std::chrono::steady_clock::now();
    const bool up = vlt::WinReachable("\\\\raduk-no-such-host-206\\share", why);
    const double reach = std::chrono::duration<double>(std::chrono::steady_clock::now() - t1).count();
    Check(!up && reach < vlt::kReachMs / 1000.0 + 2, "a missing share: no, within the bound", why);
    Check(!vlt::WinReachable((root / "nope").string(), why), "a missing folder: no");
    Check(vlt::WinReachable(dest, why), "a real folder: yes");

    fs::remove_all(root, ec);
    printf("%s (%d failed)\n", g_fail ? "FAIL" : "PASS", g_fail);
    return g_fail ? 1 : 0;
}
