// ============================================================
//  Phase 206.0: the databases, their sizes and their backups
//  (core/DatabaseVault.h, app/DatabasesView.h)
//
//  The owner (2026-12-19): a Databases button with sizes and backups, an
//  auto backup OFF by default, a warning past a size. Pure: a fake disk,
//  so every path runs on Linux. tests/database_vault_sqlite.cpp runs the
//  real SQLite and Windows functions.
//    1. Settings: defaults (auto off, 25 GB, keep 5), the rig.ini round
//       trip, junk values fall back.
//    2. The warning: near at 80%, past at the limit, only growing databases.
//    3. Names and retention: only this code's names are ever removed, the
//       newest N kept, the new one always kept, keep 0 keeps all.
//    4. A good run: snapshot, check, copy, read back, rename, tidy; nothing
//       left in staging, no .partial.
//    5. Every failure (no database, no destination, not connected, no room,
//       snapshot, check, copy, a short or corrupt copy, a cancel at each
//       stage) leaves nothing behind and keeps the old backups.
//    6. Auto: off by default; on, at most every 24 h, never while recording,
//       a retry after 30 min; an unplugged drive waits quietly.
//    7. The window: buttons on and off as they should be; a recording that
//       starts mid-backup cancels it; the size notice comes once.
// ============================================================

#include "app/DatabasesView.h"

#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <map>
#include <set>
#include <string>
#include <thread>

using namespace raduk::app;
namespace vlt = raduk::core::vault;

static int g_fail = 0;
static void Check(bool ok, const std::string& what, const std::string& detail = "") {
    printf("  [%s] %-64s %s\n", ok ? "PASS" : "FAIL", what.c_str(), detail.c_str());
    if (!ok) g_fail++;
}

static std::string Dir(const std::string& p) {
    const size_t s = p.find_last_of('\\');
    return s == std::string::npos ? "" : p.substr(0, s);
}

struct Disk {
    std::map<std::string, std::string> files;   // path -> content
    std::set<std::string> dirs;
    std::set<std::string> offline;              // destinations that do not answer
    std::map<std::string, long long> freeAt;    // folder prefix -> free bytes
    bool snapshotFail = false, checkFail = false, copyFail = false, copyShort = false, copyFlip = false;
    bool removeFails = false;
    std::string cancelAtStage;                  // "snapshot", "check", "copy", "compare"
    std::atomic<bool>* cancelFlag = nullptr;
    int stampN = 0;
    // A copy that waits until released (the controller's recording test).
    std::mutex mx; std::condition_variable cv; bool hold = false, inCopy = false;

    void Cancel(const char* at) { if (cancelAtStage == at && cancelFlag) *cancelFlag = true; }

    vlt::Io Io() {
        vlt::Io io;
        io.fileSize = [this](const std::string& p) -> long long {
            auto it = files.find(p);
            return it == files.end() ? -1 : (long long)it->second.size();
        };
        io.freeBytes = [this](const std::string& d) -> long long {
            for (const auto& f : freeAt) if (d.rfind(f.first, 0) == 0) return f.second;
            return -1;
        };
        io.reachable = [this](const std::string& d, std::string& why) {
            if (offline.count(d)) { why = "no answer in 8 s"; return false; }
            return true;
        };
        io.makeDir = [this](const std::string& d, std::string&) { dirs.insert(d); return true; };
        io.snapshot = [this](const std::string& src, const std::string& dst, const std::atomic<bool>& c, std::string& why) {
            Cancel("snapshot");
            if (c.load()) return false;
            if (snapshotFail) { why = "disk I/O error"; files[dst] = "half"; return false; }
            files[dst] = files[src] + "|vacuumed";
            return true;
        };
        io.check = [this](const std::string& p, const std::atomic<bool>& c, std::string& why) {
            Cancel("check");
            if (c.load()) return false;
            if (checkFail) { why = "*** in database main *** Page 7: btreeInitPage() returns error code 11"; return false; }
            return files.count(p) > 0;
        };
        io.copy = [this](const std::string& s, const std::string& d, const std::atomic<bool>& c,
                         const std::function<void(long long, long long)>& prog, std::string& why) {
            {
                std::unique_lock<std::mutex> lk(mx);
                inCopy = true;
                cv.notify_all();
                cv.wait(lk, [&] { return !hold || c.load(); });
            }
            Cancel("copy");
            if (c.load()) { files[d] = "partial"; why = "cancelled"; return false; }
            if (copyFail) { why = "Windows error 64"; files[d] = "x"; return false; }
            std::string body = files[s];
            if (copyShort) body.pop_back();
            if (copyFlip) body[0] ^= 1;
            prog((long long)body.size() / 2, (long long)body.size());
            files[d] = body;
            prog((long long)body.size(), (long long)body.size());
            return true;
        };
        io.checksum = [this](const std::string& p, const std::atomic<bool>& c, uint64_t& out, std::string& why) {
            if (p.find(".partial") != std::string::npos) Cancel("compare");
            if (c.load()) { why = "cancelled"; return false; }
            auto it = files.find(p);
            if (it == files.end()) { why = "missing"; return false; }
            vlt::Checksum k;
            k.Add((const unsigned char*)it->second.data(), it->second.size());
            out = k.Value();
            return true;
        };
        io.rename = [this](const std::string& a, const std::string& b, std::string&) {
            files[b] = files[a]; files.erase(a); return true;
        };
        io.remove = [this](const std::string& p) {
            if (removeFails) return false;
            return files.erase(p) > 0;
        };
        io.list = [this](const std::string& d) {
            std::vector<std::string> out;
            for (const auto& f : files) if (Dir(f.first) == d) out.push_back(f.first.substr(d.size() + 1));
            return out;
        };
        io.stamp = [this] { char b[32]; snprintf(b, sizeof(b), "20261219_0800%02d", stampN++); return std::string(b); };
        return io;
    }
    int CountIn(const std::string& d, const std::string& needle) {
        int n = 0;
        for (const auto& f : files) if (Dir(f.first) == d && f.first.find(needle) != std::string::npos) n++;
        return n;
    }
};

