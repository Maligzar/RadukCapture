#pragma once
// ============================================================
// TelemetrySqlite.h -- phase 196.0: telemetry.db through sqlite3.dll
// ============================================================
//
// The real Backend for core/TelemetryStore.h. SQLite is loaded at run time
// from the sqlite3.dll the build already ships beside the exe for the
// Star Professor database (phase 92a, CMakeLists copy_sqlite), so there is
// no new dependency and no link-time SQLite. sqlite3_initialize is called
// first, always: ObjectKnowledgeDB.h measured an access violation without
// it on an OMIT_AUTOINIT build.
//
// Refuses a network location: a UNC path, or a drive letter Windows
// reports as DRIVE_REMOTE. SQLite's locks and WAL's shared memory are not
// reliable over a share, and a corrupt telemetry.db is the loss this
// phase exists to prevent. Refused means the store spools locally.
//
// Backup (owner-approved 2026-12-05): at a clean exit the app copies the
// database with SQLite's online backup API to a second drive (the data
// root, D on StarMachine), keeping the newest two. One drive kept forever
// is a single failure domain; this is the fallback.
// ============================================================

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include "TelemetryStore.h"
#include "SerDeleteGuard.h"

namespace raduk::core::telemetry {

namespace sq {
extern "C" {
    typedef struct sqlite3 sqlite3;
    typedef struct sqlite3_backup sqlite3_backup;
    typedef int  (*fn_initialize)(void);
    typedef int  (*fn_open_v2)(const char*, sqlite3**, int, const char*);
    typedef int  (*fn_close)(sqlite3*);
    typedef int  (*fn_exec)(sqlite3*, const char*, int (*)(void*, int, char**, char**), void*, char**);
    typedef void (*fn_free)(void*);
    typedef const char* (*fn_errmsg)(sqlite3*);
    typedef int  (*fn_busy_timeout)(sqlite3*, int);
    typedef sqlite3_backup* (*fn_backup_init)(sqlite3*, const char*, sqlite3*, const char*);
    typedef int  (*fn_backup_step)(sqlite3_backup*, int);
    typedef int  (*fn_backup_finish)(sqlite3_backup*);
}
inline constexpr int OPEN_READONLY  = 0x00000001;
inline constexpr int OPEN_READWRITE = 0x00000002;
inline constexpr int OPEN_CREATE    = 0x00000004;
inline constexpr int OPEN_FULLMUTEX = 0x00010000;
inline constexpr int DONE = 101;

struct Api {
    HMODULE dll = nullptr;
    fn_open_v2 open = nullptr; fn_close close = nullptr; fn_exec exec = nullptr;
    fn_free free_ = nullptr; fn_errmsg errmsg = nullptr; fn_busy_timeout busy = nullptr;
    fn_backup_init bInit = nullptr; fn_backup_step bStep = nullptr; fn_backup_finish bFinish = nullptr;
    bool ok = false;
};

// Loaded once per process, kept for its life.
inline Api& Load() {
    static Api a;
    static std::once_flag once;
    std::call_once(once, [] {
        a.dll = LoadLibraryA("sqlite3.dll");
        if (!a.dll) {
            char exe[MAX_PATH] = {};
            GetModuleFileNameA(nullptr, exe, MAX_PATH);
            std::string dir(exe);
            const size_t s = dir.rfind('\\');
            if (s != std::string::npos) dir.resize(s);
            a.dll = LoadLibraryA((dir + "\\sqlite3.dll").c_str());
        }
        if (!a.dll) return;
        auto init = (fn_initialize)GetProcAddress(a.dll, "sqlite3_initialize");
        a.open    = (fn_open_v2)GetProcAddress(a.dll, "sqlite3_open_v2");
        a.close   = (fn_close)GetProcAddress(a.dll, "sqlite3_close");
        a.exec    = (fn_exec)GetProcAddress(a.dll, "sqlite3_exec");
        a.free_   = (fn_free)GetProcAddress(a.dll, "sqlite3_free");
        a.errmsg  = (fn_errmsg)GetProcAddress(a.dll, "sqlite3_errmsg");
        a.busy    = (fn_busy_timeout)GetProcAddress(a.dll, "sqlite3_busy_timeout");
        a.bInit   = (fn_backup_init)GetProcAddress(a.dll, "sqlite3_backup_init");
        a.bStep   = (fn_backup_step)GetProcAddress(a.dll, "sqlite3_backup_step");
        a.bFinish = (fn_backup_finish)GetProcAddress(a.dll, "sqlite3_backup_finish");
        if (init && init() != 0) return;
        a.ok = a.open && a.close && a.exec && a.free_ && a.errmsg;
    });
    return a;
}
} // namespace sq

// True for a location SQLite must not be used on.
inline bool IsNetworkLocation(const std::string& path) {
    if (IsUncPath(path)) return true;
    if (path.size() >= 2 && path[1] == ':') {
        const char root[4] = { path[0], ':', '\\', 0 };
        return GetDriveTypeA(root) == DRIVE_REMOTE;
    }
    return false;
}

class SqliteBackend : public Backend {
public:
    explicit SqliteBackend(std::string dbPath) : m_path(std::move(dbPath)) {}
    ~SqliteBackend() override { Close(); }

