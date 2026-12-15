#pragma once
// ============================================================
// TelemetryStore.h -- phase 196.0: the queue, the writer, the spool
// ============================================================
//
// Features post records (core/Telemetry.h Emit); this store queues them
// and one writer thread commits a batch every couple of seconds. Nothing
// touches a disk on the thread that posted -- the capture thread least of
// all -- and a slow or sleeping drive costs a late batch, never a frame.
//
// When the database will not open (the S drive asleep or unplugged, a
// network path), records are appended to the spool, one SpoolLine each,
// in <spool dir>/spool_<session>.jsonl. The next time the database
// opens -- at the next batch, or the next launch -- every spool file is
// replayed into it in one transaction and then deleted. A torn last line
// (a power cut mid-write) is skipped and counted, never fatal.
//
// The backend is an interface so the bench tests drive the whole path
// with a fake: core/TelemetrySqlite.h is the real one (sqlite3.dll,
// loaded at run time like ObjectKnowledgeDB).
// ============================================================

#include "PixelSamples.h"
#include "SerRecord.h"
#include "SerDeleteGuard.h"
#include "Telemetry.h"

#include <atomic>
#include <condition_variable>
#include <deque>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <thread>

namespace raduk::core::telemetry {

class Backend {
public:
    virtual ~Backend() = default;
    // Opens (creating if need be) and applies the schema. False: spool.
    virtual bool Open() = 0;
    virtual bool IsOpen() const = 0;
    // Runs a script of statements; false if any failed. why: the error.
    virtual bool Exec(const std::string& sql, std::string& why) = 0;
    virtual void Close() = 0;
};

struct StoreStats {
    uint64_t posted = 0, committed = 0, spooled = 0, replayed = 0, bad = 0, dropped = 0;
    bool     open = false;
    std::string lastError;
};

class Store {
public:
    static constexpr size_t kMaxQueue = 200000;   // a sleeping drive for a long while
    static constexpr int    kBatchMs  = 2000;
    static constexpr int    kRetryOpenSec = 30;

    Store(std::unique_ptr<Backend> backend, std::string spoolDir, long long sessionId)
        : m_backend(std::move(backend)), m_spoolDir(std::move(spoolDir)), m_session(sessionId) {}
    ~Store() { Stop(); }

    // Never blocks on the disk. A queue past kMaxQueue drops the newest
    // and counts it: memory is not allowed to grow without end over a night.
    void Post(Record&& r) {
        {
            std::lock_guard<std::mutex> lk(m_mx);
            ++m_stats.posted;
            if (m_queue.size() >= kMaxQueue) { ++m_stats.dropped; return; }
            m_queue.push_back(std::move(r));
        }
        m_cv.notify_one();
    }

    void Start() {
        if (m_thread.joinable()) return;
        m_stop = false;
        m_thread = std::thread([this] { Loop(); });
    }

    // Drains what is queued (to the database or the spool) and closes.
    void Stop() {
        if (!m_thread.joinable()) return;
        {
            std::lock_guard<std::mutex> lk(m_mx);
            m_stop = true;
        }
        m_cv.notify_one();
        m_thread.join();
        if (m_backend) m_backend->Close();
    }

    // One pass without the thread: the tests, and Stop's last drain.
    void FlushNow() { Pass(); }
    // The next pass tries to open at once (the tests; a drive just plugged in).
    void RetryOpenNow() { m_nextOpenTry = {}; }

    StoreStats Stats() const { std::lock_guard<std::mutex> lk(m_mx); return m_stats; }

    std::string SpoolPath() const {
        return (std::filesystem::path(m_spoolDir) / ("spool_" + std::to_string(m_session) + ".jsonl")).string();
    }

private:
    void Loop() {
        for (;;) {
            bool stop;
            {
                std::unique_lock<std::mutex> lk(m_mx);
                m_cv.wait_for(lk, std::chrono::milliseconds(kBatchMs), [this] { return m_stop; });
                stop = m_stop;
            }
            Pass();
            if (stop) return;
        }
    }