static const std::string kDb = "S:\\RadukTelemetry\\telemetry.db";
static const std::string kStage = "D:\\RadukCapture\\telemetry\\backup\\staging";
static const std::string kDest = "\\\\ELMINSTER\\Backups";
static const std::string kFolder = kDest + "\\RadukCaptureBackups";

static vlt::Request Rq(int keep = 5) {
    vlt::Request r; r.database = kDb; r.stagingDir = kStage; r.destination = kDest; r.keep = keep; return r;
}

static void TestSettings() {
    printf("Settings\n");
    std::map<std::string, std::string> ini;
    auto get = [&](const char* k) { auto it = ini.find(k); return it == ini.end() ? std::string() : it->second; };
    const vlt::Settings d = vlt::LoadSettings(get);
    Check(!d.autoOn, "auto backup is off by default");
    Check(d.warnGb == 25 && d.keep == 5 && d.everyHours == 24 && d.destination.empty(), "defaults: 25 GB, keep 5, every 24 h");
    vlt::Settings s = d;
    s.destination = kDest; s.autoOn = true; s.warnGb = 50; s.keep = 3; s.lastOkMs = 1734600000000LL;
    s.lastFile = kFolder + "\\telemetry_20261219_080000.db"; s.lastBytes = 1200000000; s.lastResult = "x";
    vlt::SaveSettings(s, [&](const char* k, const std::string& v) { ini[k] = v; });
    const vlt::Settings r = vlt::LoadSettings(get);
    Check(r.destination == kDest && r.autoOn && r.warnGb == 50 && r.keep == 3 && r.lastOkMs == s.lastOkMs &&
          r.lastFile == s.lastFile && r.lastBytes == s.lastBytes && r.lastResult == "x", "rig.ini round trip");
    ini["WarnGb"] = "-4"; ini["Keep"] = "lots"; ini["AutoEveryHours"] = "0"; ini["AutoBackup"] = "yes";
    const vlt::Settings j = vlt::LoadSettings(get);
    Check(j.warnGb == 25 && j.keep == 5 && j.everyHours == 24 && !j.autoOn, "junk values fall back to the defaults");
    Check(vlt::NextWarnGb(25) == 50 && vlt::NextWarnGb(250) == 10 && vlt::NextWarnGb(30) == 50, "WARN cycles the presets");
}