    bool Open() override {
        if (m_db) return true;
        if (IsNetworkLocation(m_path)) { m_why = "a network location: spooling locally"; return false; }
        sq::Api& a = sq::Load();
        if (!a.ok) { m_why = "sqlite3.dll not found beside the exe"; return false; }
        std::error_code ec;
        const std::filesystem::path dir = std::filesystem::path(m_path).parent_path();
        if (!dir.empty()) std::filesystem::create_directories(dir, ec);
        if (a.open(m_path.c_str(), &m_db, sq::OPEN_READWRITE | sq::OPEN_CREATE | sq::OPEN_FULLMUTEX, nullptr) != 0) {
            m_why = m_db ? a.errmsg(m_db) : "open failed";
            if (m_db) { a.close(m_db); m_db = nullptr; }
            return false;
        }
        if (a.busy) a.busy(m_db, 5000);
        std::string why;
        if (!Exec(kOpenPragmas, why) || !Exec(kSchemaSql, why)) {
            m_why = why;
            a.close(m_db); m_db = nullptr;
            return false;
        }
        // Phase 196.1: bring an older database up to kSchemaVersion. No
        // version row: just created from kSchemaSql, already the newest.
        std::string ver;
        int from = 0;
        if (QueryText("SELECT value FROM meta WHERE key = 'schema_version';", ver) && !ver.empty())
            from = std::atoi(ver.c_str());
        const std::string mig = MigrationSql(from);
        if (!mig.empty() && !Exec(mig, why)) {
            std::string ignore;
            Exec("ROLLBACK;", ignore);
            m_why = "schema migration from " + std::to_string(from) + ": " + why;
            a.close(m_db); m_db = nullptr;
            return false;
        }
        return true;
    }
    bool IsOpen() const override { return m_db != nullptr; }
    bool Exec(const std::string& sql, std::string& why) override {
        if (!m_db) { why = "not open"; return false; }
        sq::Api& a = sq::Load();
        char* err = nullptr;
        const int rc = a.exec(m_db, sql.c_str(), nullptr, nullptr, &err);
        if (rc != 0) { why = err ? err : "sqlite error"; if (err) a.free_(err); return false; }
        return true;
    }
    void Close() override {
        if (m_db) { sq::Load().close(m_db); m_db = nullptr; }
    }
    // The first column of the first row, as text; false on an error.
    bool QueryText(const std::string& sql, std::string& out) {
        if (!m_db) return false;
        out.clear();
        char* err = nullptr;
        const int rc = sq::Load().exec(m_db, sql.c_str(),
            [](void* p, int n, char** vals, char**) -> int {
                if (n > 0 && vals[0]) *static_cast<std::string*>(p) = vals[0];
                return 0;
            }, &out, &err);
        if (err) sq::Load().free_(err);
        return rc == 0;
    }
    const std::string& Why() const { return m_why; }

private:
    std::string m_path;
    sq::sqlite3* m_db = nullptr;
    std::string m_why;
};

// telemetry.db to <backupDir>\telemetry_backup_1.db, the previous one moved
// to _2. Online: safe while another connection has the database open.
inline bool BackupDatabase(const std::string& dbPath, const std::string& backupDir, std::string& why) {
    sq::Api& a = sq::Load();
    if (!a.ok || !a.bInit || !a.bStep || !a.bFinish) { why = "sqlite3.dll has no backup API"; return false; }
    if (IsNetworkLocation(backupDir)) { why = "backup folder is a network location"; return false; }
    std::error_code ec;
    if (!std::filesystem::exists(dbPath, ec)) { why = "no database yet"; return false; }
    std::filesystem::create_directories(backupDir, ec);
    const std::filesystem::path d(backupDir);
    const auto b1 = d / "telemetry_backup_1.db", b2 = d / "telemetry_backup_2.db", tmp = d / "telemetry_backup_new.db";
    std::filesystem::remove(tmp, ec);
    sq::sqlite3 *src = nullptr, *dst = nullptr;
    if (a.open(dbPath.c_str(), &src, sq::OPEN_READWRITE, nullptr) != 0) { why = "could not open the database"; if (src) a.close(src); return false; }
    if (a.open(tmp.string().c_str(), &dst, sq::OPEN_READWRITE | sq::OPEN_CREATE, nullptr) != 0) {
        why = "could not create the backup"; a.close(src); if (dst) a.close(dst); return false;
    }
    bool ok = false;
    if (sq::sqlite3_backup* b = a.bInit(dst, "main", src, "main")) {
        ok = a.bStep(b, -1) == sq::DONE;
        a.bFinish(b);
    }
    if (!ok) why = a.errmsg(dst);
    a.close(dst); a.close(src);
    if (!ok) { std::filesystem::remove(tmp, ec); return false; }
    // Only now is the old backup rotated: a failed copy never costs one.
    std::filesystem::remove(b2, ec);
    if (std::filesystem::exists(b1, ec)) std::filesystem::rename(b1, b2, ec);
    std::filesystem::rename(tmp, b1, ec);
    if (ec) { why = "rename: " + ec.message(); return false; }
    return true;
}

// Phase 203.5: a read-only connection for a screen that reads the
// database (the SER delete screen) while the store's writer thread owns its
// own. WAL lets the two run side by side; a 5 s busy wait covers a
// checkpoint. Rows() is a telemetry::Query (core/SerDeleteGuard.h).
class SqliteReader {
public:
    explicit SqliteReader(std::string dbPath) : m_path(std::move(dbPath)) {}
    ~SqliteReader() { if (m_db) sq::Load().close(m_db); }
    SqliteReader(const SqliteReader&) = delete;
    SqliteReader& operator=(const SqliteReader&) = delete;

