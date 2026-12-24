#pragma once
// ============================================================
//  DatabasesView -- phase 206.0: the DB button's window
//
//  The owner (2026-12-19): "We need a button on the main application
//  screen called Databases. When you click this button it shows the
//  Databases and gives me options for backups." The rail calls it DB (a
//  rail label fits six letters); the window is titled Databases.
//
//    1. The list: each database, its size (with its WAL log), where it is
//       and what it is. The ones that grow count toward the warning.
//    2. BACK UP NOW: telemetry.db to the chosen destination, through
//       core/DatabaseVault.h's checked run, with its stage and progress.
//       Off while a recording runs; a recording that starts mid-run
//       cancels it. CANCEL stops it and leaves nothing behind.
//    3. DESTINATION...: a folder on a drive or a share (Elminster). The
//       app opens the picker; the choice is kept in rig.ini [Databases].
//    4. AUTO: OFF by default. On, it backs up at most every 24 h, when the
//       destination answers and nothing is recording; a destination that
//       is not connected only waits, quietly, and tries again later.
//    5. WARN AT: the size the growing databases are warned at (presets),
//       with a nearer warning at 80% of it. Once per session past it, the
//       app shows a notice; the window always shows it.
//
//  Pure: tests/databases_view.cpp runs every step on Linux with a fake
//  disk. The work runs on a thread of its own; the window reads View() at
//  its readout rate.
// ============================================================

#include <atomic>
#include <cstdio>
#include <algorithm>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "LinesView.h"
#include "../core/DatabaseVault.h"