    void Pass() {
        std::deque<Record> batch;
        {
            std::lock_guard<std::mutex> lk(m_mx);
            batch.swap(m_queue);
        }
        const auto now = std::chrono::steady_clock::now();
        bool open = m_backend->IsOpen();
        if (!open && now >= m_nextOpenTry) {
            open = m_backend->Open();
            // A missing drive is retried every 30 s, not every batch.
            if (!open) m_nextOpenTry = now + std::chrono::seconds(kRetryOpenSec);
        }
        if (!open) {
            if (!batch.empty()) Spool(batch);
            std::lock_guard<std::mutex> lk(m_mx);
            m_stats.open = false;
            return;
        }
        {
            std::lock_guard<std::mutex> lk(m_mx);
            m_stats.open = true;
        }
        ReplaySpools();
        if (batch.empty()) return;
        std::string sql = "BEGIN;\n";
        size_t n = 0;
        for (const Record& r : batch) {
            const std::string s = SqlFor(r);
            if (s.empty()) { std::lock_guard<std::mutex> lk(m_mx); ++m_stats.bad; continue; }
            sql += s; sql += '\n'; ++n;
        }
        sql += "COMMIT;";
        std::string why;
        if (n == 0) return;
        if (!m_backend->Exec(sql, why)) {
            // One bad row must not lose the batch: roll back, then try each
            // row alone, spooling none of them (a row SQLite refuses will
            // be refused again).
            std::string ignore;
            m_backend->Exec("ROLLBACK;", ignore);
            size_t ok = 0;
            for (const Record& r : batch) {
                const std::string s = SqlFor(r);
                if (s.empty()) continue;
                std::string w;
                if (m_backend->Exec(s, w)) ++ok;
                else {
                    std::lock_guard<std::mutex> lk(m_mx);
                    ++m_stats.bad;
                    m_stats.lastError = w;
                }
            }
            std::lock_guard<std::mutex> lk(m_mx);
            m_stats.committed += ok;
            m_stats.lastError = why;
            // The database may have gone away mid-batch (drive unplugged):
            // close so the next pass reopens or spools.
            if (ok == 0) { m_backend->Close(); }
            return;
        }
        std::lock_guard<std::mutex> lk(m_mx);
        m_stats.committed += n;
    }

public:
    // A record's SQL; a frame_file is read here, on the writer thread. A
    // quality file that is gone (or empty) is nothing to insert, not an
    // error: the run row still stands. Phase 203: a ser_file is the SER's
    // header and trailer, read here too (core/SerRecord.h). Phase 196.2: a
    // sample_file is the run's pixel samples, cut and written here
    // (core/PixelSamples.h), with a sample row for each file.
    static std::string SqlFor(const Record& r) {
        if (r.table == "ser_file") return SqlForSerFile(r);
        if (r.table == "sample_file") return SqlForSampleFile(r);
        if (r.table == "ser_deleted") return SqlForSerDeleted(r);   // phase 203.5
        if (r.table != "frame_file") return RecordSql(r);
        std::string run, path;
        for (auto& c : r.cols) {
            if (c.first == "run_file") run = c.second.s;
            if (c.first == "path") path = c.second.s;
        }
        if (run.empty() || path.empty()) return "";
        std::ifstream in(path, std::ios::binary);
        if (!in) return "SELECT 1;";
        std::string text((std::istreambuf_iterator<char>(in)), {});
        const std::string sql = FrameInsertSql(run, ParseQualityScores(text));
        return sql.empty() ? "SELECT 1;" : sql;
    }

private:
    void Spool(const std::deque<Record>& batch) {
        std::error_code ec;
        std::filesystem::create_directories(m_spoolDir, ec);
        std::ofstream f(SpoolPath(), std::ios::app | std::ios::binary);
        if (!f) {
            std::lock_guard<std::mutex> lk(m_mx);
            m_stats.dropped += batch.size();
            m_stats.lastError = "could not write the spool " + SpoolPath();
            return;
        }
        for (const Record& r : batch) f << SpoolLine(r) << '\n';
        std::lock_guard<std::mutex> lk(m_mx);
        m_stats.spooled += batch.size();
    }

    void ReplaySpools() {
        std::error_code ec;
        if (!std::filesystem::is_directory(m_spoolDir, ec)) return;
        std::vector<std::filesystem::path> files;
        for (auto& e : std::filesystem::directory_iterator(m_spoolDir, ec)) {
            const std::string n = e.path().filename().string();
            if (n.rfind("spool_", 0) == 0 && e.path().extension() == ".jsonl") files.push_back(e.path());
        }
        for (auto& p : files) {
            std::ifstream in(p, std::ios::binary);
            std::string line, sql = "BEGIN;\n";
            uint64_t good = 0, bad = 0;
            while (std::getline(in, line)) {
                if (!line.empty() && line.back() == '\r') line.pop_back();
                if (line.empty()) continue;
                Record r;
                std::string s;
                if (ParseSpoolLine(line, r) && !(s = SqlFor(r)).empty()) {
                    // A replayed row may already be in (a crash after commit,
                    // before delete): never fail the file for it.
                    if (r.conflict == OnConflict::Abort && s.rfind("INSERT INTO", 0) == 0)
                        s = "INSERT OR IGNORE INTO" + s.substr(11);
                    sql += s; sql += '\n'; ++good;
                } else ++bad;
            }
            in.close();
            sql += "COMMIT;";
            std::string why;
            if (good == 0 || m_backend->Exec(sql, why)) {
                std::filesystem::remove(p, ec);
                std::lock_guard<std::mutex> lk(m_mx);
                m_stats.replayed += good;
                m_stats.bad += bad;
            } else {
                std::string ignore;
                m_backend->Exec("ROLLBACK;", ignore);
                std::lock_guard<std::mutex> lk(m_mx);
                m_stats.lastError = "spool replay failed: " + why;
                return;   // keep the file; try again next pass
            }
        }
    }

    std::unique_ptr<Backend> m_backend;
    std::string m_spoolDir;
    long long m_session;
    mutable std::mutex m_mx;
    std::condition_variable m_cv;
    std::deque<Record> m_queue;
    StoreStats m_stats;
    bool m_stop = false;
    std::chrono::steady_clock::time_point m_nextOpenTry{};
    std::thread m_thread;
};

} // namespace raduk::core::telemetry