    bool Open(std::string& why) {
        if (m_db) return true;
        sq::Api& a = sq::Load();
        if (!a.ok) { why = "sqlite3.dll not found beside the exe"; return false; }
        if (a.open(m_path.c_str(), &m_db, sq::OPEN_READONLY | sq::OPEN_FULLMUTEX, nullptr) != 0) {
            why = m_db ? a.errmsg(m_db) : "open failed";
            if (m_db) { a.close(m_db); m_db = nullptr; }
            return false;
        }
        if (a.busy) a.busy(m_db, 5000);
        return true;
    }
    bool Rows(const std::string& sql, telemetry::Rows& out) {
        out.clear();
        if (!m_db) return false;
        char* err = nullptr;
        const int rc = sq::Load().exec(m_db, sql.c_str(),
            [](void* p, int n, char** vals, char**) -> int {
                auto& rows = *static_cast<telemetry::Rows*>(p);
                rows.emplace_back();
                for (int i = 0; i < n; ++i) rows.back().push_back(vals[i] ? vals[i] : "");
                return 0;
            }, &out, &err);
        if (err) sq::Load().free_(err);
        return rc == 0;
    }
    Query AsQuery() { return [this](const std::string& sql, telemetry::Rows& out) { return Rows(sql, out); }; }

private:
    std::string m_path;
    sq::sqlite3* m_db = nullptr;
};

} // namespace raduk::core::telemetry
