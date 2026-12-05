// ============================================================
//  Phase 196.0: the telemetry database (src/core/Telemetry.h,
//  TelemetryStore.h, TelemetryRecords.h)
//
//    1. Values: NaN and infinity are NULL; -1 "not known" is NULL.
//    2. SQL: quotes doubled, NUL dropped, an unsafe name refused.
//    3. Conflict modes and the session_end UPDATE.
//    4. The spool line round-trips every kind, escapes included; a torn
//       or hostile line is refused.
//    5. The site is stripped from the observation text.
//    6. Builders: run, drop ledger, seeing hour, RUNS baseline.
//    7. The sink: no-op with nothing installed; Emit reaches the store.
//    8. The store: commits in one transaction; with the database away it
//       spools, and replays the spool once the database is back.
//    9. A batch with one bad row keeps the good rows.
//   10. The open is retried only every 30 s while the drive is away.
//   11. UNC paths are refused.
//   12. With RADUK_TEST_SQLITE (a Linux bench with libsqlite3): the real
//       schema applies, rows land, a replayed spool does not duplicate.
// ============================================================

#include "core/TelemetryRecords.h"
#include "core/TelemetryStore.h"

#include <cstdio>
#include <string>

#ifdef RADUK_TEST_SQLITE
#include <sqlite3.h>
#endif

using namespace raduk::core;
using namespace raduk::core::telemetry;

static int g_fail = 0;
static void Check(bool ok, const std::string& what, const std::string& detail = "") {
    printf("  [%s] %-60s %s\n", ok ? "PASS" : "FAIL", what.c_str(), detail.c_str());
    if (!ok) g_fail++;
}

// A backend that records what it was asked to run.
struct FakeBackend : Backend {
    bool available = true, open = false;
    int opens = 0;
    std::vector<std::string> scripts;
    std::string failIfContains;   // Exec fails on any script containing this
    bool Open() override { ++opens; open = available; return open; }
    bool IsOpen() const override { return open; }
    bool Exec(const std::string& sql, std::string& why) override {
        if (!available) { open = false; why = "gone"; return false; }
        if (!failIfContains.empty() && sql.find(failIfContains) != std::string::npos) { why = "refused"; return false; }
        scripts.push_back(sql);
        return true;
    }
    void Close() override { open = false; }
};

static size_t Count(const std::vector<std::string>& v, const std::string& needle) {
    size_t n = 0;
    for (auto& s : v) for (size_t p = s.find(needle); p != std::string::npos; p = s.find(needle, p + 1)) ++n;
    return n;
}

static std::string TempDir(const char* leaf) {
    auto p = std::filesystem::temp_directory_path() / (std::string("raduk_tel_") + leaf);
    std::error_code ec;
    std::filesystem::remove_all(p, ec);
    std::filesystem::create_directories(p, ec);
    return p.string();
}

static Record Simple(const std::string& target, double v) {
    Record r;
    r.table = "seeing";
    r.Set("target", Value::T(target)).Set("measured_median", Value::R(v)).Set("samples", Value::I(3));
    return r;
}

