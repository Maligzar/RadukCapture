#pragma once
// ============================================================
// DatabaseVaultWin.h -- phase 206.0: the real functions behind
// core/DatabaseVault.h
//
// SQLite comes from the sqlite3.dll the build ships (TelemetrySqlite.h
// loads it once); this adds only the three calls a snapshot needs:
// sqlite3_interrupt, so a cancel (a recording starting, the app closing)
// stops a VACUUM INTO or an integrity check within a fraction of a
// second, and nothing else new.
//
//   snapshot   VACUUM INTO on a READ-ONLY connection to telemetry.db. One
//              read transaction: consistent while the writer thread keeps
//              writing (WAL). Refuses a network target (SQLite on a share
//              is what TelemetrySqlite.h exists to avoid).
//   check      PRAGMA integrity_check on the closed copy, read only.
//   copy       CopyFileExW, unbuffered, with a progress routine that
//              returns PROGRESS_CANCEL on a cancel.
//   reachable  GetFileAttributesW on a thread of its own, waited on for at
//              most kReachMs: a share on a PC that is off can take a minute
//              to answer, and nothing here waits that long.
//
// Paths are UTF-8, as the rest of the app passes them to SQLite.
// ============================================================

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <chrono>
#include <condition_variable>
#include <filesystem>
#include <memory>
#include <mutex>
#include <thread>

#include "DatabaseVault.h"
#include "TelemetrySqlite.h"
#include "TextConv.h"

