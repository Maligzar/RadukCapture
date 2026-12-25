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
//   Phase 196.1:
//   13. Migration SQL: fresh, from version 1, nothing at the newest.
//   14. Quality scores parsed; frames inserted in chunks of kFrameChunk;
//       a frame_file record expands on the writer thread.
//   15. Builders: lock event, lock sample, pointing (site out), focus
//       sweep and followup, EAF move, mount command, temperature.
//   16. Which mount commands are kept: polls only when slow or failed.
//   17. Every: one sample a period.
//   18. With RADUK_TEST_SQLITE: a version 1 database migrates and keeps
//       its rows; 2,500 frames land from a quality file.
//   Phase 203 (core/SerRecord.h):
//   19. SER ticks, percentiles, gaps and the best second: the same numbers
//       as tools/ser_record.py --self-test.
//   19b. The end-of-run hook posts a ser_file only for a .ser.
//   20. A ser_file record expands on the writer thread from a SER on disk:
//       a closed one is complete, an unclosed one is not, a gone one is
//       nothing; the record survives the spool.
//   21. With RADUK_TEST_SQLITE: a version 6 database migrates to 7 and
//       keeps its rows; a SER's record lands through the store.
//   Phase 203.5 (core/SerDeleteGuard.h):
//   22. Why a SER is held, in tools/ser_record.py's words and order; the
//       delete re-checks first, refuses a drive with no Recycle Bin
//       without the owner's word, and records only a file that is gone.
//   25. Phase 205.0b: the context's seeing goes stale after 10 s; the lock
//       context rows (seeing every sample, the rest on a change or once a
//       minute); lock_event carries the target.
//   23. With RADUK_TEST_SQLITE: the guard reads a real database (machine
//       name in any case), clears one SER, and its delete lands as
//       run.raw_deleted and a `deleted` tag.
// ============================================================

#include "core/SerRecord.h"
#include "core/SerDeleteGuard.h"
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