static void TestWarning() {
    printf("The warning\n");
    Check(vlt::WarnLevel(19'000'000'000LL, 25) == vlt::Warn::None, "19 GB of 25: no warning");
    Check(vlt::WarnLevel(20'000'000'000LL, 25) == vlt::Warn::Near, "20 GB of 25: near (80%)");
    Check(vlt::WarnLevel(25'000'000'000LL, 25) == vlt::Warn::Over, "25 GB of 25: past");
    std::vector<vlt::DbFile> f(2);
    f[0].name = "telemetry.db"; f[0].exists = true; f[0].bytes = 1'200'000'000; f[0].walBytes = 40'000'000; f[0].backedUp = true;
    f[1].name = "object_knowledge.db"; f[1].exists = true; f[1].bytes = 900'000'000'000LL; f[1].backedUp = false;
    Check(vlt::GrowingBytes(f) == 1'240'000'000, "only growing databases count, with their WAL");
    Check(vlt::SizeText(1'240'000'000) == "1.24 GB" && vlt::SizeText(2'400'000) == "2 MB", "sizes read plainly");
}

static void TestNames() {
    printf("Names and retention\n");
    Check(vlt::IsBackupName("telemetry_20261219_080000.db"), "our name is ours");
    Check(!vlt::IsBackupName("telemetry.db") && !vlt::IsBackupName("telemetry_20261219_080000.db.partial") &&
          !vlt::IsBackupName("telemetry_2026121_080000.db") && !vlt::IsBackupName("notes_20261219_080000.db") &&
          !vlt::IsBackupName("telemetry_20261219-080000.db"), "nothing else is");
    std::vector<std::string> names = {"telemetry_20261201_000000.db", "telemetry_20261205_000000.db", "photo.jpg",
                                      "telemetry_20261210_000000.db", "telemetry_20261219_000000.db", "telemetry.db"};
    auto rm = vlt::ToRemove(names, 2, "telemetry_20261219_000000.db");
    Check(rm.size() == 2 && rm[0] == "telemetry_20261201_000000.db" && rm[1] == "telemetry_20261205_000000.db",
          "keeps the newest 2, removes the oldest, never other files");
    Check(vlt::ToRemove(names, 0, "").empty(), "keep 0 keeps all");
    Check(vlt::ToRemove(names, 10, "").empty(), "fewer than keep: none removed");
    Check(vlt::JoinPath("E:\\", "a") == "E:\\a" && vlt::JoinPath("E:\\b", "a") == "E:\\b\\a", "paths join");
    vlt::Checksum a, b;
    const std::string s = "abcdefghij";
    a.Add((const unsigned char*)s.data(), s.size());
    b.Add((const unsigned char*)s.data(), 3); b.Add((const unsigned char*)s.data() + 3, 7);
    vlt::Checksum c; const std::string t = "abcdefghik"; c.Add((const unsigned char*)t.data(), t.size());
    Check(a.Value() == b.Value() && a.Value() != c.Value(), "the checksum is the same in any chunks and sees one byte");
}

static void Seed(Disk& d) {
    d.files[kDb] = std::string(1000, 'T');
    d.files[kDb + "-wal"] = std::string(100, 'W');
}

static void TestGoodRun() {
    printf("A good run\n");
    Disk d; Seed(d);
    for (const char* old : {"telemetry_20261201_000000.db", "telemetry_20261202_000000.db", "telemetry_20261203_000000.db"})
        d.files[kFolder + "\\" + old] = "old";
    d.files[kFolder + "\\readme.txt"] = "his file";
    std::atomic<bool> cancel{false};
    std::vector<vlt::Stage> stages;
    vlt::Progress pr;
    pr.stage = [&](vlt::Stage s) { stages.push_back(s); };
    const vlt::Result r = vlt::RunBackup(d.Io(), Rq(2), cancel, nullptr, pr);
    Check(r.ok, "the backup is made", r.why);
    Check(r.file == kFolder + "\\telemetry_20261219_080000.db" && d.files.count(r.file), "named by its time, in RadukCaptureBackups");
    Check(d.files[r.file] == std::string(1000, 'T') + "|vacuumed", "it is the checked snapshot, byte for byte");
    Check(d.files[kDb] == std::string(1000, 'T'), "telemetry.db is untouched");
    Check(d.CountIn(kStage, "telemetry_") == 0, "nothing left in staging");
    Check(d.CountIn(kFolder, ".partial") == 0, "no .partial left");
    Check(d.CountIn(kFolder, "telemetry_") == 2 && d.files.count(kFolder + "\\telemetry_20261203_000000.db"),
          "keeps the newest 2 (the new one and the last old one)");
    Check(d.files.count(kFolder + "\\readme.txt") == 1, "his own file in the folder stays");
    Check(r.removedOld.size() == 2, "two older removed", std::to_string(r.removedOld.size()));
    Check(stages.size() == 7 && stages.front() == vlt::Stage::Checking && stages.back() == vlt::Stage::Done, "every stage reported");
}

static void Fails(const char* what, std::function<void(Disk&)> set, const std::string& expect, bool expectCancel = false) {
    Disk d; Seed(d);
    d.files[kFolder + "\\telemetry_20261201_000000.db"] = "old";
    set(d);
    std::atomic<bool> cancel{false};
    d.cancelFlag = &cancel;
    const vlt::Result r = vlt::RunBackup(d.Io(), Rq(1), cancel, [] { return std::string("a recording started"); });
    const bool clean = d.CountIn(kStage, "telemetry_") == 0 && d.CountIn(kFolder, ".partial") == 0 &&
                       d.files.count(kFolder + "\\telemetry_20261201_000000.db") == 1 &&
                       d.CountIn(kFolder, "telemetry_") == 1;
    Check(!r.ok && r.why.find(expect) != std::string::npos && r.cancelled == expectCancel && clean,
          std::string(what) + ": nothing left, old backup kept", r.why);
}

static void TestFailures() {
    printf("Failures leave nothing behind\n");
    Fails("no telemetry.db", [](Disk& d) { d.files.erase(kDb); d.files.erase(kDb + "-wal"); }, "no telemetry.db yet");
    {
        Disk d; Seed(d);
        std::atomic<bool> c{false};
        vlt::Request rq = Rq(); rq.destination.clear();
        const auto r = vlt::RunBackup(d.Io(), rq, c, nullptr);
        Check(!r.ok && r.why.find("choose a destination") != std::string::npos, "no destination: asks for one", r.why);
    }
    {
        Disk d; Seed(d);
        d.offline.insert(kDest);
        std::atomic<bool> c{false};
        const auto r = vlt::RunBackup(d.Io(), Rq(), c, nullptr);
        Check(!r.ok && r.unreachable && r.why.find("not connected") != std::string::npos, "Elminster off: not connected", r.why);
    }
    Fails("no room to stage", [](Disk& d) { d.freeAt["D:\\"] = 500; }, "not enough room to stage");
    Fails("no room at the destination", [](Disk& d) { d.freeAt[kDest] = 500; }, "not enough room at the destination");
    Fails("snapshot fails", [](Disk& d) { d.snapshotFail = true; }, "could not be made: disk I/O error");
    Fails("check fails", [](Disk& d) { d.checkFail = true; }, "integrity check");
    Fails("copy fails", [](Disk& d) { d.copyFail = true; }, "copy to the destination failed");
    Fails("a short copy", [](Disk& d) { d.copyShort = true; }, "not ");
    Fails("a corrupt copy", [](Disk& d) { d.copyFlip = true; }, "does not match");
    for (const char* at : {"snapshot", "check", "copy", "compare"})
        Fails((std::string("cancel at ") + at).c_str(), [at](Disk& d) { d.cancelAtStage = at; },
              "stopped: a recording started", true);
    {
        Disk d; Seed(d);
        d.files[kStage + "\\telemetry_20261219_080000.db.staging"] = "stale";
        d.removeFails = true;
        std::atomic<bool> c{false};
        const auto r = vlt::RunBackup(d.Io(), Rq(), c, nullptr);
        Check(!r.ok && r.why.find("could not clear an old staging file") != std::string::npos,
              "a stale staging file that cannot go: stops", r.why);
    }
    {
        Disk d; Seed(d);
        d.files[kFolder + "\\telemetry_20261219_080000.db"] = "already";
        std::atomic<bool> c{false};
        const auto r = vlt::RunBackup(d.Io(), Rq(), c, nullptr);
        Check(!r.ok && d.files[kFolder + "\\telemetry_20261219_080000.db"] == "already", "never overwrites a backup", r.why);
    }
}

static void TestAuto() {
    printf("Auto backup\n");
    vlt::AutoInput in;
    in.destinationSet = true; in.nowMs = 100LL * 3600 * 1000;
    Check(!vlt::DecideAuto(in).go, "off: never");
    in.on = true;
    Check(vlt::DecideAuto(in).go, "on, never backed up: now");
    in.recording = true;
    Check(!vlt::DecideAuto(in).go, "never while recording");
    in.recording = false; in.lastOkMs = in.lastTryMs = in.nowMs - 3LL * 3600 * 1000;
    Check(!vlt::DecideAuto(in).go, "3 h after a backup: not yet");
    in.lastOkMs = in.lastTryMs = in.nowMs - 25LL * 3600 * 1000;
    Check(vlt::DecideAuto(in).go, "25 h after: due");
    in.lastTryMs = in.nowMs - 10LL * 60 * 1000;
    Check(!vlt::DecideAuto(in).go, "a failed try 10 min ago: waits");
    in.lastTryMs = in.nowMs - 31LL * 60 * 1000;
    Check(vlt::DecideAuto(in).go, "31 min after a failed try: tries again");
    in.destinationSet = false;
    Check(!vlt::DecideAuto(in).go, "no destination: never");
}

static std::vector<vlt::DbFile> Inventory(Disk& d) {
    vlt::DbFile t; t.name = "telemetry.db"; t.path = kDb; t.role = "your telemetry"; t.backedUp = true;
    t.exists = d.files.count(kDb) > 0; t.bytes = t.exists ? (long long)d.files[kDb].size() : 0;
    t.walBytes = d.files.count(kDb + "-wal") ? (long long)d.files[kDb + "-wal"].size() : 0;
    vlt::DbFile k; k.name = "object_knowledge.db"; k.path = "D:\\RadukCapture\\data\\object_knowledge.db";
    k.role = "reference data, in the repository: no backup needed"; k.exists = true; k.bytes = 2'400'000;
    return {t, k};
}

static bool WaitFor(std::function<bool()> f) {
    for (int i = 0; i < 400; i++) { if (f()) return true; std::this_thread::sleep_for(std::chrono::milliseconds(5)); }
    return false;
}

static void TestController() {
    printf("The window\n");
    Disk d; Seed(d);
    vlt::Settings saved;
    int saves = 0;
    long long now = 100LL * 3600 * 1000;
    DatabasesController::Io io;
    io.inventory = [&] { return Inventory(d); };
    io.backup = d.Io();
    io.save = [&](const vlt::Settings& s) { saved = s; saves++; };
    io.now = [&] { return now; };
    io.database = kDb;
    io.stagingDir = kStage;
    DatabasesController c(io, vlt::Settings{});

    LinesView v = c.View();
    Check(v.Button("BACKUP") && !v.Button("BACKUP")->enabled, "no destination: BACK UP NOW off");
    Check(v.Button("AUTO") && !v.Button("AUTO")->enabled && v.Button("AUTO")->label == "AUTO: OFF", "AUTO starts OFF, and off with no destination");
    Check(c.Press("REFRESH"), "REFRESH reads sizes");
    c.Join();
    v = c.View();
    Check(v.headline == "Databases: 1 KB" && v.Has("telemetry.db  1 KB (100 B of it in its WAL log)"), "sizes listed", v.headline);
    Check(v.Has("object_knowledge.db  2 MB") && v.Has("no backup needed"), "the reference database, marked no backup needed");
    Check(v.Has("Destination: none yet"), "asks for a destination");
    Check(!c.Press("DEST"), "DEST is the app's (the folder picker)");
    Check(c.SetDestination(kDest) && saved.destination == kDest, "a destination is kept");
    v = c.View();
    Check(v.Button("BACKUP")->enabled && v.Button("AUTO")->enabled, "BACK UP NOW and AUTO on");

    c.Tick(false);
    Check(!c.Busy() && !c.State().running, "auto off: Tick starts nothing");

    // Manual backup.
    Check(c.Press("BACKUP"), "BACK UP NOW");
    c.Join();
    DatabasesState s = c.State();
    Check(s.settings.lastOkMs == now && s.settings.lastFile.find("telemetry_2026") != std::string::npos && s.lastRunOk,
          "the last backup recorded", s.lastRun);
    Check(saved.lastOkMs == now, "and saved to rig.ini");
    auto n = c.TakeNotices();
    Check(n.size() == 1 && !n[0].warn && n[0].text.find("BACKUP: backed up") == 0, "a notice says it worked");
    Check(c.TakeNotices().empty(), "once");

    // A recording starting mid-backup cancels it.
    d.hold = true;
    Check(c.Press("BACKUP"), "BACK UP NOW again");
    { std::unique_lock<std::mutex> lk(d.mx); d.cv.wait_for(lk, std::chrono::seconds(2), [&] { return d.inCopy; }); }
    Check(c.View().Button("CANCEL") && c.View().headline.find("Backing up") == 0, "CANCEL while it runs");
    c.Tick(true);
    { std::lock_guard<std::mutex> lk(d.mx); d.cv.notify_all(); }
    Check(WaitFor([&] { return !c.State().running; }), "the recording stops it");
    c.Join();
    s = c.State();
    Check(!s.lastRunOk && s.lastRun.find("stopped: a recording started") != std::string::npos, "and says why", s.lastRun);
    Check(d.CountIn(kFolder, ".partial") == 0 && d.CountIn(kStage, "telemetry_") == 0, "nothing left behind");
    Check(s.settings.lastOkMs == now - 0 && d.CountIn(kFolder, "telemetry_") == 1, "the earlier backup is kept");
    v = c.View();
    Check(!v.Button("BACKUP")->enabled && v.Has("A recording is running"), "BACK UP NOW off while recording");
    d.hold = false;
    c.TakeNotices();
    c.Tick(false);

    // Auto.
    Check(c.Press("AUTO") && saved.autoOn, "AUTO: ON, saved");
    c.Tick(false);
    Check(!c.Busy(), "a backup 0 h ago: auto waits");
    now += 25LL * 3600 * 1000;
    d.offline.insert(kDest);
    c.Tick(false);
    c.Join();
    s = c.State();
    Check(s.settings.lastResult.find("waiting for the destination") == 0, "Elminster off: auto waits", s.settings.lastResult);
    Check(c.TakeNotices().empty(), "quietly: no notice");
    now += 10LL * 60 * 1000;
    d.offline.clear();
    c.Tick(false);
    Check(!c.Busy(), "10 min later: still waiting");
    now += 25LL * 60 * 1000;
    c.Tick(false);
    c.Join();
    s = c.State();
    Check(s.settings.lastOkMs == now && s.settings.lastResult.empty(), "35 min later, connected: backed up");
    n = c.TakeNotices();
    Check(n.size() == 1 && n[0].text.find("AUTO BACKUP: backed up") == 0, "with a notice");

    // The warning, once.
    for (int i = 0; i < 2; i++) { c.Press("WARN"); }
    Check(c.State().settings.warnGb == 100, "WARN cycles 25 -> 50 -> 100");
    while (c.State().settings.warnGb != 10) c.Press("WARN");
    d.files[kDb] = std::string(1, 'T');
    // 10 GB limit: make telemetry look 11 GB through the inventory.
    io.inventory = nullptr;
    DatabasesController::Io io2 = io;
    io2.inventory = [&] { auto f = Inventory(d); f[0].bytes = 11'000'000'000LL; return f; };
    DatabasesController big(io2, c.State().settings);
    big.Press("REFRESH"); big.Join();
    v = big.View();
    Check(v.headline.find("past the 10 GB warning") != std::string::npos && v.Has("Nothing is deleted"), "past the warning: said", v.headline);
    n = big.TakeNotices();
    Check(n.size() == 1 && n[0].warn && n[0].text.find("past the 10 GB warning") != std::string::npos, "one notice");
    big.Press("REFRESH"); big.Join();
    Check(big.TakeNotices().empty(), "not again on the next read");
}

// 2026-12-23: the window's picture (gui/DatabasesWindow.h draws it).
static void TestPicture() {
    printf("The picture\n");
    using T = ViewLine::Tone;
    const long long H = 3600LL * 1000;
    DatabasesState s;
    vlt::DbFile tel; tel.name = "telemetry.db"; tel.exists = true; tel.bytes = 900'000'000LL; tel.walBytes = 100'000'000LL; tel.backedUp = true;
    vlt::DbFile ref; ref.name = "object_knowledge.db"; ref.exists = true; ref.bytes = 250'000'000LL; ref.backedUp = false;
    vlt::DbFile bak; bak.name = "telemetry_backup_1.db"; bak.exists = false;
    s.files = { tel, ref, bak };
    s.read = true;
    s.settings.warnGb = 10;
    const long long now = 1000 * H;

    DatabasesPicture p = BuildDatabasesPicture(s, now);
    Check(p.gaugeBig == "1.00 GB" && std::fabs(p.gaugeFrac - 0.1) < 1e-6 && p.gaugeTone == T::Good,
          "the gauge: the growing databases against the warning", p.gaugeBig + " " + p.gaugeSmall);
    Check(p.gaugeSmall == "of the 10 GB warning (10%)", "and says of what", p.gaugeSmall);
    Check(p.bars.size() == 3 && p.bars[0].frac == 1.0 && std::fabs(p.bars[0].walFrac - 0.1) < 1e-6 && p.bars[0].note == "WAL 100 MB",
          "a bar a database, scaled to the largest, its WAL the lighter end", p.bars[0].note);
    Check(std::fabs(p.bars[1].frac - 0.25) < 1e-6 && !p.bars[1].grows && p.bars[1].note == "no backup needed", "the reference, dim, no backup needed");
    Check(!p.bars[2].exists && p.bars[2].note == "not made yet", "one not made yet");
    Check(p.ageBig == "never" && p.ageFrac == 1.0 && p.ageTone == T::Bad, "never backed up: a full red ring");
    Check(p.dest == "no destination yet" && p.destTone == T::Warn && p.autoText == "AUTO OFF", "no destination, AUTO OFF");
    Check(p.buttons.size() == 5 && p.buttons[0].id == "REFRESH" && p.buttons[1].id == "BACKUP" && !p.buttons[1].enabled,
          "the action buttons are the controller's: BACK UP NOW off with no destination");
    Check(p.progress < 0 && !p.running, "nothing running");

    s.settings.destination = "\\\\ELMINSTER\\Backups";
    s.settings.autoOn = true;
    s.settings.everyHours = 24;
    s.settings.lastOkMs = now - 6 * H;
    s.settings.lastBytes = 1'000'000'000LL;
    p = BuildDatabasesPicture(s, now);
    Check(p.ageBig == "6 h" && std::fabs(p.ageFrac - 0.25) < 1e-6 && p.ageTone == T::Good, "6 h ago, a quarter of the 24 h ring, green", p.ageBig);
    Check(p.dest.find("RadukCaptureBackups") != std::string::npos && p.dest.find("(network)") != std::string::npos, "the share, named", p.dest);
    Check(p.autoText == "AUTO ON: every 24 h" && p.buttons[1].enabled, "AUTO ON, BACK UP NOW on");
    s.settings.lastOkMs = now - 3 * 24 * H;
    p = BuildDatabasesPicture(s, now);
    Check(p.ageBig == "3 d" && p.ageFrac == 1.0 && p.ageTone == T::Warn, "3 days: past the interval, amber", p.ageBig);
    s.settings.lastOkMs = now - 9 * 24 * H;
    Check(BuildDatabasesPicture(s, now).ageTone == T::Bad, "9 days: red");
    s.settings.lastTryMs = now - H;
    s.settings.lastResult = "waiting for the destination: not connected";
    Check(BuildDatabasesPicture(s, now).problem == "Last try: waiting for the destination: not connected", "a failed try is shown");
    s.recording = true;
    Check(BuildDatabasesPicture(s, now).problem.find("A recording is running") == 0, "the recording hold is shown first");
    s.recording = false;

    s.running = true; s.stage = vlt::Stage::Copy; s.copied = 50; s.copyTotal = 100;
    p = BuildDatabasesPicture(s, now);
    Check(p.running && std::fabs(p.progress - 0.575) < 1e-6 && p.stageText == "copying to the destination" &&
          p.buttons[1].id == "CANCEL", "a run: its progress, stage and CANCEL", std::to_string(p.progress));
    s.running = false;

    tel.bytes = 8'500'000'000LL; tel.walBytes = 0; s.files[0] = tel;
    p = BuildDatabasesPicture(s, now);
    Check(p.gaugeTone == T::Warn && p.headTone == T::Warn, "over 80%: amber");
    tel.bytes = 14'000'000'000LL; s.files[0] = tel;
    p = BuildDatabasesPicture(s, now);
    Check(p.gaugeTone == T::Bad && p.gaugeFrac == 1.25 && p.headTone == T::Bad, "past the warning: red, the gauge held at 125%");
    Check(AgeText(40'000) == "40 s" && AgeText(12 * 60'000) == "12 min" && AgeText(47 * H) == "47 h" && AgeText(49 * H) == "2 d", "ages");
}

int main() {
    printf("Phase 206.0: databases, sizes and backups\n");
    TestSettings();
    TestWarning();
    TestNames();
    TestGoodRun();
    TestFailures();
    TestAuto();
    TestController();
    TestPicture();
    printf("%s (%d failed)\n", g_fail ? "FAIL" : "PASS", g_fail);
    return g_fail ? 1 : 0;
}