namespace raduk::app {

namespace vlt = raduk::core::vault;

struct DatabasesState {
    std::vector<vlt::DbFile> files;
    bool read = false;              // at least one inventory has come back
    vlt::Settings settings;
    bool running = false, runAuto = false;
    vlt::Stage stage = vlt::Stage::Checking;
    long long copied = 0, copyTotal = 0;
    bool recording = false;
    std::string lastRun;            // this session's last run, one line
    bool lastRunOk = false;
};

struct DatabasesFormat {
    std::function<std::string(long long)> when;   // UTC ms to local "2026-12-19 08:12"
};

inline std::string WhenOr(const DatabasesFormat& f, long long ms) {
    if (ms <= 0) return "never";
    return f.when ? f.when(ms) : std::to_string(ms);
}

inline LinesView BuildDatabasesView(const DatabasesState& s, const DatabasesFormat& fmt = {}) {
    using T = ViewLine::Tone;
    LinesView v;
    auto line = [&](const std::string& t, ViewLine::Tone tone = ViewLine::Tone::Normal, bool heading = false) { v.lines.push_back({t, tone, heading}); };
    auto button = [&](const char* id, const std::string& label, bool on, ViewLine::Tone tone = ViewLine::Tone::Accent) {
        v.buttons.push_back({id, label, on, tone});
    };
    const auto& st = s.settings;
    const long long growing = vlt::GrowingBytes(s.files);
    const vlt::Warn warn = s.read ? vlt::WarnLevel(growing, st.warnGb) : vlt::Warn::None;
    const std::string limit = vlt::GbText(st.warnGb) + " GB";

    bool haveTelemetry = false;
    for (const auto& f : s.files) if (f.backedUp && f.exists) haveTelemetry = true;

    if (s.running) {
        char pct[16] = "";
        if (s.stage == vlt::Stage::Copy && s.copyTotal > 0)
            snprintf(pct, sizeof(pct), " (%d%%)", (int)(100.0 * (double)s.copied / (double)s.copyTotal));
        v.headline = std::string(s.runAuto ? "Auto backup: " : "Backing up: ") + vlt::StageText(s.stage) + pct;
    } else if (!s.read) {
        v.headline = "Databases";
    } else if (warn == vlt::Warn::Over) {
        v.headline = "Databases: " + vlt::SizeText(growing) + ", past the " + limit + " warning";
    } else if (warn == vlt::Warn::Near) {
        v.headline = "Databases: " + vlt::SizeText(growing) + ", near the " + limit + " warning";
    } else {
        v.headline = "Databases: " + vlt::SizeText(growing);
    }

    line("Databases", T::Accent, true);
    if (!s.read) line("Reading sizes...", T::Dim);
    for (const auto& f : s.files) {
        if (!f.exists) {
            line(f.name + "  not made yet", T::Dim);
            line("    " + f.path + ": " + f.role, T::Dim);
            continue;
        }
        std::string t = f.name + "  " + vlt::SizeText(f.Total());
        if (f.walBytes > 0) t += " (" + vlt::SizeText(f.walBytes) + " of it in its WAL log)";
        line(t, f.backedUp ? T::Normal : T::Dim);
        line("    " + f.path + ": " + f.role, T::Dim);
    }
    if (warn == vlt::Warn::Over)
        line("The databases that grow are " + vlt::SizeText(growing) + ", past the " + limit +
             " warning. Nothing is deleted: pruning old data is planned for later. WARN raises the limit.", T::Bad);
    else if (warn == vlt::Warn::Near)
        line("The databases that grow are " + vlt::SizeText(growing) + ", over 80% of the " + limit + " warning.", T::Warn);

    line("Backups", T::Accent, true);
    if (st.destination.empty())
        line("Destination: none yet. DESTINATION... picks a folder on a drive or a share on Elminster.", T::Warn);
    else
        line("Destination: " + vlt::JoinPath(st.destination, vlt::kFolderName) +
             (vlt::IsNetworkPath(st.destination) ? " (a network share)" : ""));
    if (st.lastOkMs > 0)
        line("Last backup: " + WhenOr(fmt, st.lastOkMs) + ", " + vlt::SizeText(st.lastBytes) + ", checked: " + st.lastFile,
             T::Good);
    else
        line("Last backup: never", T::Dim);
    if (!st.lastResult.empty() && st.lastTryMs > st.lastOkMs)
        line("Last try, " + WhenOr(fmt, st.lastTryMs) + ": " + st.lastResult, T::Warn);
    if (!s.lastRun.empty()) line("This session: " + s.lastRun, s.lastRunOk ? T::Good : T::Warn);
    if (st.autoOn)
        line("Auto backup: ON, at most every " + std::to_string(st.everyHours) +
             " h, when the destination is connected and nothing is recording.");
    else
        line("Auto backup: OFF (the default). BACK UP NOW when the drive is connected or Elminster is on.", T::Dim);
    line("Warning at " + limit + ". Keeps the newest " +
         (st.keep > 0 ? std::to_string(st.keep) + " backups" : std::string("backups, all of them")) +
         " at the destination.", T::Dim);
    if (s.recording) line("A recording is running: backups wait until it stops.", T::Warn);

    button("REFRESH", "REFRESH", !s.running, T::Normal);
    if (s.running) button("CANCEL", "CANCEL", true, T::Warn);
    else button("BACKUP", "BACK UP NOW", !s.recording && !st.destination.empty() && haveTelemetry);
    button("DEST", "DESTINATION...", !s.running, T::Normal);
    button("AUTO", st.autoOn ? "AUTO: ON" : "AUTO: OFF", !s.running && (st.autoOn || !st.destination.empty()),
           st.autoOn ? T::Good : T::Normal);
    button("WARN", "WARN AT " + limit, true, T::Normal);
    return v;
}

// ── 2026-12-23: the picture ─────────────────────────────────────
// The owner: "the DATABASE button now returns a written summary. Replace
// it with a graphical summary plus action buttons." The same state, drawn
// (gui/DatabasesWindow.h): a gauge of the growing databases against the
// warning, a bar per database, a backup card (how long since the last
// good backup against the auto interval, where it goes, AUTO, a run's
// progress) and the action buttons, which are BuildDatabasesView's own,
// so Press() and its rules are unchanged.
struct DbBar {
    std::string name, size, note;   // "telemetry.db", "1.2 GB", "WAL 3 MB" / "no backup needed" / "not made yet"
    double frac = 0.0;              // its size against the largest (0..1)
    double walFrac = 0.0;           // the WAL's share of the bar (0..frac)
    bool exists = false, grows = false;
};
struct DatabasesPicture {
    std::string headline;
    ViewLine::Tone headTone = ViewLine::Tone::Normal;
    bool read = false;
    // The gauge: the growing databases against the warning.
    double gaugeFrac = 0.0;         // growing / limit, 0..1.25 (past 1: over)
    std::string gaugeBig, gaugeSmall;   // "1.2 GB", "of the 25 GB warning (5%)"
    ViewLine::Tone gaugeTone = ViewLine::Tone::Good;
    std::vector<DbBar> bars;
    // The backup card.
    std::string ageBig, ageSmall;   // "2 d" / "never", "since the last backup"
    double ageFrac = 0.0;           // the age against the auto interval, 0..1 (1: due or never)
    ViewLine::Tone ageTone = ViewLine::Tone::Bad;
    std::string lastLine;           // "2026-12-21 08:12, 1.2 GB, checked"
    std::string dest;               // the folder, or "no destination yet"
    ViewLine::Tone destTone = ViewLine::Tone::Warn;
    std::string autoText;           // "AUTO ON: every 24 h" / "AUTO OFF"
    std::string problem;            // the last failed try, or the recording hold
    bool running = false;
    double progress = -1.0;         // 0..1 over the run's stages, -1 when not running
    std::string stageText;
    std::vector<ViewButton> buttons;
};

// "40 s", "12 min", "5 h", "3 d"
inline std::string AgeText(long long ms) {
    if (ms < 0) ms = 0;
    const long long s = ms / 1000;
    char b[32];
    if (s < 60) std::snprintf(b, sizeof b, "%lld s", s);
    else if (s < 3600) std::snprintf(b, sizeof b, "%lld min", s / 60);
    else if (s < 48 * 3600) std::snprintf(b, sizeof b, "%lld h", s / 3600);
    else std::snprintf(b, sizeof b, "%lld d", s / 86400);
    return b;
}

// A run's place over its stages, the copy by its bytes.
inline double StageProgress(vlt::Stage st, long long copied, long long total) {
    using S = vlt::Stage;
    switch (st) {
        case S::Checking: return 0.02;
        case S::Snapshot: return 0.10;
        case S::Verify:   return 0.25;
        case S::Copy:     return 0.30 + 0.55 * (total > 0 ? (double)copied / (double)total : 0.0);
        case S::Compare:  return 0.88;
        case S::Tidy:     return 0.96;
        case S::Done:     return 1.0;
    }
    return 0.0;
}

inline DatabasesPicture BuildDatabasesPicture(const DatabasesState& s, long long nowMs, const DatabasesFormat& fmt = {}) {
    using T = ViewLine::Tone;
    DatabasesPicture p;
    const LinesView v = BuildDatabasesView(s, fmt);
    p.headline = v.headline;
    p.buttons = v.buttons;
    p.read = s.read;
    const auto& st = s.settings;
    const long long growing = vlt::GrowingBytes(s.files);
    const vlt::Warn warn = s.read ? vlt::WarnLevel(growing, st.warnGb) : vlt::Warn::None;
    p.headTone = warn == vlt::Warn::Over ? T::Bad : warn == vlt::Warn::Near ? T::Warn : T::Normal;

    const double limitBytes = st.warnGb * 1e9;
    const double frac = limitBytes > 0 ? (double)growing / limitBytes : 0.0;
    p.gaugeFrac = (std::max)(0.0, (std::min)(1.25, frac));
    p.gaugeBig = s.read ? vlt::SizeText(growing) : "...";
    char b[96];
    std::snprintf(b, sizeof b, "of the %s GB warning (%.0f%%)", vlt::GbText(st.warnGb).c_str(), 100.0 * frac);
    p.gaugeSmall = s.read ? b : "reading sizes";
    p.gaugeTone = warn == vlt::Warn::Over ? T::Bad : warn == vlt::Warn::Near ? T::Warn : T::Good;

    long long largest = 1;
    for (const auto& f : s.files) if (f.exists) largest = (std::max)(largest, f.Total());
    for (const auto& f : s.files) {
        DbBar bar;
        bar.name = f.name;
        bar.exists = f.exists;
        bar.grows = f.backedUp;
        if (!f.exists) { bar.size = "-"; bar.note = "not made yet"; p.bars.push_back(bar); continue; }
        bar.size = vlt::SizeText(f.Total());
        bar.frac = (double)f.Total() / (double)largest;
        bar.walFrac = (double)f.walBytes / (double)largest;
        if (f.walBytes > 0) bar.note = "WAL " + vlt::SizeText(f.walBytes);
        else if (!f.backedUp) bar.note = "no backup needed";
        p.bars.push_back(bar);
    }

    const long long every = (long long)(std::max)(1, st.everyHours) * 3600LL * 1000LL;
    if (st.lastOkMs > 0) {
        const long long age = (std::max)(0LL, nowMs - st.lastOkMs);
        p.ageBig = AgeText(age);
        p.ageSmall = "since the last backup";
        p.ageFrac = (std::min)(1.0, (double)age / (double)every);
        p.ageTone = age <= every ? T::Good : age <= 7LL * 24 * 3600 * 1000 ? T::Warn : T::Bad;
        p.lastLine = WhenOr(fmt, st.lastOkMs) + ", " + vlt::SizeText(st.lastBytes) + ", checked";
    } else {
        p.ageBig = "never";
        p.ageSmall = "backed up";
        p.ageFrac = 1.0;
        p.ageTone = T::Bad;
        p.lastLine = "no backup yet";
    }
    if (st.destination.empty()) { p.dest = "no destination yet"; p.destTone = T::Warn; }
    else {
        p.dest = vlt::JoinPath(st.destination, vlt::kFolderName) + (vlt::IsNetworkPath(st.destination) ? " (network)" : "");
        p.destTone = T::Normal;
    }
    p.autoText = st.autoOn ? "AUTO ON: every " + std::to_string(st.everyHours) + " h" : "AUTO OFF";
    if (s.recording) p.problem = "A recording is running: backups wait until it stops";
    else if (!st.lastResult.empty() && st.lastTryMs > st.lastOkMs) p.problem = "Last try: " + st.lastResult;
    else if (!s.lastRun.empty() && !s.lastRunOk) p.problem = s.lastRun;
    p.running = s.running;
    if (s.running) {
        p.progress = StageProgress(s.stage, s.copied, s.copyTotal);
        p.stageText = vlt::StageText(s.stage);
    }
    return p;
}

class DatabasesController {
public:
    struct Io {
        std::function<std::vector<vlt::DbFile>()> inventory;
        vlt::Io backup;
        std::function<void(const vlt::Settings&)> save;
        std::function<long long()> now;            // UTC ms
        std::function<void(const std::string&)> log;
        std::string database;                      // telemetry.db
        std::string stagingDir;
        DatabasesFormat format;
    };
    struct Notice { bool warn = false; std::string text; };