// A synthetic SER, as tools/ser_record.py's write_test_ser: 4x2 RGGB 8-bit,
// frame i filled with i, stamps every intervalMs from startMs, one interval
// three times as long after frame skipAfter.
static void WriteTestSer(const std::string& path, int frames, bool trailer, int headerCount,
                         long long startMs = 1765584000000LL, int skipAfter = -1, double intervalMs = 10.0) {
    uint8_t h[178] = {};
    memcpy(h, "LUCAM-RECORDER", 14);
    const int32_t v[7] = { 0, 8, 0, 4, 2, 8, headerCount };
    memcpy(h + 14, v, sizeof v);
    memcpy(h + 42, "Observer", 8);
    memcpy(h + 82, "ZWO ASI678MC   ", 15);
    memcpy(h + 122, "C8 SCT ", 7);
    const long long t0 = kSerTicksAtUnixEpoch + startMs * 10000;
    memcpy(h + 162, &t0, 8);
    memcpy(h + 170, &t0, 8);
    std::ofstream f(path, std::ios::binary);
    f.write((const char*)h, sizeof h);
    for (int i = 0; i < frames; ++i) { std::string px(8, (char)i); f.write(px.data(), px.size()); }
    if (trailer) {
        long long t = t0;
        for (int i = 0; i < frames; ++i) {
            f.write((const char*)&t, 8);
            t += (long long)(intervalMs * 10000) * (i == skipAfter ? 3 : 1);
        }
    }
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

    // 13 ─ migration SQL
    {
        const std::string fresh = MigrationSql(0);
        Check(fresh.find("ALTER") == std::string::npos && fresh.find("'schema_version', '" + std::to_string(kSchemaVersion) + "'") != std::string::npos,
              "fresh database: version written, no ALTER");
        const std::string v1 = MigrationSql(1);
        Check(v1.find("ALTER TABLE eaf_move ADD COLUMN result TEXT") != std::string::npos &&
              v1.rfind("BEGIN;", 0) == 0 && v1.find("COMMIT;") != std::string::npos, "version 1: ALTERs in one transaction");
        Check(MigrationSql(kSchemaVersion).empty() && MigrationSql(kSchemaVersion + 1).empty(), "newest: nothing to do");
        // 224.0 (src/core/SCHEMA-CHANGES.md): one migration for each version
        // from 2 to kSchemaVersion, in order, none missing, none past it.
        {
            int expect = 2;
            bool ordered = true;
            for (const Migration& m : kMigrations) { if (m.to != expect) ordered = false; ++expect; }
            Check(ordered && expect - 1 == kSchemaVersion,
                  "a migration for every version 2.." + std::to_string(kSchemaVersion) + ", in order, no gap",
                  std::to_string(expect - 2) + " migrations");
        }
        // 197.0: a 196.1 database (version 2) gets the USB tables and nothing else.
        const std::string v2 = MigrationSql(2);
        Check(v2.find("usb_device") != std::string::npos && v2.find("usb_event") != std::string::npos &&
              v2.find("ALTER TABLE eaf_move") == std::string::npos, "version 2: the USB tables only");
        // 198.3: a 197.0 database (version 3) gets the focus tables and nothing else.
        const std::string v3 = MigrationSql(3);
        Check(v3.find("focus_point") != std::string::npos && v3.find("focus_decision") != std::string::npos &&
              v3.find("usb_device") == std::string::npos, "version 3: the focus tables only");
        // 199.1: a 198.3 database (version 4) gets the mount move table and nothing else.
        const std::string v4 = MigrationSql(4);
        Check(v4.find("mount_move") != std::string::npos && v4.find("focus_point") == std::string::npos,
              "version 4: the mount move table only");
    }

    // 14 ─ frames
    {
        const auto v = ParseQualityScores("# header\n# Frames: 3\n51.5\r\n  60.25\n\nx\n44\n");
        Check(v.size() == 3 && v[0] == 51.5 && v[1] == 60.25 && v[2] == 44.0, "quality scores parsed, comments and junk skipped");
        std::vector<double> many(2500, 1.0);
        const std::string sql = FrameInsertSql("a'b.ser", many);
        Check(Count({sql}, "INSERT OR REPLACE INTO frame") == 3 && sql.find("('a''b.ser', 2499, 1)") != std::string::npos,
              "2,500 frames: three statements, last index 2499, name quoted");
        Check(FrameInsertSql("x", {}).empty(), "no scores: nothing");

        const std::string dir = TempDir("frames");
        const std::string q = dir + "/run_quality.txt";
        { std::ofstream(q) << "# q\n10\n20\n30\n"; }
        auto fb = std::make_unique<FakeBackend>();
        FakeBackend* f = fb.get();
        Store st(std::move(fb), dir + "/spool", 5);
        st.Post(FrameFile("run.ser", q));
        st.Post(FrameFile("gone.ser", dir + "/missing_quality.txt"));
        st.FlushNow();
        Check(Count(f->scripts, "('run.ser', 2, 30)") == 1 && st.Stats().bad == 0,
              "frame_file read on the writer thread; a missing file is not an error");
        // Through the spool too: the path travels, the file is read on replay.
        f->available = false; f->open = false;
        st.Post(FrameFile("run.ser", q));
        st.RetryOpenNow(); st.FlushNow();
        f->available = true; st.RetryOpenNow(); st.FlushNow();
        Check(Count(f->scripts, "('run.ser', 0, 10)") == 2, "frame_file survives the spool");
    }

    // 15 ─ builders
    {
        const std::string le = InsertSql(LockEventRow("lost", "holding the tracking rates", "", 9, 1));
        Check(le.find("'lost', 'holding the tracking rates', NULL, 'app'") != std::string::npos, "lock event row", le);
        const std::string ts = InsertSql(TrackSampleRow("locked", 320, 240, 3, 4, 0.2, 50, NAN, 9, 1));
        Check(ts.find("'locked', 320, 240, 3, 4, 1, 0.20000000000000001, 50, NULL") != std::string::npos,
              "lock sample: error 5 px x 0.2\"/px = 1\"", ts);

        PointingRecord p; p.kind = "locked"; p.target = "Saturn"; p.utc = "2026-11-21T05:00:00Z";
        p.latDeg = 47.1234; p.lonDeg = -122.4321; p.appAlt = 40; p.mountAlt = 41; p.appAz = 180; p.mountAz = 181;
        const std::string ps = InsertSql(PointingRow(p, 1));
        Check(ps.rfind("INSERT OR IGNORE INTO pointing", 0) == 0 && ps.find("1795237200000") != std::string::npos &&
              ps.find("lat_deg") == std::string::npos && ps.find("47.12") == std::string::npos &&
              ps.find("\"kind\": \"locked\"") != std::string::npos, "pointing row: time, kind, no site", ps);

        focushist::Sweep sw; sw.id = "s1"; sw.unixSec = 100; sw.at.target = "Jupiter"; sw.start = 160000; sw.result = 165984;
        sw.success = true; sw.at.focuserTempC = 4.5;
        const std::string fs = InsertSql(FocusSweepRow(sw, "{}", 1));
        Check(fs.find("'s1', 1, 'sky', 100000, 'Jupiter'") != std::string::npos && fs.find("160000, 165984, 1, 4.5") != std::string::npos,
              "focus sweep row", fs);
        {   // 198.3
            FocusPointIn fp; fp.refineId = "s1"; fp.target = "Saturn"; fp.pos = 166132; fp.offset = 132; fp.dir = 1;
            fp.exposureMs = 12.5; fp.gain = 300; fp.peak = 190; fp.score = 0.25; fp.spread = 0.01; fp.snr = 25;
            fp.weight = 1e4; fp.frames = 30; fp.spikes = 1; fp.kept = false; fp.why = "the light changed";
            const std::string ps2 = InsertSql(FocusPointRow(fp, 100000, 1));
            Check(ps2.rfind("INSERT INTO focus_point", 0) == 0 && ps2.find("'s1', 'Saturn', 166132, 132, 1, 12.5, 300") != std::string::npos &&
                  ps2.find("30, 1, 0, 'the light changed'") != std::string::npos, "focus point row", ps2);
            FocusDecisionIn fd; fd.refineId = "s1"; fd.kind = "keep"; fd.posBefore = 166000; fd.posAfter = 166020;
            fd.zoneSteps = 66; fd.zoneSource = "mechanics"; fd.decision = "micro"; fd.predicted = 18.5;
            const std::string ds = InsertSql(FocusDecisionRow(fd, 100000, 1));
            Check(ds.find("'s1', NULL, 'keep', 166000, 166020, NULL, 66, 'mechanics'") != std::string::npos &&
                  ds.find("18.5") != std::string::npos && ds.find("'micro', NULL") != std::string::npos, "focus decision row", ds);
        }
        {   // 199.1
            MountMoveIn mm; mm.kind = "move"; mm.cause = "goto"; mm.frame = "encoder"; mm.startUtcMs = 99000;
            mm.fromAz = 100; mm.fromAlt = 30; mm.toAz = 460.5; mm.toAlt = 45; mm.homeAz = 0; mm.homeAlt = 0;
            mm.homeSource = "quick-align";
            const std::string ms = InsertSql(MountMoveRow(mm, 100000, 1));
            Check(ms.rfind("INSERT INTO mount_move", 0) == 0 &&
                  ms.find("100000, 'move', 'goto', 'encoder', 99000, 100, 30, 460.5, 45, 0, 0, 'quick-align', NULL, NULL, NULL, 'app'") != std::string::npos,
                  "mount move row: past 360 kept, unknowns NULL", ms);
            MountMoveIn hc; hc.kind = "move"; hc.frame = "altaz"; hc.fromAz = 1; hc.toAz = 2; hc.fromAlt = 0; hc.toAlt = 0;
            Check(InsertSql(MountMoveRow(hc, 100000, 1)).find("'move', NULL, 'altaz', NULL") != std::string::npos,
                  "a move with no cause: the hand control's, NULL");
        }
        {   // 2026-12-19: an ALIGN's point
            AlignPointIn a; a.target = "Uranus"; a.kind = "align"; a.mode = "model"; a.outcome = "added";
            a.trueAlt = 60.0; a.trueAz = 110.0; a.hcAlt = 59.5; a.hcAz = 110.0;
            a.modelPoints = 1; a.modelTerms = 2; a.modelRmsArcmin = 0;
            const std::string as = InsertSql(AlignPointRow(a, 100000, 1));
            Check(as.rfind("INSERT INTO align_point", 0) == 0 && as.find("'Uranus', 'align', 'model', 'added'") != std::string::npos &&
                  as.find(", 30, 0, 30, NULL, 1, 2, 0, NULL, 'app'") != std::string::npos,
                  "align point row: 30' low, nothing in az, no frame check, model figures", as);
            AlignPointIn n; n.kind = "align"; n.mode = "sync"; n.outcome = "sync_refused"; n.trueAlt = 50; n.trueAz = 10;
            Check(InsertSql(AlignPointRow(n, 100000, 1)).find("NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, 'app'") != std::string::npos,
                  "align point with no mount position: no offset, no model, NULL");
            AlignPointIn w; w.kind = "align"; w.mode = "model"; w.outcome = "added";
            w.trueAlt = 0; w.trueAz = 359.5; w.hcAlt = 0; w.hcAz = 0.5;
            Check(InsertSql(AlignPointRow(w, 100000, 1)).find(", 0, -60, 60,") != std::string::npos,
                  "align point across north: one degree, the short way");
        }
        focushist::Followup fu; fu.sweepId = "s1"; fu.sweepUnix = 100; fu.sweepResult = 165984;
        Check(InsertSql(FocusFollowupRow(fu, "{}")).find("'s1', 100000, 165984") != std::string::npos, "followup: no rests, settled = result");
        fu.rests.push_back({160, 168893, 70.0});
        Check(InsertSql(FocusFollowupRow(fu, "{}")).find("'s1', 100000, 168893") != std::string::npos, "followup: settled = last rest");

        const std::string em = InsertSql(EafMoveRow(165000, 166000, 166400, 165998, "arrived", 2300, 9, 1));
        Check(em.find("166000, 165998, 400, 2300, 'app', 165000, 166400, 'arrived'") != std::string::npos, "EAF move row", em);
        const std::string er = InsertSql(EafMoveRow(1000, 999999, -1, -1, "refused: too far", -1, 9, 1));
        Check(er.find("999999, NULL, NULL, NULL, 'app', 1000, NULL, 'refused: too far'") != std::string::npos, "EAF refusal row", er);

        const char gotoCmd[] = { 'r', '1', '2', 0x23 };
        const char resp[] = { '#' };
        const std::string mc = InsertSql(MountCmdRow(gotoCmd, 4, resp, 1, true, 12.5, 9, 1));
        Check(mc.find("'r', '31 32 23', '#', 12.5, 0") != std::string::npos, "mount command row", mc);
        const char bin[] = { 'P', 2, 16, 36 };
        Check(InsertSql(MountCmdRow(bin, 4, nullptr, 0, false, 500, 9, 1)).find("'P', '02 10 24', NULL, 500, 1") != std::string::npos,
              "binary slew command, timed out");
        Check(InsertSql(TemperatureRow("focuser", 3.25, 9, 1)).find("'focuser', 3.25") != std::string::npos, "temperature row");
        // Phase 174.4: the area's air from the weather source, and env_sample.
        Check(InsertSql(TemperatureRow("area_air", 7.5, 9, 1, "internal")).find("'area_air', 7.5, 'internal'") != std::string::npos,
              "area temperature row carries its source");
        Check(InsertSql(EnvSampleRow("humidity_pct", 64.0, "%", 9, 1, "leoben")).find("INSERT INTO env_sample") != std::string::npos &&
              InsertSql(EnvSampleRow("humidity_pct", 64.0, "%", 9, 1, "leoben")).find("'humidity_pct', 64, '%', 'leoben'") != std::string::npos,
              "env_sample row");
    }

    // 25 ─ phase 205.0b: the context and the lock's context rows
    {
        SetContextTarget("Jupiter");
        SetContextCamera(4.5, 300);
        SetContextSeeing(6.25, 100000);
        const Context fresh = ContextAt(105000), stale = ContextAt(110001), before = ContextAt(99999);
        Check(fresh.target == "Jupiter" && fresh.seeing == 6.25 && fresh.exposureMs == 4.5 && fresh.gain == 300,
              "context: target, seeing, exposure and gain as set");
        Check(std::isnan(stale.seeing) && stale.target == "Jupiter" && std::isnan(before.seeing),
              "context: seeing older than 10 s (or from the future) reads as unknown; the target stays");
        Check(InsertSql(LockEventRow("lost", "", fresh.target, 105000, 7)).find("'lost', NULL, 'Jupiter', 'app'") != std::string::npos,
              "lock event carries the context's target", InsertSql(LockEventRow("lost", "", fresh.target, 105000, 7)));

        LockContextSampler smp;
        auto qs = [](const std::vector<Record>& v) {
            std::string s;
            for (const Record& r : v) { const std::string q = InsertSql(r); s += q.substr(q.find("VALUES")); s += "\n"; }
            return s;
        };
        const std::string first = qs(smp.Take(fresh, 1, 105000, 7));
        Check(first.find("'lock_seeing', 6.25, 'score', 'app'") != std::string::npos &&
              first.find("'lock_exposure_ms', 4.5, 'ms', 'app'") != std::string::npos &&
              first.find("'lock_gain', 300, 'gain', 'app'") != std::string::npos &&
              first.find("'lock_app_driving', 1, '0/1', 'app'") != std::string::npos &&
              first.find("(7, 105000,") != std::string::npos, "lock context: the first sample writes all four", first);
        const auto same = smp.Take(fresh, 1, 106000, 7);
        Check(same.size() == 1 && qs(same).find("lock_seeing") != std::string::npos,
              "lock context: a second later, nothing changed: the seeing only");
        const auto noSee = smp.Take(stale, 1, 107000, 7);
        Check(noSee.empty(), "lock context: stale seeing, nothing changed: no rows");
        Context moved = stale; moved.exposureMs = 8.0;
        const std::string ch = qs(smp.Take(moved, 0, 108000, 7));
        Check(ch.find("'lock_exposure_ms', 8") != std::string::npos && ch.find("'lock_app_driving', 0") != std::string::npos &&
              ch.find("lock_gain") == std::string::npos, "lock context: a change writes what changed", ch);
        const std::string minute = qs(smp.Take(moved, 0, 105000 + 60000, 7));
        Check(minute.find("lock_exposure_ms") != std::string::npos && minute.find("lock_gain") != std::string::npos &&
              minute.find("lock_app_driving") != std::string::npos, "lock context: once a minute, all three again", minute);
        Check(LockContextSampler().Take(Context(), -1, 105000, 7).empty(), "lock context: nothing known, nothing written");
        SetContextTarget(""); SetContextCamera(NAN, NAN); SetContextSeeing(NAN, 0);
    }

    // 16 ─ mount command filter
    {
        Check(ShouldRecordMountCmd("r1234", 5, true, 10), "GoTo always kept");
        Check(!ShouldRecordMountCmd("e", 1, true, 40), "a quick good poll is not kept");
        Check(ShouldRecordMountCmd("e", 1, false, 40), "a failed poll is kept");
        Check(ShouldRecordMountCmd("z", 1, true, 1500), "a slow poll is kept");
        Check(!ShouldRecordMountCmd(nullptr, 0, true, 0), "nothing: nothing");
    }

    // 17 ─ Every
    {
        Every e(1000);
        Check(e.Due(0) && !e.Due(500) && e.Due(1000) && !e.Due(1999) && e.Due(2500), "one sample a period");
    }

    // 19 ─ phase 203: the summary's arithmetic
    {
        Check(SerTicksToUtcMs(kSerTicksAtUnixEpoch + 1765584000000LL * 10000) == 1765584000000LL, "SER ticks to UTC ms");
        Check(SerTicksToUtcMs(0) == -1 && SerTicksToUtcMs(5) == -1, "a zero stamp is not a date");
        Check(Percentile({1, 2, 3, 4, 5}, 0.5) == 3.0 && std::isnan(Percentile({}, 0.5)), "percentiles");
        SerSummary b;
        BestSecond({0, 400, 800, 1200, 1600, 2000}, {1, 1, 9, 9, 9, 1}, b);
        Check(b.bestSecondUtcMs == 800 && b.bestSecondSharp == 9.0, "best second: the window with the highest mean");
        SerSummary n;
        BestSecond({0, 1}, {1}, n);
        Check(n.bestSecondUtcMs == -1, "best second needs a stamp per score");
        std::vector<int64_t> ticks;
        long long t = kSerTicksAtUnixEpoch + 1765584000000LL * 10000;
        for (int i = 0; i < 6; ++i) { ticks.push_back(t); t += 100000 * (i == 2 ? 3 : 1); }
        SerSummary s;
        SummariseTiming(ticks, s);
        Check(s.medianIntervalMs == 10.0 && std::fabs(s.fps - 100.0) < 1e-9, "median interval 10 ms, 100 fps");
        Check(s.gaps == 1 && s.maxGapMs == 30.0, "one gap of 30 ms");
        Check(s.firstUtcMs == 1765584000000LL && s.lastUtcMs == 1765584000070LL, "first and last frame");
    }

    // 19b ─ phase 203 A.1: the end-of-run hook posts a ser_file only for a SER
    {
        using namespace raduk::core::telemetry;
        Check(IsSerPath("D:\\caps\\jup.ser") && IsSerPath("x.SER") && !IsSerPath("x.fits") && !IsSerPath("ser") &&
              !IsSerPath(""), "a SER is known by its name, in any case; a FITS run is not one");
    }

    // 20 ─ phase 203: a ser_file record read on the writer thread
    {
        const std::string dir = TempDir("ser");
        const std::string ser = dir + "/jup1.ser", q = dir + "/jup1_quality.txt";
        WriteTestSer(ser, 6, true, 6, 1765584000000LL, 2);
        { std::ofstream out(q); out << "# scores\n10\n20\n30\n90\n80\n70\n"; }
        ser::Info in;
        std::vector<int64_t> ticks;
        Check(ReadSerHeaderAndTrailer(ser, in, ticks) && in.ok && ticks.size() == 6, "header and trailer read, no pixels");
        const SerSummary s = Summarise(in, ticks, {10, 20, 30, 90, 80, 70});
        Check(s.Complete() && s.frames == 6 && s.colour == "RGGB" && s.instrument == "ZWO ASI678MC" &&
              s.telescope == "C8 SCT" && s.headerUtcMs == 1765584000000LL, "the header: colour, instrument, telescope, time");
        Check(s.p50 == 50.0 && s.p90 == 85.0, "sharpness percentiles", std::to_string(s.p50) + " " + std::to_string(s.p90));
        Check(s.bestSecondUtcMs == 1765584000050LL && s.bestSecondSharp == 80.0, "best second from frame 3, mean 80");

        ObservationRecord o;
        o.file = "jup1.ser";
        o.cmSysIIDeg = 41.25;
        const Record r = SerFileFor(o, ser, q, "STARMACHINE");
        const std::string sql = Store::SqlFor(r);
        Check(sql.rfind("INSERT OR REPLACE INTO ser_record", 0) == 0, "expanded to the ser_record row", sql.substr(0, 60));
        Check(sql.find("'STARMACHINE'") != std::string::npos && sql.find("41.25") != std::string::npos &&
              sql.find("'app'") != std::string::npos, "machine, central meridian and source in the row");
        Record back;
        Check(ParseSpoolLine(SpoolLine(r), back) && Store::SqlFor(back).rfind("INSERT OR REPLACE INTO ser_record", 0) == 0,
              "a spooled ser_file expands the same on replay");

        const std::string open = dir + "/crash.ser";
        WriteTestSer(open, 4, false, 0);
        Check(ReadSerHeaderAndTrailer(open, in, ticks) && in.ok && in.recovered && ticks.empty(),
              "an unclosed recording: counted from its size, no trailer");
        Check(!Summarise(in, ticks, {}).Complete(), "an unclosed recording is not complete");
        Check(Store::SqlFor(SerFile("gone.ser", dir + "/gone.ser", "", "X")) == "SELECT 1;", "a SER that is gone: nothing");
        { std::ofstream bad(dir + "/bad.ser", std::ios::binary); bad << std::string(300, 'x'); }
        const std::string bs = Store::SqlFor(SerFile("bad.ser", dir + "/bad.ser", "", "X"));
        Check(bs.find("INTO ser_record") != std::string::npos && bs.find("'colour'") == std::string::npos &&
              bs.find(", 0, ") != std::string::npos, "not a SER: a row with its size, marked not complete");
    }

    // 22 ─ phase 203.5: the delete guard and the delete
    {
        std::map<std::string, FileFacts> disk;
        Probe probe = [&](const std::string& p) { auto it = disk.find(p); return it == disk.end() ? FileFacts{} : it->second; };
        auto on = [](long long size, long long mt) { FileFacts f; f.exists = f.statOk = true; f.sizeBytes = size; f.mtimeUtcMs = mt; return f; };
        SerHold h;
        h.runFile = "jup1.ser"; h.path = "E:\\jup1.ser"; h.sizeBytes = 1000; h.mtimeUtcMs = 5000;
        h.sha256 = "ab"; h.complete = true; h.frames = 6; h.scored = 6; h.clipPath = "S:\\SerClips\\jup1_best200.ser";
        h.stackLinked = true; h.tags = {{"scanned", ""}};
        disk[h.path] = on(1000, 5000);
        disk[h.clipPath] = on(10, 1);
        Check(HeldBecause(h, probe).empty(), "a recorded, hashed, scored, clipped, stacked, scanned SER is cleared");
        disk[h.path] = on(1000, 5001);
        Check(HeldBecause(h, probe).empty(), "an mtime 1 ms off is the same file (float rounding in the tool)");
        disk[h.path] = on(1001, 5000);
        Check(HeldBecause(h, probe) == std::vector<std::string>{"the file changed since it was summarised: run the import again"},
              "a SER whose size changed is held");
        disk[h.path] = on(1000, 5000);
        SerHold b = h;
        b.complete = false; b.sha256.clear(); b.scored = 4; b.clipPath.clear(); b.stackLinked = false; b.tags.clear();
        const std::vector<std::string> all = {
            "record not complete (no trailer, or an unclosed recording)",
            "no sha256 yet: run the import without --no-hash",
            "frame scores: 4 of 6",
            "no best-frames clip kept: run --keep-clips",
            "no stack linked and not tagged no_stack",
            "not checked for golden moments yet: run --find-golden"};
        Check(HeldBecause(b, probe) == all, "every hold, in the tool's words and order");
        b = h; b.frames = -1; b.scored = 0;
        Check(HeldBecause(b, probe) == std::vector<std::string>{"frame scores: 0 of None"}, "frames not known reads as the tool's None");
        b = h; b.stackLinked = false; b.tags["no_stack"] = "";
        Check(HeldBecause(b, probe).empty(), "no stack but tagged no_stack: cleared");
        b = h; b.tags["golden_candidate"] = "flash at 00:12";
        Check(HeldBecause(b, probe) == std::vector<std::string>{"golden candidate, waiting for your word: flash at 00:12"},
              "a golden candidate is held with its note");
        b = h; b.tags["golden"] = ""; b.tags["archived"] = "S:\\GoldenArchive\\jup1.ser";
        Check(HeldBecause(b, probe) == std::vector<std::string>{"golden, and not yet archived: run --archive"},
              "golden with its archive copy missing: held");
        disk["S:\\GoldenArchive\\jup1.ser"] = on(999, 1);
        Check(!HeldBecause(b, probe).empty(), "golden with an archive copy of another size: held");
        disk["S:\\GoldenArchive\\jup1.ser"] = on(1000, 1);
        Check(HeldBecause(b, probe).empty(), "golden and archived at the same size: cleared");
        b = h; b.tags["keep"] = ""; b.tags["aurora"] = ""; b.tags["not_golden"] = "";
        Check(HeldBecause(b, probe) == std::vector<std::string>{"tagged aurora, keep"}, "the owner's own tags hold it, sorted");
        Check(SqlForSerDeleted(SerDeleted("a'b.ser", "recycle_bin", 7)).find("'a''b.ser'") != std::string::npos &&
              SqlForSerDeleted(SerDeleted("a.ser", "shred", 7)).empty(), "the delete record quotes its name and takes only known ways");

        // DeleteCleared over a fake database: canned rows by the table each query reads.
        auto rowsFor = [&](const SerHold& x) {
            return [x](const std::string& sql, Rows& out) {
                out.clear();
                auto has = [&](const char* s) { return sql.find(s) != std::string::npos; };
                if (has("SELECT run_file, path, size_bytes")) out.push_back({x.runFile, x.path, std::to_string(x.sizeBytes),
                    std::to_string(x.mtimeUtcMs), x.sha256, x.complete ? "1" : "0", std::to_string(x.frames)});
                else if (has("FROM frame ")) out.push_back({x.runFile, std::to_string(x.scored)});
                else if (has("FROM sample")) out.push_back({x.runFile, x.clipPath});
                else if (has("FROM stack")) { if (x.stackLinked) out.push_back({x.runFile}); }
                else if (has("FROM run_tag")) for (auto& t : x.tags) out.push_back({x.runFile, t.first, t.second});
                return true;
            };
        };
        std::vector<Record> posted;
        std::vector<std::pair<std::string, bool>> removed;
        auto emit = [&](const Record& r) { posted.push_back(r); };
        auto remover = [&](const std::string& p, bool toBin, std::string&) { removed.emplace_back(p, toBin); disk.erase(p); return true; };
        Bin where = Bin::On;
        auto bin = [&](const std::string&) { return where; };

        b = h; b.tags["golden_candidate"] = "crossing";
        DeleteOutcome o = DeleteCleared(rowsFor(b), "StarMachine", "jup1.ser", true, probe, bin, remover, emit, 9);
        Check(!o.deleted && removed.empty() && posted.empty(), "a SER that became held since the screen was drawn is not deleted");
        where = Bin::Off;
        o = DeleteCleared(rowsFor(h), "StarMachine", "jup1.ser", false, probe, bin, remover, emit, 9);
        Check(!o.deleted && removed.empty() && o.why.size() == 1 && o.why[0].find("no Recycle Bin") != std::string::npos,
              "no Recycle Bin and no word from the owner: refused");
        where = Bin::Unknown;
        o = DeleteCleared(rowsFor(h), "StarMachine", "jup1.ser", false, probe, bin, remover, emit, 9);
        Check(!o.deleted && removed.empty(), "a Recycle Bin not known: refused too");
        auto stubborn = [&](const std::string& p, bool toBin, std::string&) { removed.emplace_back(p, toBin); return true; };
        where = Bin::On;
        o = DeleteCleared(rowsFor(h), "StarMachine", "jup1.ser", false, probe, bin, stubborn, emit, 9);
        Check(!o.deleted && posted.empty() && o.why == std::vector<std::string>{"the file is still on disk after the delete"},
              "a delete that left the file there records nothing");
        removed.clear();
        o = DeleteCleared(rowsFor(h), "StarMachine", "jup1.ser", false, probe, bin, remover, emit, 9);
        Check(o.deleted && o.how == "recycle_bin" && removed.size() == 1 && removed[0].second && posted.size() == 1 &&
              posted[0].table == "ser_deleted", "a cleared SER goes to the Recycle Bin and its delete is recorded");
        disk[h.path] = on(1000, 5000);
        where = Bin::Off; removed.clear(); posted.clear();
        o = DeleteCleared(rowsFor(h), "StarMachine", "jup1.ser", true, probe, bin, remover, emit, 9);
        Check(o.deleted && o.how == "permanent" && removed.size() == 1 && !removed[0].second,
              "no Recycle Bin with the owner's word: deleted for good, and recorded as such");
    }

#ifdef RADUK_TEST_SQLITE
    {
        struct RealBackend : Backend {
            std::string path; sqlite3* db = nullptr;
            bool Open() override {
                if (db) return true;
                if (sqlite3_open(path.c_str(), &db) != 0) return false;
                std::string w;
                if (!Exec(kOpenPragmas, w) || !Exec(kSchemaSql, w)) return false;
                // The same rule as TelemetrySqlite.h.
                std::string ver;
                sqlite3_exec(db, "SELECT value FROM meta WHERE key = 'schema_version';",
                             [](void* p, int n, char** v, char**) { if (n && v[0]) *(std::string*)p = v[0]; return 0; },
                             &ver, nullptr);
                const std::string mig = MigrationSql(ver.empty() ? 0 : std::atoi(ver.c_str()));
                return mig.empty() || Exec(mig, w);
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
            st.Post(SessionStart(77, "3.3.155", "sky"));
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
        Check(one("SELECT CAST(value AS INTEGER) FROM meta WHERE key = 'schema_version'") == kSchemaVersion,
              "real sqlite: a fresh database is at the newest version");
        sqlite3_close(db);
    }
    // 18 ─ a version 1 database, migrated; frames from a file.
    {
        const std::string dir = TempDir("migrate");
        const std::string dbPath = dir + "/telemetry.db";
        {
            sqlite3* db = nullptr;
            sqlite3_open(dbPath.c_str(), &db);
            sqlite3_exec(db,
                "CREATE TABLE meta (key TEXT PRIMARY KEY, value TEXT);"
                "INSERT INTO meta VALUES ('schema_version', '1');"
                "CREATE TABLE eaf_move (id INTEGER PRIMARY KEY, session_id INTEGER, t_utc_ms INTEGER, commanded INTEGER, reached INTEGER, backlash INTEGER, duration_ms INTEGER, source TEXT);"
                "CREATE TABLE lock_event (id INTEGER PRIMARY KEY, session_id INTEGER, t_utc_ms INTEGER, kind TEXT, reason TEXT, source TEXT);"
                "INSERT INTO eaf_move (commanded) VALUES (123);", nullptr, nullptr, nullptr);
            sqlite3_close(db);
        }
        struct RB : Backend {
            std::string path; sqlite3* db = nullptr;
            bool Open() override {
                if (db) return true;
                if (sqlite3_open(path.c_str(), &db) != 0) return false;
                std::string w, ver;
                if (!Exec(kSchemaSql, w)) return false;
                sqlite3_exec(db, "SELECT value FROM meta WHERE key = 'schema_version';",
                             [](void* p, int n, char** v, char**) { if (n && v[0]) *(std::string*)p = v[0]; return 0; },
                             &ver, nullptr);
                const std::string mig = MigrationSql(ver.empty() ? 0 : std::atoi(ver.c_str()));
                return mig.empty() || Exec(mig, w);
            }
            bool IsOpen() const override { return db != nullptr; }
            bool Exec(const std::string& s, std::string& why) override {
                char* e = nullptr;
                if (sqlite3_exec(db, s.c_str(), nullptr, nullptr, &e) != 0) { why = e ? e : "?"; sqlite3_free(e); return false; }
                return true;
            }
            void Close() override { if (db) sqlite3_close(db); db = nullptr; }
        };
        auto rb = std::make_unique<RB>();
        rb->path = dbPath;
        const std::string q = dir + "/big_quality.txt";
        { std::ofstream out(q); out << "# scores\n"; for (int i = 0; i < 2500; ++i) out << (i % 100) << "\n"; }
        {
            Store st(std::move(rb), dir + "/spool", 1);
            st.Post(EafMoveRow(1, 2, 3, 2, "arrived", 10, 5, 1));
            st.Post(LockEventRow("locked", "", "Saturn", 5, 1));
            st.Post(TrackSampleRow("locked", 1, 2, 3, 4, 0.2, 50, 180, 5, 1));
            st.Post(FrameFile("big.ser", q));
            st.FlushNow();
            Check(st.Stats().committed == 4 && st.Stats().lastError.empty(), "real sqlite: v1 database migrated, v2 rows commit",
                  st.Stats().lastError);
            st.Stop();
        }
        sqlite3* db = nullptr;
        sqlite3_open(dbPath.c_str(), &db);
        auto one = [&](const char* qq) {
            sqlite3_stmt* s = nullptr; long long v = -1;
            if (sqlite3_prepare_v2(db, qq, -1, &s, nullptr) == 0 && sqlite3_step(s) == SQLITE_ROW) v = sqlite3_column_int64(s, 0);
            sqlite3_finalize(s); return v;
        };
        Check(one("SELECT COUNT(*) FROM eaf_move WHERE commanded = 123") == 1, "real sqlite: the version 1 row is kept");
        Check(one("SELECT COUNT(*) FROM eaf_move WHERE result = 'arrived'") == 1, "real sqlite: the new columns take data");
        Check(one("SELECT COUNT(*) FROM frame WHERE run_file = 'big.ser'") == 2500 &&
              one("SELECT sharpness FROM frame WHERE run_file = 'big.ser' AND idx = 2499") == 99, "real sqlite: 2,500 frames from the file");
        Check(one("SELECT CAST(value AS INTEGER) FROM meta WHERE key = 'schema_version'") == kSchemaVersion, "real sqlite: version now the newest");
        sqlite3_close(db);
    }

    // 21 ─ phase 203: version 6 to 7, and a SER's record through the store
    {
        const std::string dir = TempDir("ser_sqlite");
        const std::string dbPath = dir + "/telemetry.db";
        {
            sqlite3* db = nullptr;
            sqlite3_open(dbPath.c_str(), &db);
            const std::string v6 = std::string(kSchemaSql);   // today's tables, then marked as 6 without the new three
            sqlite3_exec(db, (v6 + "DROP TABLE ser_record; DROP TABLE stack; DROP TABLE run_tag;"
                              "INSERT INTO meta VALUES ('schema_version', '6');"
                              "INSERT INTO run (file, source) VALUES ('jup1.ser', 'app');").c_str(), nullptr, nullptr, nullptr);
            sqlite3_close(db);
        }
        struct RB : Backend {
            std::string path; sqlite3* db = nullptr;
            bool Open() override {
                if (db) return true;
                if (sqlite3_open(path.c_str(), &db) != 0) return false;
                std::string w, ver;
                if (!Exec(kSchemaSql, w)) return false;
                sqlite3_exec(db, "SELECT value FROM meta WHERE key = 'schema_version';",
                             [](void* p, int n, char** v, char**) { if (n && v[0]) *(std::string*)p = v[0]; return 0; },
                             &ver, nullptr);
                const std::string mig = MigrationSql(ver.empty() ? 0 : std::atoi(ver.c_str()));
                return mig.empty() || Exec(mig, w);
            }
            bool IsOpen() const override { return db != nullptr; }
            bool Exec(const std::string& s, std::string& why) override {
                char* e = nullptr;
                if (sqlite3_exec(db, s.c_str(), nullptr, nullptr, &e) != 0) { why = e ? e : "?"; sqlite3_free(e); return false; }
                return true;
            }
            void Close() override { if (db) sqlite3_close(db); db = nullptr; }
        };
        const std::string ser = dir + "/jup1.ser", q = dir + "/jup1_quality.txt";
        WriteTestSer(ser, 6, true, 6, 1765584000000LL, 2);
        { std::ofstream out(q); out << "10\n20\n30\n90\n80\n70\n"; }
        auto rb = std::make_unique<RB>();
        rb->path = dbPath;
        {
            Store st(std::move(rb), dir + "/spool", 1);
            st.Post(FrameFile("jup1.ser", q));
            st.Post(SerFile("jup1.ser", ser, q, "STARMACHINE", NAN, 41.25, NAN));
            st.FlushNow();
            Check(st.Stats().committed == 2 && st.Stats().lastError.empty(), "real sqlite: v6 migrated to 7, the SER record commits",
                  st.Stats().lastError);
            st.Stop();
        }
        sqlite3* db = nullptr;
        sqlite3_open(dbPath.c_str(), &db);
        auto num = [&](const char* qq) {
            sqlite3_stmt* s = nullptr; double v = -1;
            if (sqlite3_prepare_v2(db, qq, -1, &s, nullptr) == 0 && sqlite3_step(s) == SQLITE_ROW) v = sqlite3_column_double(s, 0);
            sqlite3_finalize(s); return v;
        };
        Check(num("SELECT COUNT(*) FROM run WHERE file = 'jup1.ser'") == 1, "real sqlite: the version 6 run row is kept");
        Check(num("SELECT frames FROM ser_record WHERE run_file = 'jup1.ser'") == 6 &&
              num("SELECT gaps FROM ser_record WHERE run_file = 'jup1.ser'") == 1 &&
              num("SELECT complete FROM ser_record WHERE run_file = 'jup1.ser'") == 1, "real sqlite: 6 frames, 1 gap, complete");
        Check(num("SELECT best_second_sharp FROM ser_record WHERE run_file = 'jup1.ser'") == 80 &&
              num("SELECT cm_sys2_deg FROM ser_record WHERE run_file = 'jup1.ser'") == 41.25 &&
              num("SELECT sha256 IS NULL FROM ser_record WHERE run_file = 'jup1.ser'") == 1,
              "real sqlite: best second 80, CM II 41.25, no hash from the app");
        Check(num("SELECT CAST(value AS INTEGER) FROM meta WHERE key = 'schema_version'") == kSchemaVersion &&
              kSchemaVersion >= 7, "real sqlite: version 7 or newer, and the newest");

        // 23 ─ phase 203.5: the guard over this real database, and a delete through the store
        {
            const std::string clip = dir + "/jup1_best200.ser";
            { std::ofstream c(clip, std::ios::binary); c << "clip"; }
            sqlite3_exec(db, "UPDATE ser_record SET sha256 = 'ab' WHERE run_file = 'jup1.ser';"
                             "INSERT INTO stack (run_file, tool, path, machine) VALUES ('jup1.ser', 'as', 'x', 'STARMACHINE');"
                             "INSERT INTO run_tag (run_file, tag) VALUES ('jup1.ser', 'scanned');", nullptr, nullptr, nullptr);
            sqlite3_exec(db, ("INSERT INTO sample (run_file, kind, path, sha256) VALUES ('jup1.ser', 'best_clip', " +
                              SqlQuote(clip) + ", 'cd');").c_str(), nullptr, nullptr, nullptr);
            Query q = [&](const std::string& sql, Rows& out) {
                out.clear();
                return sqlite3_exec(db, sql.c_str(), [](void* p, int n, char** v, char**) {
                    auto& r = *static_cast<Rows*>(p); r.emplace_back();
                    for (int i = 0; i < n; ++i) r.back().push_back(v[i] ? v[i] : "");
                    return 0; }, &out, nullptr) == 0;
            };
            std::vector<SerHold> holds;
            std::string why;
            const bool read = LoadHolds(q, "StarMachine", ProbeDisk, holds, &why);
            Check(read && holds.size() == 1 && holds[0].scored == 6 && holds[0].stackLinked && holds[0].clipPath == clip,
                  "real sqlite: the guard reads this machine's SER, its name in any case", why);
            Check(read && holds.size() == 1 && HeldBecause(holds[0], ProbeDisk).empty(), "real sqlite: that SER is cleared");
            auto rb2 = std::make_unique<RB>();
            rb2->path = dbPath;
            Store st(std::move(rb2), dir + "/spool2", 1);
            const DeleteOutcome o = DeleteCleared(q, "starmachine", "jup1.ser", false, ProbeDisk,
                [](const std::string&) { return Bin::On; },
                [](const std::string& p, bool, std::string&) { return std::remove(p.c_str()) == 0; },
                [&](const Record& r) { st.Post(Record(r)); }, 1765600000000LL);
            st.FlushNow();
            st.Stop();
            Check(o.deleted && num("SELECT raw_deleted FROM run WHERE file = 'jup1.ser'") == 1 &&
                  num("SELECT COUNT(*) FROM run_tag WHERE run_file = 'jup1.ser' AND tag = 'deleted' AND note = 'recycle_bin'") == 1 &&
                  num("SELECT COUNT(*) FROM ser_record WHERE run_file = 'jup1.ser'") == 1,
                  "real sqlite: the delete lands as raw_deleted and a deleted tag; the record stays");
        }
        sqlite3_close(db);
    }
    // 24 ─ 2026-12-19: version 7 to 8, and an ALIGN's point through the store
    {
        const std::string dir = TempDir("align_sqlite");
        const std::string dbPath = dir + "/telemetry.db";
        {
            sqlite3* db = nullptr;
            sqlite3_open(dbPath.c_str(), &db);
            sqlite3_exec(db, (std::string(kSchemaSql) + "DROP TABLE align_point; DROP INDEX IF EXISTS ix_align_point_t;"
                              "INSERT INTO meta VALUES ('schema_version', '7');"
                              "INSERT INTO run (file, source) VALUES ('sat1.ser', 'app');").c_str(), nullptr, nullptr, nullptr);
            sqlite3_close(db);
        }
        struct RB8 : Backend {
            std::string path; sqlite3* db = nullptr;
            bool Open() override {
                if (db) return true;
                if (sqlite3_open(path.c_str(), &db) != 0) return false;
                std::string w, ver;
                if (!Exec(kSchemaSql, w)) return false;
                sqlite3_exec(db, "SELECT value FROM meta WHERE key = 'schema_version';",
                             [](void* p, int n, char** v, char**) { if (n && v[0]) *(std::string*)p = v[0]; return 0; },
                             &ver, nullptr);
                const std::string mig = MigrationSql(ver.empty() ? 0 : std::atoi(ver.c_str()));
                return mig.empty() || Exec(mig, w);
            }
            bool IsOpen() const override { return db != nullptr; }
            bool Exec(const std::string& s, std::string& why) override {
                char* e = nullptr;
                if (sqlite3_exec(db, s.c_str(), nullptr, nullptr, &e) != 0) { why = e ? e : "?"; sqlite3_free(e); return false; }
                return true;
            }
            void Close() override { if (db) sqlite3_close(db); db = nullptr; }
        };
        auto rb = std::make_unique<RB8>();
        rb->path = dbPath;
        {
            Store st(std::move(rb), dir + "/spool", 1);
            AlignPointIn a;
            a.target = "Uranus"; a.kind = "align"; a.mode = "model"; a.outcome = "added";
            a.raJ2000H = 4.0924; a.decJ2000 = 20.7027;
            a.trueAlt = 61.30; a.trueAz = 109.60; a.hcAlt = 61.00; a.hcAz = 110.00;   // 18' low, 0.4 deg of az
            a.frame = "counts"; a.frameAlt = 61.05; a.frameAz = 110.02;
            a.modelPoints = 2; a.modelTerms = 4; a.modelRmsArcmin = 0.8;
            st.Post(AlignPointRow(a, 1766108994000LL, 3));
            AlignPointIn b;   // a sync with the model off: no model figures, no frame
            b.target = "Saturn"; b.kind = "align"; b.mode = "sync"; b.outcome = "synced";
            b.trueAlt = 56.0; b.trueAz = 194.2; b.hcAlt = 56.1; b.hcAz = 194.0;
            st.Post(AlignPointRow(b, 1766108000000LL, 3));
            st.FlushNow();
            Check(st.Stats().committed == 2 && st.Stats().lastError.empty(), "real sqlite: v7 migrated to 8, two align points commit",
                  st.Stats().lastError);
            st.Stop();
        }
        sqlite3* db = nullptr;
        sqlite3_open(dbPath.c_str(), &db);
        auto num = [&](const char* qq) {
            sqlite3_stmt* s = nullptr; double v = -1;
            if (sqlite3_prepare_v2(db, qq, -1, &s, nullptr) == 0 && sqlite3_step(s) == SQLITE_ROW) v = sqlite3_column_double(s, 0);
            sqlite3_finalize(s); return v;
        };
        Check(num("SELECT COUNT(*) FROM run WHERE file = 'sat1.ser'") == 1, "real sqlite: the version 7 run row is kept");
        Check(std::fabs(num("SELECT off_alt_arcmin FROM align_point WHERE target = 'Uranus'") - 18.0) < 1e-6 &&
              std::fabs(num("SELECT off_az_arcmin FROM align_point WHERE target = 'Uranus'") - (-0.4 * 60.0 * std::cos(61.3 * 3.14159265358979323846 / 180.0))) < 1e-6,
              "real sqlite: the offset is true minus mount, on the sky, in arcminutes");
        Check(num("SELECT model_terms FROM align_point WHERE target = 'Uranus'") == 4 &&
              num("SELECT frame_alt FROM align_point WHERE target = 'Uranus' AND frame = 'counts'") == 61.05,
              "real sqlite: the model's state and the count frame's position are kept");
        Check(num("SELECT model_points IS NULL AND frame IS NULL AND mode = 'sync' FROM align_point WHERE target = 'Saturn'") == 1,
              "real sqlite: a sync row has no model figures and no frame");
        Check(num("SELECT CAST(value AS INTEGER) FROM meta WHERE key = 'schema_version'") == 8 && kSchemaVersion == 8,
              "real sqlite: version 8");
        sqlite3_close(db);
    }
#endif

    printf("%s (%d failure%s)\n", g_fail ? "FAILED" : "ALL PASSED", g_fail, g_fail == 1 ? "" : "s");
    return g_fail ? 1 : 0;
}