namespace raduk::core::vault {

inline constexpr int kReachMs = 8000;

namespace win {

typedef void (*fn_interrupt)(telemetry::sq::sqlite3*);

inline fn_interrupt Interrupt() {
    static fn_interrupt f = [] {
        telemetry::sq::Api& a = telemetry::sq::Load();
        return a.dll ? (fn_interrupt)GetProcAddress(a.dll, "sqlite3_interrupt") : nullptr;
    }();
    return f;
}

// Runs one statement on a connection, interrupting it when cancel is set.
// rows (optional) collects the first column of each row.
inline bool ExecInterruptible(telemetry::sq::sqlite3* db, const std::string& sql, const std::atomic<bool>& cancel,
                              std::vector<std::string>* rows, std::string& why) {
    telemetry::sq::Api& a = telemetry::sq::Load();
    std::atomic<bool> done{false};
    std::thread watch([&] {
        while (!done.load()) {
            if (cancel.load()) { if (Interrupt()) Interrupt()(db); return; }
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
    });
    char* err = nullptr;
    const int rc = a.exec(db, sql.c_str(),
        [](void* p, int n, char** vals, char**) -> int {
            if (p && n > 0) static_cast<std::vector<std::string>*>(p)->push_back(vals[0] ? vals[0] : "");
            return 0;
        }, rows, &err);
    done = true;
    watch.join();
    if (rc != 0) { why = err ? err : "sqlite error " + std::to_string(rc); if (err) a.free_(err); return false; }
    return true;
}

inline std::string Quote(const std::string& s) {
    std::string q = "'";
    for (char c : s) { if (c == '\'') q += '\''; q += c; }
    return q + "'";
}

inline std::wstring W(const std::string& s) { return ToWide(s); }

} // namespace win

inline long long WinFileSize(const std::string& path) {
    WIN32_FILE_ATTRIBUTE_DATA d{};
    if (!GetFileAttributesExW(win::W(path).c_str(), GetFileExInfoStandard, &d)) return -1;
    if (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) return -1;
    return ((long long)d.nFileSizeHigh << 32) | d.nFileSizeLow;
}

inline long long WinFreeBytes(const std::string& dir) {
    std::wstring w = win::W(dir);
    if (!w.empty() && w.back() != L'\\') w += L'\\';
    ULARGE_INTEGER freeToCaller{};
    if (!GetDiskFreeSpaceExW(w.c_str(), &freeToCaller, nullptr, nullptr)) return -1;
    return (long long)freeToCaller.QuadPart;
}

inline bool WinReachable(const std::string& dir, std::string& why) {
    struct Shared { std::mutex mx; std::condition_variable cv; bool done = false; bool ok = false; DWORD err = 0; };
    auto sh = std::make_shared<Shared>();
    const std::wstring w = win::W(dir);
    // Detached on purpose: if Windows takes a minute to give up on the
    // share, the thread finishes on its own and only touches `sh`.
    std::thread([sh, w] {
        const DWORD a = GetFileAttributesW(w.c_str());
        const DWORD e = a == INVALID_FILE_ATTRIBUTES ? GetLastError() : 0;
        std::lock_guard<std::mutex> lk(sh->mx);
        sh->ok = a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
        sh->err = e;
        sh->done = true;
        sh->cv.notify_all();
    }).detach();
    std::unique_lock<std::mutex> lk(sh->mx);
    if (!sh->cv.wait_for(lk, std::chrono::milliseconds(kReachMs), [&] { return sh->done; })) {
        why = "no answer in " + std::to_string(kReachMs / 1000) + " s";
        return false;
    }
    if (!sh->ok) why = sh->err ? "Windows error " + std::to_string(sh->err) : "not a folder";
    return sh->ok;
}

inline bool WinMakeDir(const std::string& dir, std::string& why) {
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(win::W(dir)), ec);
    if (std::filesystem::is_directory(std::filesystem::path(win::W(dir)), ec)) return true;
    why = ec ? ec.message() : "not a folder";
    return false;
}

inline bool WinSnapshot(const std::string& src, const std::string& dst, const std::atomic<bool>& cancel, std::string& why) {
    namespace sq = telemetry::sq;
    if (telemetry::IsNetworkLocation(dst)) { why = "the staging folder is on a network share"; return false; }
    sq::Api& a = sq::Load();
    if (!a.ok) { why = "sqlite3.dll not found beside the exe"; return false; }
    sq::sqlite3* db = nullptr;
    if (a.open(src.c_str(), &db, sq::OPEN_READONLY | sq::OPEN_FULLMUTEX, nullptr) != 0) {
        why = db ? a.errmsg(db) : "could not open telemetry.db";
        if (db) a.close(db);
        return false;
    }
    if (a.busy) a.busy(db, 10000);
    const bool ok = win::ExecInterruptible(db, "VACUUM INTO " + win::Quote(dst) + ";", cancel, nullptr, why);
    a.close(db);
    if (!ok || cancel.load()) return false;
    // The copy keeps telemetry.db's WAL flag. Made a plain rollback-journal
    // database, it stays one file: opening it to check it (or later, to
    // read it) leaves no -wal or -shm beside it. The app sets WAL again on
    // a database it opens, so a restored backup is no different.
    sq::sqlite3* out = nullptr;
    if (a.open(dst.c_str(), &out, sq::OPEN_READWRITE, nullptr) != 0) {
        why = out ? a.errmsg(out) : "could not open the copy";
        if (out) a.close(out);
        return false;
    }
    std::vector<std::string> mode;
    const bool set = win::ExecInterruptible(out, "PRAGMA journal_mode=DELETE;", cancel, &mode, why);
    a.close(out);
    if (!set) return false;
    if (mode.empty() || mode[0] != "delete") { why = "the copy would not leave WAL mode"; return false; }
    return true;
}

inline bool WinCheck(const std::string& path, const std::atomic<bool>& cancel, std::string& why) {
    namespace sq = telemetry::sq;
    sq::Api& a = sq::Load();
    if (!a.ok) { why = "sqlite3.dll not found beside the exe"; return false; }
    sq::sqlite3* db = nullptr;
    if (a.open(path.c_str(), &db, sq::OPEN_READONLY, nullptr) != 0) {
        why = db ? a.errmsg(db) : "could not open the copy";
        if (db) a.close(db);
        return false;
    }
    std::vector<std::string> rows;
    const bool ran = win::ExecInterruptible(db, "PRAGMA integrity_check;", cancel, &rows, why);
    a.close(db);
    if (!ran) return false;
    if (rows.size() == 1 && rows[0] == "ok") return true;
    why = rows.empty() ? "no answer" : rows[0];
    return false;
}

inline bool WinCopy(const std::string& src, const std::string& dst, const std::atomic<bool>& cancel,
                    const std::function<void(long long, long long)>& progress, std::string& why) {
    struct Ctx { const std::atomic<bool>* cancel; const std::function<void(long long, long long)>* progress; };
    Ctx ctx{&cancel, &progress};
    BOOL cancelFlag = FALSE;
    const BOOL ok = CopyFileExW(win::W(src).c_str(), win::W(dst).c_str(),
        [](LARGE_INTEGER total, LARGE_INTEGER done, LARGE_INTEGER, LARGE_INTEGER, DWORD, DWORD,
           HANDLE, HANDLE, LPVOID p) -> DWORD {
            auto* c = static_cast<Ctx*>(p);
            if (*c->progress) (*c->progress)(done.QuadPart, total.QuadPart);
            return c->cancel->load() ? PROGRESS_CANCEL : PROGRESS_CONTINUE;
        }, &ctx, &cancelFlag, COPY_FILE_FAIL_IF_EXISTS | COPY_FILE_NO_BUFFERING);
    if (ok) return true;
    const DWORD e = GetLastError();
    why = e == ERROR_REQUEST_ABORTED ? "cancelled" : "Windows error " + std::to_string(e);
    return false;
}

inline bool WinChecksum(const std::string& path, const std::atomic<bool>& cancel, uint64_t& out, std::string& why) {
    HANDLE h = CreateFileW(win::W(path).c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                           FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (h == INVALID_HANDLE_VALUE) { why = "Windows error " + std::to_string(GetLastError()); return false; }
    std::vector<unsigned char> buf(4u << 20);
    Checksum c;
    bool ok = true;
    for (;;) {
        if (cancel.load()) { ok = false; why = "cancelled"; break; }
        DWORD got = 0;
        if (!ReadFile(h, buf.data(), (DWORD)buf.size(), &got, nullptr)) {
            ok = false; why = "Windows error " + std::to_string(GetLastError()); break;
        }
        if (got == 0) break;
        c.Add(buf.data(), got);
    }
    CloseHandle(h);
    if (ok) out = c.Value();
    return ok;
}

inline bool WinRename(const std::string& from, const std::string& to, std::string& why) {
    if (MoveFileExW(win::W(from).c_str(), win::W(to).c_str(), MOVEFILE_WRITE_THROUGH)) return true;
    why = "Windows error " + std::to_string(GetLastError());
    return false;
}

inline bool WinRemove(const std::string& path) { return DeleteFileW(win::W(path).c_str()) != 0; }

inline std::vector<std::string> WinList(const std::string& dir) {
    std::vector<std::string> out;
    WIN32_FIND_DATAW fd{};
    HANDLE h = FindFirstFileW(win::W(JoinPath(dir, "*")).c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return out;
    do {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) out.push_back(ToUtf8(fd.cFileName));
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return out;
}

inline std::string WinStamp() {
    SYSTEMTIME t{};
    GetLocalTime(&t);
    char b[32];
    snprintf(b, sizeof(b), "%04u%02u%02u_%02u%02u%02u", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
    return b;
}

inline Io WindowsIo() {
    Io io;
    io.fileSize  = WinFileSize;
    io.freeBytes = WinFreeBytes;
    io.reachable = WinReachable;
    io.makeDir   = WinMakeDir;
    io.snapshot  = WinSnapshot;
    io.check     = WinCheck;
    io.copy      = WinCopy;
    io.checksum  = WinChecksum;
    io.rename    = WinRename;
    io.remove    = WinRemove;
    io.list      = WinList;
    io.stamp     = WinStamp;
    return io;
}

} // namespace raduk::core::vault