int main() {
    printf("Telemetry database (phase 196.0)\n");

    // 1 ─ values
    Check(Value::R(NAN).kind == Value::Null && Value::R(INFINITY).kind == Value::Null, "NaN and inf are NULL");
    Check(Value::IKnown(-1).kind == Value::Null && Value::IKnown(0).kind == Value::Int, "-1 is not known; 0 is a value");

    // 2 ─ SQL
    Check(SqlQuote("O'Brien") == "'O''Brien'", "quote doubled", SqlQuote("O'Brien"));
    Check(SqlQuote(std::string("a\0b", 3)) == "'ab'", "NUL dropped");
    {
        Record r; r.table = "seeing"; r.Set("x; DROP TABLE run", Value::I(1));
        Check(InsertSql(r).empty(), "unsafe column name refused");
        Record t; t.table = "Seeing"; t.Set("x", Value::I(1));
        Check(InsertSql(t).empty(), "upper-case table refused");
    }
    {
        Record r = Simple("Jupiter", 7.25);
        Check(InsertSql(r) == "INSERT INTO seeing (target, measured_median, samples) VALUES ('Jupiter', 7.25, 3);",
              "insert text", InsertSql(r));
    }

    // 3 ─ conflict modes, session end
    {
        Record r = Simple("Mars", 1); r.conflict = OnConflict::Ignore;
        Check(InsertSql(r).rfind("INSERT OR IGNORE INTO seeing", 0) == 0, "OR IGNORE");
        r.conflict = OnConflict::Replace;
        Check(InsertSql(r).rfind("INSERT OR REPLACE INTO seeing", 0) == 0, "OR REPLACE");
        Check(RecordSql(SessionEnd(17, 99)) == "UPDATE session SET end_utc_ms = 99 WHERE id = 17;", "session end UPDATE");
        Check(RecordSql(SessionEnd(0, 99)).empty(), "session end without a session: nothing");
    }

    // 4 ─ spool round trip
    {
        Record r;
        r.table = "run"; r.conflict = OnConflict::Replace;
        r.Set("file", Value::T("Jup \"x\"\\y\n\tz\x01.ser")).Set("frames", Value::I(-5))
         .Set("gain", Value::R(250.0)).Set("exposure_ms", Value::R(4.125e-3)).Set("alt_deg", Value::N());
        const std::string line = SpoolLine(r);
        Record b;
        const bool ok = ParseSpoolLine(line, b);
        bool same = ok && b.table == r.table && b.conflict == r.conflict && b.cols.size() == r.cols.size();
        for (size_t k = 0; same && k < r.cols.size(); ++k) {
            const Value &x = r.cols[k].second, &y = b.cols[k].second;
            same = r.cols[k].first == b.cols[k].first && x.kind == y.kind && x.i == y.i && x.r == y.r && x.s == y.s;
        }
        Check(same, "spool line round-trips (escapes, ints, reals, null)", line);
        Check(line.find('\n') == std::string::npos, "spool line is one line");
        Check(!ParseSpoolLine(line.substr(0, line.size() - 3), b), "torn line refused");
        Check(!ParseSpoolLine("{\"t\":\"run;DROP\",\"m\":\"a\",\"c\":{}}", b), "unsafe table in spool refused");
        Check(!ParseSpoolLine("{\"t\":\"run\",\"m\":\"a\",\"c\":{\"x\":1}} trailing", b), "trailing junk refused");
        Check(ParseSpoolLine(SpoolLine(SessionEnd(5, 6)), b) && RecordSql(b) == RecordSql(SessionEnd(5, 6)),
              "session end survives the spool");
    }

    // 5 ─ site stripped
    {
        const std::string t = "file = a.ser\nsite_lat_deg = 47.1234\nsite_lon_deg = -122.5\ntarget = Jupiter\n";
        const std::string s = StripSite(t);
        Check(s.find("site_") == std::string::npos && s.find("target = Jupiter") != std::string::npos &&
              s.find("file = a.ser") != std::string::npos, "site lines removed, the rest kept", s);
    }

    // 6 ─ builders
    {
        ObservationRecord o;
        o.file = "2026-12-04-0412_Jupiter.ser"; o.target = "Jupiter"; o.startUnix = 1764822720; o.endUnix = 1764822780;
        o.frames = 9000; o.exposureMs = 5.0; o.gain = 300; o.focuserPos = 168893; o.altDeg = 52.5;
        o.siteLatDeg = 47.0; o.siteLonDeg = -122.0;
        const std::string sql = InsertSql(RunRow(o, SerializeObservation(o), 123));
        Check(sql.rfind("INSERT OR REPLACE INTO run", 0) == 0 && sql.find("'Jupiter'") != std::string::npos &&
              sql.find("1764822720000") != std::string::npos && sql.find("168893") != std::string::npos,
              "run row from the observation record");
        Check(sql.find("site_lat") == std::string::npos && sql.find("47.0000") == std::string::npos, "run row carries no site");
        Check(sql.find("focuser_temp_c") != std::string::npos && sql.find("NULL") != std::string::npos,
              "unknown focuser temperature is NULL");

        DropReport d; d.framesWritten = 9000; d.droppedSdk = 3; d.haveTiming = true; d.medianIntervalMs = 5.1;
        d.gaps = 2; d.impliedMissing = 4; d.unexplained = 1; d.exposureLimited = true;
        const std::string ds = InsertSql(DropRow(o.file, "ZWO ASI678MC", d, 123));
        Check(ds.find("drop_ledger") != std::string::npos && ds.find("9000, 3") != std::string::npos &&
              ds.find("5.0999999999999996") != std::string::npos, "drop ledger row", ds);
        DropReport few; few.framesWritten = 2;
        Check(InsertSql(DropRow("x.ser", "", few, 0)).find("NULL, NULL, NULL, NULL") != std::string::npos,
              "too few frames to time: timing columns NULL");

        SeeingTally tally;
        tally.Forecast({3, 150, -1});
        tally.Measured(4.0, "Saturn"); tally.Measured(6.0, "Saturn"); tally.Measured(5.0, "Saturn");
        const auto sum = tally.Peek();
        Check(sum.samples == 3 && sum.median == 5.0 && sum.best == 6.0 && sum.target == "Saturn", "tally peek");
        const std::string ss = InsertSql(SeeingRow(sum, 1000, 3600, 9));
        Check(ss.find("'Saturn', 3600, 5, 6, 3, 3, 150, NULL") != std::string::npos, "seeing row", ss);
        tally.TakeLine(10);
        Check(std::isnan(tally.Peek().median), "peek after TakeLine: empty hour");

        RunsBaseline b; b.set = true; b.target = "Mars";
        b.at.focusPos = 1000; b.at.sharpPct = 55; b.at.gain = 200; b.at.targetSeen = false;
        const std::string bs = InsertSql(BaselineRow(b, 5, 9));
        Check(bs.find("runs_baseline") != std::string::npos && bs.find("'Mars', 1000, 55") != std::string::npos &&
              bs.find("200, 'app'") != std::string::npos, "RUNS baseline row", bs);
    }

    // 7 ─ the sink
    {
        Emit(Simple("nobody", 1));   // nothing installed: must not crash
        Check(true, "Emit with no sink is a no-op");
        std::vector<Record> got;
        InstallSink([&](Record&& r) { got.push_back(std::move(r)); });
        Emit(Simple("Venus", 2));
        InstallSink(nullptr);
        Emit(Simple("after", 3));
        Check(got.size() == 1 && got[0].cols[0].second.s == "Venus", "Emit reaches the installed sink, and stops after");
    }

    // 8 ─ store: commit, spool, replay
    {
        const std::string spool = TempDir("spool");
        auto fb = std::make_unique<FakeBackend>();
        FakeBackend* f = fb.get();
        Store st(std::move(fb), spool, 42);
        st.Post(Simple("A", 1)); st.Post(Simple("B", 2));
        st.FlushNow();
        Check(f->scripts.size() == 1 && f->scripts[0].rfind("BEGIN;", 0) == 0 && Count(f->scripts, "INSERT INTO seeing") == 2,
              "two rows, one transaction");
        Check(st.Stats().committed == 2 && st.Stats().open, "stats: 2 committed");

        f->available = false; f->open = false;
        st.Post(Simple("C", 3)); st.Post(SessionEnd(42, 7));
        st.RetryOpenNow();
        st.FlushNow();
        Check(std::filesystem::exists(st.SpoolPath()) && st.Stats().spooled == 2, "database away: spooled");

        f->available = true;
        st.RetryOpenNow();
        st.FlushNow();
        Check(!std::filesystem::exists(st.SpoolPath()) && st.Stats().replayed == 2, "database back: spool replayed and removed");
        Check(Count(f->scripts, "INSERT OR IGNORE INTO seeing") == 1 && Count(f->scripts, "UPDATE session") == 1,
              "replayed inserts are OR IGNORE; the session end kept");

        // A torn last line from a power cut.
        {
            std::ofstream out(st.SpoolPath(), std::ios::binary);
            out << SpoolLine(Simple("D", 4)) << "\n" << "{\"t\":\"seeing\",\"m\":\"a\",\"c\":{\"tar";
        }
        st.FlushNow();
        Check(!std::filesystem::exists(st.SpoolPath()) && st.Stats().bad == 1 && Count(f->scripts, "'D'") == 1,
              "torn line skipped and counted, the rest replayed");
    }

    // 9 ─ one bad row
    {
        auto fb = std::make_unique<FakeBackend>();
        FakeBackend* f = fb.get();
        f->failIfContains = "'BAD'";
        Store st(std::move(fb), TempDir("bad"), 1);
        st.Post(Simple("good1", 1)); st.Post(Simple("BAD", 2)); st.Post(Simple("good2", 3));
        st.FlushNow();
        Check(st.Stats().committed == 2 && st.Stats().bad == 1, "bad row alone is lost; good rows kept",
              std::to_string(st.Stats().committed));
    }

    // 10 ─ open retry throttle
    {
        auto fb = std::make_unique<FakeBackend>();
        FakeBackend* f = fb.get();
        f->available = false;
        Store st(std::move(fb), TempDir("retry"), 2);
        for (int k = 0; k < 5; ++k) { st.Post(Simple("x", k)); st.FlushNow(); }
        Check(f->opens == 1 && st.Stats().spooled == 5, "drive away: one open attempt, every row spooled",
              std::to_string(f->opens));
    }

    // 11 ─ UNC
    Check(IsUncPath("\\\\nas\\astro") && IsUncPath("//nas/astro") && !IsUncPath("S:\\telemetry"), "UNC refused, drive letter allowed");

    // 12 ─ the threaded path end to end (fake)
    {
        auto fb = std::make_unique<FakeBackend>();
        FakeBackend* f = fb.get();
        {
            Store st(std::move(fb), TempDir("thread"), 3);
            st.Start();
            for (int k = 0; k < 100; ++k) st.Post(Simple("t", k));
            st.Stop();
            Check(st.Stats().committed == 100, "thread: Stop drains everything", std::to_string(st.Stats().committed));
        }
        (void)f;
    }

#ifdef RADUK_TEST_SQLITE
    {
        struct RealBackend : Backend {
            std::string path; sqlite3* db = nullptr;
            bool Open() override {
                if (db) return true;
                if (sqlite3_open(path.c_str(), &db) != 0) return false;
                std::string w;
                return Exec(kOpenPragmas, w) && Exec(kSchemaSql, w);
            }
            bool IsOpen() const override { return db != nullptr; }
            bool Exec(const std::string& s, std::string& why) override {
                char* e = nullptr;
                if (sqlite3_exec(db, s.c_str(), nullptr, nullptr, &e) != 0) { why = e ? e : "?"; sqlite3_free(e); return false; }
                return true;
            }
            void Close() override { if (db) sqlite3_close(db); db = nullptr; }
        };
        const std::string dir = TempDir("real");
        auto rb = std::make_unique<RealBackend>();
        rb->path = dir + "/telemetry.db";
        const std::string dbPath = rb->path;
        {
            Store st(std::move(rb), dir + "/spool", 77);
            ObservationRecord o; o.file = "x.ser"; o.target = "Jupiter"; o.frames = 10;
            st.Post(SessionStart(77, "3.3.145", "sky"));
            st.Post(RunRow(o, SerializeObservation(o), 77));
            st.Post(RunRow(o, SerializeObservation(o), 77));   // replace, not a duplicate
            st.Post(DropRow("x.ser", "cam", DropReport{}, 77));
            st.Post(Simple("Jupiter", 5));
            st.Post(SessionEnd(77, 88));
            st.FlushNow();
            Check(st.Stats().committed == 6 && st.Stats().bad == 0, "real sqlite: schema applies, rows commit",
                  st.Stats().lastError);
            // Spool a row that is already in, then replay it.
            {
                std::filesystem::create_directories(dir + "/spool");
                std::ofstream out(st.SpoolPath(), std::ios::binary);
                Record dup = DropRow("x.ser", "cam", DropReport{}, 77);
                dup.conflict = OnConflict::Abort;
                out << SpoolLine(dup) << "\n";
            }
            st.FlushNow();
            Check(st.Stats().lastError.empty(), "real sqlite: duplicate in a replayed spool does not fail it",
                  st.Stats().lastError);
            st.Stop();
        }
        sqlite3* db = nullptr;
        sqlite3_open(dbPath.c_str(), &db);
        auto one = [&](const char* q) {
            sqlite3_stmt* s = nullptr; long long v = -1;
            if (sqlite3_prepare_v2(db, q, -1, &s, nullptr) == 0 && sqlite3_step(s) == SQLITE_ROW) v = sqlite3_column_int64(s, 0);
            sqlite3_finalize(s); return v;
        };
        Check(one("SELECT COUNT(*) FROM run") == 1 && one("SELECT frames FROM run") == 10, "real sqlite: one run row");
        Check(one("SELECT end_utc_ms FROM session WHERE id = 77") == 88, "real sqlite: session end applied");
        Check(one("SELECT COUNT(*) FROM drop_ledger") == 1, "real sqlite: drop ledger once");
        sqlite3_close(db);
    }
#endif

    printf("%s (%d failure%s)\n", g_fail ? "FAILED" : "ALL PASSED", g_fail, g_fail == 1 ? "" : "s");
    return g_fail ? 1 : 0;
}