    DatabasesController(Io io, vlt::Settings settings) : m_io(std::move(io)) { m_s.settings = std::move(settings); }
    ~DatabasesController() { Cancel("the app is closing"); Join(); }
    DatabasesController(const DatabasesController&) = delete;
    DatabasesController& operator=(const DatabasesController&) = delete;

    LinesView View() const { std::lock_guard<std::mutex> lk(m_mx); return BuildDatabasesView(m_s, m_io.format); }
    DatabasesState State() const { std::lock_guard<std::mutex> lk(m_mx); return m_s; }
    DatabasesPicture Picture() const {   // 2026-12-23: the window's picture
        std::lock_guard<std::mutex> lk(m_mx);
        return BuildDatabasesPicture(m_s, m_io.now ? m_io.now() : 0, m_io.format);
    }
    bool Busy() const { return m_busy.load(); }

    // A button's id. DEST is the app's (it opens the folder picker, then
    // SetDestination). False when the button is not on now.
    bool Press(const std::string& id) {
        const LinesView v = View();
        const auto* b = v.Button(id);
        if (!b || !b->enabled) return false;
        if (id == "CANCEL") { Cancel("cancelled"); return true; }
        if (id == "WARN") {
            std::lock_guard<std::mutex> lk(m_mx);
            m_s.settings.warnGb = vlt::NextWarnGb(m_s.settings.warnGb);
            m_warned = false;
            SaveLocked();
            return true;
        }
        if (m_busy.load()) return false;
        if (id == "REFRESH") { Start([this] { ReadSizes(); }); return true; }
        if (id == "AUTO") {
            std::lock_guard<std::mutex> lk(m_mx);
            m_s.settings.autoOn = !m_s.settings.autoOn;
            SaveLocked();
            Log(std::string("auto backup ") + (m_s.settings.autoOn ? "on" : "off"));
            return true;
        }
        if (id == "BACKUP") { StartBackup(false); return true; }
        return false;
    }

    bool SetDestination(const std::string& folder) {
        if (m_busy.load() || folder.empty()) return false;
        std::lock_guard<std::mutex> lk(m_mx);
        if (m_s.running) return false;
        m_s.settings.destination = folder;
        SaveLocked();
        Log("destination " + folder);
        return true;
    }

    // Called from the main loop: the recording state, and the auto backup.
    void Tick(bool recording) {
        bool start = false;
        {
            std::lock_guard<std::mutex> lk(m_mx);
            const bool began = recording && !m_s.recording;
            m_s.recording = recording;
            if (began && m_s.running) { m_cancelWhy = "a recording started"; m_cancel = true; }
            vlt::AutoInput in;
            in.on = m_s.settings.autoOn;
            in.destinationSet = !m_s.settings.destination.empty();
            in.recording = recording;
            in.busy = m_busy.load() || m_s.running;
            in.nowMs = m_io.now ? m_io.now() : 0;
            in.lastOkMs = m_s.settings.lastOkMs;
            in.lastTryMs = m_s.settings.lastTryMs;
            in.everyHours = m_s.settings.everyHours;
            start = vlt::DecideAuto(in).go;
        }
        if (start) StartBackup(true);
    }

    // Notices for the app's notification bar, each once.
    std::vector<Notice> TakeNotices() {
        std::lock_guard<std::mutex> lk(m_mx);
        std::vector<Notice> out;
        out.swap(m_notices);
        return out;
    }

    void Cancel(const std::string& why) {
        std::lock_guard<std::mutex> lk(m_mx);
        if (m_s.running) { m_cancelWhy = why; m_cancel = true; }
    }
    void Join() { if (m_worker.joinable()) m_worker.join(); }

private:
    void Log(const std::string& s) { if (m_io.log) m_io.log(s); }
    void SaveLocked() { if (m_io.save) m_io.save(m_s.settings); }

    void Start(std::function<void()> f) {
        Join();
        m_busy = true;
        m_worker = std::thread([this, f] { f(); m_busy = false; });
    }

    void StartBackup(bool isAuto) {
        if (m_busy.load()) return;
        {
            std::lock_guard<std::mutex> lk(m_mx);
            if (m_s.recording) return;
            m_s.running = true;
            m_s.runAuto = isAuto;
            m_s.stage = vlt::Stage::Checking;
            m_s.copied = m_s.copyTotal = 0;
            m_cancel = false;
            m_cancelWhy.clear();
        }
        Start([this, isAuto] { Backup(isAuto); });
    }

    void ReadSizes() {
        std::vector<vlt::DbFile> files = m_io.inventory ? m_io.inventory() : std::vector<vlt::DbFile>{};
        std::lock_guard<std::mutex> lk(m_mx);
        m_s.files = std::move(files);
        m_s.read = true;
        const long long g = vlt::GrowingBytes(m_s.files);
        const vlt::Warn w = vlt::WarnLevel(g, m_s.settings.warnGb);
        if (w == vlt::Warn::Over && !m_warned) {
            m_warned = true;
            m_notices.push_back({true, "DATABASES: " + vlt::SizeText(g) + ", past the " +
                                       vlt::GbText(m_s.settings.warnGb) + " GB warning (DB on the rail)"});
            Log("size " + vlt::SizeText(g) + " past the warning");
        }
    }

    void Backup(bool isAuto) {
        vlt::Request rq;
        {
            std::lock_guard<std::mutex> lk(m_mx);
            rq.database = m_io.database;
            rq.stagingDir = m_io.stagingDir;
            rq.destination = m_s.settings.destination;
            rq.keep = m_s.settings.keep;
        }
        Log(std::string(isAuto ? "auto " : "") + "backup to " + rq.destination);
        vlt::Progress pr;
        pr.stage = [this](vlt::Stage s) { std::lock_guard<std::mutex> lk(m_mx); m_s.stage = s; };
        pr.bytes = [this](long long d, long long t) { std::lock_guard<std::mutex> lk(m_mx); m_s.copied = d; m_s.copyTotal = t; };
        const vlt::Result r = vlt::RunBackup(m_io.backup, rq, m_cancel,
            [this] { std::lock_guard<std::mutex> lk(m_mx); return m_cancelWhy; }, pr);
        {
            std::lock_guard<std::mutex> lk(m_mx);
            const long long now = m_io.now ? m_io.now() : 0;
            auto& st = m_s.settings;
            st.lastTryMs = now;
            std::string text;
            if (r.ok) {
                st.lastOkMs = now;
                st.lastBytes = r.bytes;
                st.lastFile = r.file;
                st.lastResult.clear();
                text = "backed up " + vlt::SizeText(r.bytes) + " to " + r.file + ", checked";
                if (!r.removedOld.empty()) text += "; removed " + std::to_string(r.removedOld.size()) + " older";
            } else {
                st.lastResult = (isAuto && r.unreachable) ? "waiting for the destination: " + r.why : r.why;
                text = r.why;
            }
            if (!r.leftBehind.empty()) {
                text += "; could not remove " + r.leftBehind.front() +
                        (r.leftBehind.size() > 1 ? " and " + std::to_string(r.leftBehind.size() - 1) + " more" : "");
            }
            m_s.running = false;
            m_s.lastRun = text;
            m_s.lastRunOk = r.ok && r.leftBehind.empty();
            SaveLocked();
            // An auto run that only found the destination unplugged stays quiet.
            if (!(isAuto && r.unreachable))
                m_notices.push_back({!r.ok, std::string(isAuto ? "AUTO BACKUP: " : "BACKUP: ") + text});
            Log(std::string(r.ok ? "ok: " : "not made: ") + text);
        }
        ReadSizes();
    }

    Io m_io;
    mutable std::mutex m_mx;
    DatabasesState m_s;
    std::atomic<bool> m_cancel{false};
    std::string m_cancelWhy;
    std::atomic<bool> m_busy{false};
    bool m_warned = false;
    std::vector<Notice> m_notices;
    std::thread m_worker;
};

} // namespace raduk::app
