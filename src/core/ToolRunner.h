#pragma once
// The command-line tools, run inside RadukCapture.exe (2026-11-28).
//
// The owner: everything is launched from RadukCapture.exe, never a separate
// executable. fits2ser, ser_drop_audit, phemu_lightcurve and focus_replay
// (stack_replay joined them in 3.3.148, phase 183.0; tier_move in 3.3.168, 183.7; quick_stack, 183.2a;
// stack_compare and stack_harness, 183.3)
// were each a main() built beside the app; their code is here unchanged
// except that output goes to a string rather than the console, so the app's
// TOOLS window (gui/ToolsWindow.h) runs them and shows what they say.
// Arguments are the old command line without the program name.
//
// Pure: no Windows. tests/tool_runner.cpp.

#include "core/FitsToSer.h"
#include "core/SerDropAudit.h"
#include "core/FocusReplay.h"
#include "core/FocusTempModel.h"
#include "core/MoonPhotometry.h"
#include "core/SerReader.h"
#include "core/QuickStack.h"
#include "core/StackHarness.h"
#include "core/StackReplay.h"
#include "core/TierMover.h"

#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <sstream>
#include <string>
#include <vector>

namespace raduk::core::tools {

struct ToolOut {
    std::string text;
    void put(const char* fmt, ...) {
        char buf[4096];
        va_list ap; va_start(ap, fmt);
        std::vsnprintf(buf, sizeof buf, fmt, ap);
        va_end(ap);
        text += buf;
    }
};
struct ToolArgError {};

// argv as the old main() saw it: argv[0] is the tool's name.
struct Argv {
    std::vector<std::string> s;
    std::vector<const char*> p;
    Argv(const char* name, const std::vector<std::string>& args) : s(args) {
        s.insert(s.begin(), name);
        for (auto& x : s) p.push_back(x.c_str());
        p.push_back(nullptr);
    }
};

// ── fits2ser ──
inline int RunFits2Ser(const std::vector<std::string>& args, ToolOut& o) {
    Argv av("fits2ser", args);
    const int argc = (int)args.size() + 1;
    const char* const* argv = av.p.data();
    (void)argc; (void)argv;
    try {

    if (argc < 2) {
        o.put("usage: fits2ser <in.fits> [out.ser] [--header]\n");
        return 2;
    }
    std::string in = argv[1], out;
    bool header = false;
    for (int i = 2; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--header") header = true; else out = a;
    }
    if (out.empty()) {
        out = in;
        const size_t dot = out.find_last_of('.');
        if (dot != std::string::npos) out.erase(dot);
        out += ".ser";
    }
    if (header) {
        FILE* f = fopen(in.c_str(), "rb");
        if (!f) { o.put("cannot open %s\n", in.c_str()); return 1; }
        const auto h = raduk::core::fits2ser::ReadHeader(f);
        fclose(f);
        for (const auto& c : h.cards) if (!c.empty()) o.put("%s\n", c.c_str());
        return h.ok ? 0 : 1;
    }
    return raduk::core::fits2ser::Convert(in, out, [&](const char* s) { o.put("%s\n", s); }) ? 0 : 1;
}

    catch (const ToolArgError&) { return 2; }
}

// ── ser_drop_audit ──
inline int RunSerDropAudit(const std::vector<std::string>& args, ToolOut& o) {
    Argv av("ser_drop_audit", args);
    const int argc = (int)args.size() + 1;
    const char* const* argv = av.p.data();
    (void)argc; (void)argv;
    try {

    if (argc < 2) {
        o.put("usage: ser_drop_audit <file.ser> [more.ser ...]\n");
        return 2;
    }
    int bad = 0;
    for (int i = 1; i < argc; ++i) {
        const raduk::core::SerAudit a = raduk::core::AuditSer(argv[i]);
        o.text += raduk::core::AuditText(a, argv[i]);
        if (!a.ok) ++bad;
    }
    return bad ? 1 : 0;
}

    catch (const ToolArgError&) { return 2; }
}

// ── stack_replay (phase 183.0) ──
// A SER through phase 74's live stacker, plus a global best-N% stack.
// Writes <file>.replay.csv and three PPMs beside the recording unless
// --no-files.
inline int RunStackReplay(const std::vector<std::string>& args, ToolOut& o) {
    if (args.empty()) {
        o.put("usage: stack_replay <file.ser> [--depth 3|5|10] [--frames N] [--percent P] [--no-files]\n");
        return 2;
    }
    raduk::core::stackreplay::Options opt;
    std::string path;
    bool files = true;
    for (size_t i = 0; i < args.size(); ++i) {
        const std::string& a = args[i];
        auto next = [&]() -> const char* {
            if (i + 1 >= args.size()) { o.put("%s needs a value\n", a.c_str()); throw ToolArgError{}; }
            return args[++i].c_str();
        };
        try {
            if      (a == "--depth")    opt.depth = std::atoi(next());
            else if (a == "--frames")   opt.maxFrames = std::atoll(next());
            else if (a == "--percent")  opt.percent = std::atof(next());
            else if (a == "--no-files") files = false;
            else if (!a.empty() && a[0] == '-') { o.put("unknown option %s\n", a.c_str()); return 2; }
            else path = a;
        } catch (const ToolArgError&) { return 2; }
    }
    if (path.empty()) { o.put("no .ser given\n"); return 2; }
    const auto r = raduk::core::stackreplay::Run(path, opt);
    o.text += raduk::core::stackreplay::Report(r, path, opt);
    if (!r.ok) return 1;
    if (files) {
        std::string base = path;
        const size_t dot = base.find_last_of('.');
        if (dot != std::string::npos && base.find_first_of("\\/", dot) == std::string::npos) base.erase(dot);
        namespace sr = raduk::core::stackreplay;
        std::ofstream(base + ".replay.csv") << sr::Csv(r);
        const bool a = sr::WritePpm(base + ".replay-best-frame.ppm", r.bestRgb, r.width, r.height);
        const bool b = sr::WritePpm(base + ".replay-live-stack.ppm", r.liveRgb, r.width, r.height);
        const bool c = sr::WritePpm(base + ".replay-global-stack.ppm", r.globalRgb, r.width, r.height);
        o.put("\n  wrote %s.replay.csv%s%s%s\n", base.c_str(), a ? ", best frame" : "",
              b ? ", live stack" : "", c ? ", global stack (.ppm)" : "");
    }
    return 0;
}

// ── quick_stack (phase 183.2a) ──
// A finished SER stacked globally: every frame ranked, the best N%
// registered on the best frame and averaged at 16 bits. Writes
// <file>_quickstackN.fits, .csv (every frame) and .ppm (a preview).
inline int RunQuickStack(const std::vector<std::string>& args, ToolOut& o) {
    namespace qs = raduk::core::quickstack;
    if (args.empty()) { o.put("usage: quick_stack <file.ser> [--percent P] [--frames N] [--no-files]\n"); return 2; }
    qs::Options opt;
    std::string path;
    bool files = true;
    for (size_t i = 0; i < args.size(); ++i) {
        const std::string& a = args[i];
        if (a == "--percent" || a == "--frames") {
            if (i + 1 >= args.size()) { o.put("%s needs a value\n", a.c_str()); return 2; }
            if (a == "--percent") opt.percent = std::atof(args[++i].c_str());
            else opt.maxFrames = std::atoll(args[++i].c_str());
        }
        else if (a == "--no-files") files = false;
        else if (!a.empty() && a[0] == '-') { o.put("unknown option %s\n", a.c_str()); return 2; }
        else path = a;
    }
    if (path.empty()) { o.put("no .ser given\n"); return 2; }
    if (!(opt.percent >= 1.0 && opt.percent <= 100.0)) { o.put("--percent: 1 to 100\n"); return 2; }
    const auto r = qs::Run(path, opt);
    o.text += qs::Report(r, path, opt.percent);
    if (!r.ok) return 1;
    if (files) {
        const std::string fits = qs::SaveOutputs(r, path, opt.percent);
        if (fits.empty()) { o.put("  could not write the stack beside %s\n", path.c_str()); return 1; }
        o.put("  wrote %s (16-bit, unsharpened), and .csv, .ppm beside it\n", fits.c_str());
    }
    return 0;
}

// ── stack_compare and stack_harness (phase 183.3) ──
// QUICK STACK against AutoStakkert on the same recording (StackHarness.h).
// Running AutoStakkert needs Windows: the app sets this hook before a
// tool runs (main.cpp). Empty, the harness uses only output already there.
inline std::function<bool(const std::string& ser, std::string& err)>& AutoStakkertHook() {
    static std::function<bool(const std::string&, std::string&)> h;
    return h;
}

inline int RunStackCompare(const std::vector<std::string>& args, ToolOut& o) {
    namespace sh = raduk::core::stackharness;
    const char* usage = "usage: stack_compare <file.ser> [--as <AutoStakkert image>] [--percent P] [--no-files] [--no-autostakkert]\n";
    std::string ser, asImage;
    double percent = 25.0;
    bool files = true, runAs = true;
    for (size_t i = 0; i < args.size(); ++i) {
        const std::string& a = args[i];
        if (a == "--as" || a == "--percent") {
            if (i + 1 >= args.size()) { o.put("%s needs a value\n", a.c_str()); return 2; }
            if (a == "--as") asImage = args[++i]; else percent = std::atof(args[++i].c_str());
        }
        else if (a == "--no-files") files = false;
        else if (a == "--no-autostakkert") runAs = false;
        else if (!a.empty() && a[0] == '-') { o.put("unknown option %s\n%s", a.c_str(), usage); return 2; }
        else ser = a;
    }
    if (ser.empty()) { o.put("%s", usage); return 2; }
    if (!(percent >= 1.0 && percent <= 100.0)) { o.put("--percent: 1 to 100\n"); return 2; }
    sh::Hooks hk;
    if (runAs) hk.runAutoStakkert = AutoStakkertHook();
    hk.log = [&](const std::string& s) { o.put("  %s\n", s.c_str()); };
    const sh::RunRow row = sh::RunOne(ser, "", percent, asImage, files, hk);
    o.put("stack_compare %s\n", ser.c_str());
    if (!row.asImage.empty()) o.put("  AutoStakkert: %s%s\n", row.asImage.c_str(), row.ranAs ? " (run now)" : "");
    if (row.frames) o.put("  QUICK STACK best %d%%: %d of %d frames\n", row.percent, row.used, row.frames);
    if (!row.error.empty() && !row.cmp.ok && row.cmp.error.empty()) { o.put("  failed: %s\n", row.error.c_str()); return 1; }
    o.text += sh::Text(row.cmp);
    if (files && row.cmp.ok) o.put("  wrote %s_harness.txt and .ppm (QUICK STACK left, AutoStakkert right)\n", raduk::core::quickstack::BaseOf(ser).c_str());
    return row.cmp.ok ? 0 : 1;
}

inline int RunStackHarness(const std::vector<std::string>& args, ToolOut& o) {
    namespace sh = raduk::core::stackharness;
    const char* usage = "usage: stack_harness [<captures folder> ...] [--samples <samples folder>] [--only <text>] [--no-files] [--no-autostakkert]\n";
    std::vector<std::string> roots, sampleRoots;
    std::string only;
    bool files = true, runAs = true;
    for (size_t i = 0; i < args.size(); ++i) {
        const std::string& a = args[i];
        if (a == "--only") {
            if (i + 1 >= args.size()) { o.put("--only needs a value\n"); return 2; }
            only = args[++i];
        }
        else if (a == "--samples") {   // phase 196.2: the clips kept beside telemetry.db
            if (i + 1 >= args.size()) { o.put("--samples needs a folder\n"); return 2; }
            sampleRoots.push_back(args[++i]);
        }
        else if (a == "--no-files") files = false;
        else if (a == "--no-autostakkert") runAs = false;
        else if (!a.empty() && a[0] == '-') { o.put("unknown option %s\n%s", a.c_str(), usage); return 2; }
        else roots.push_back(a);
    }
    if (roots.empty() && sampleRoots.empty()) { o.put("%s", usage); return 2; }
    sh::Hooks hk;
    if (runAs) hk.runAutoStakkert = AutoStakkertHook();
    hk.log = [&](const std::string& s) { o.put("  %s\n", s.c_str()); };
    auto report = [&](const sh::RunRow& row) {
        if (!row.asImage.empty()) o.put("  AutoStakkert: %s%s\n", row.asImage.c_str(), row.ranAs ? " (run now)" : "");
        if (row.frames) o.put("  QUICK STACK best %d%%: %d of %d frames\n", row.percent, row.used, row.frames);
        if (row.cmp.ok || !row.cmp.error.empty()) o.text += sh::Text(row.cmp);
        else o.put("  not compared: %s\n", row.error.c_str());
    };
    std::vector<sh::RunRow> rows, clipRows;
    if (!roots.empty()) {
        o.put("stack_harness: the fixed test set (Phase183-Plan-Stacking.md), QUICK STACK against AutoStakkert\n");
        for (const auto& e : sh::FixedSet()) {
            if (!only.empty() && std::string(e.file).find(only) == std::string::npos) continue;
            const std::string path = sh::FindRecording(roots, e.file);
            o.put("\n%s: %s\n", e.target, e.file);
            if (path.empty()) {
                sh::RunRow row;
                row.ser = e.file; row.target = e.target; row.error = "not found under the folders given";
                o.put("  not found under the folders given\n");
                rows.push_back(row);
                continue;
            }
            sh::RunRow row = sh::RunOne(path, e.target, 25.0, "", files, hk);
            report(row);
            rows.push_back(row);
        }
        o.put("\n%s\n", sh::GateText(rows).c_str());
    }
    for (const auto& sr : sampleRoots) {
        o.put("\nstack_harness: pixel sample clips under %s (phase 196.2)\n", sr.c_str());
        for (const auto& c : sh::FindSampleClips(sr)) {
            const std::string name = std::filesystem::path(c.ser).filename().string();
            if (!only.empty() && name.find(only) == std::string::npos) continue;
            o.put("\n%s: %s\n", c.target.c_str(), name.c_str());
            sh::RunRow row = sh::RunOne(c.ser, c.target, 25.0, "", files, hk);
            report(row);
            clipRows.push_back(row);
        }
    }
    if (!sampleRoots.empty()) o.put("\n%s\n", sh::ClipsText(clipRows).c_str());
    rows.insert(rows.end(), clipRows.begin(), clipRows.end());
    if (files) {
        const std::string folder = roots.empty() ? sampleRoots.front() : roots.front();
        const std::string csv = (std::filesystem::path(folder) / ("stack-harness-" + sh::StampNow() + ".csv")).string();
        std::ofstream f(csv);
        if (f << sh::Csv(rows)) o.put("results: %s\n", csv.c_str());
        else o.put("could not write %s\n", csv.c_str());
    }
    int compared = 0;
    for (const auto& r : rows) compared += r.cmp.ok ? 1 : 0;
    return compared > 0 ? 0 : 1;
}

// ── tier_move (phase 183.7) ──
// One pass of the archive mover by hand: every file in <fast> older than
// two minutes to the same place under <slow>, verified before the
// original is freed. --dry-run says what would happen and touches nothing.
inline int RunTierMove(const std::vector<std::string>& args, ToolOut& o) {
    namespace tm = raduk::core::tiermover;
    const char* usage = "usage: tier_move <fast folder> <slow folder> [--keep all|\"best N\"] [--dry-run] [--min-age S]\n";
    tm::Config c;
    std::vector<std::string> folders;
    bool sameDriveOk = false;   // tests: CI has one drive
    for (size_t i = 0; i < args.size(); ++i) {
        const std::string& a = args[i];
        if (a == "--dry-run") c.dryRun = true;
        else if (a == "--same-drive-ok") sameDriveOk = true;
        else if (a == "--keep" || a == "--min-age") {
            if (i + 1 >= args.size()) { o.put("%s needs a value\n", a.c_str()); return 2; }
            const std::string v = args[++i];
            if (a == "--min-age") c.minAgeSec = (std::max)(0, std::atoi(v.c_str()));
            else if (!tm::ParsePolicy(v, c.policy)) {
                o.put("--keep: \"%s\" is not all or best N (N from 1 to 90)\n", v.c_str());
                return 2;
            }
        }
        else if (!a.empty() && a[0] == '-') { o.put("unknown option %s\n%s", a.c_str(), usage); return 2; }
        else folders.push_back(a);
    }
    if (folders.size() != 2) { o.put("%s", usage); return 2; }
    c.fastRoot = folders[0];
    c.slowRoot = folders[1];
    if (!sameDriveOk && tm::SameDrive(c.fastRoot, c.slowRoot)) {
        o.put("tier_move: both folders are on %s; moving would free nothing\n", raduk::core::VolumeOf(c.fastRoot).c_str());
        return 2;
    }
    o.put("tier_move %s -> %s, %s%s\n", c.fastRoot.c_str(), c.slowRoot.c_str(),
          tm::PolicyText(c.policy).c_str(), c.dryRun ? " (dry run)" : "");
    tm::Hooks hk;
    hk.log = [&](const std::string& s) { o.put("  %s\n", s.c_str()); };
    const tm::PassResult r = tm::RunPass(c, hk);
    o.put("%s\n", tm::Summary(r).c_str());
    if (!r.ok) return 1;
    if (!c.dryRun) o.put("ledger: %s\n", tm::LedgerPath(c.slowRoot).c_str());
    return r.failed > 0 ? 1 : 0;
}

// ── focus_replay ──
inline int RunFocusReplay(const std::vector<std::string>& args, ToolOut& o) {
    Argv av("focus_replay", args);
    const int argc = (int)args.size() + 1;
    const char* const* argv = av.p.data();
    (void)argc; (void)argv;
    try {

    if (argc < 2) {
        o.put("usage: focus_replay <focus_history.jsonl> [--temp]\n");
        return 2;
    }
    FILE* f = std::fopen(argv[1], "rb");
    if (!f) { o.put("cannot open %s\n", argv[1]); return 2; }
    std::string text; char buf[65536]; size_t n;
    while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0) text.append(buf, n);
    std::fclose(f);

    if (argc >= 3 && std::string(argv[2]) == "--temp") {
        // Phase 174.1: settled focus against focuser temperature, per target and filter.
        using namespace raduk::core::focustemp;
        const auto pts = PointsFromHistory(text);
        o.put("%zu point(s) with a settled position and a temperature\n\n", pts.size());
        o.put("%-34s %6s %15s %6s %13s %16s %9s %9s  %s\n", "target|filter", "points", "sweep/touch/hunt", "holds",
                    "temp C", "steps/C", "scatter", "holds<", "trust");
        for (const auto& f : FitAll(pts)) {
            char range[32] = "-", slope[32] = "-", sc[16] = "-", src[32], hb[16] = "-";
            if (f.points) std::snprintf(range, sizeof(range), "%.1f..%.1f", f.tMin, f.tMax);
            if (f.ok) { std::snprintf(slope, sizeof(slope), "%.1f+/-%.1f", f.slope, f.slopeSe); std::snprintf(sc, sizeof(sc), "%.0f", f.scatter); }
            if (std::isfinite(f.holdMaxSlope)) std::snprintf(hb, sizeof(hb), "%.0f", f.holdMaxSlope);
            std::snprintf(src, sizeof(src), "%d/%d/%d", f.sweeps, f.touches, f.searches);
            o.put("%-34s %6d %15s %6d %13s %16s %9s %9s  %s\n", f.key.c_str(), f.points, src, f.holds, range, slope, sc, hb,
                        f.confident ? "confident" : ("not yet: " + f.why).c_str());
        }
        return 0;
    }
    using namespace raduk::core::replay;
    const ReplayReport rep = ReplayHistory(text);
    o.put("%d line(s) read, %d unreadable, %zu sweep(s)\n\n", rep.linesRead, rep.linesBad, rep.sweeps.size());
    o.put("%-24s %-9s %9s %-22s %9s %-22s %9s %8s %8s\n", "sweep", "target", "recorded", "verdict",
                "today", "verdict", "settled", "err was", "err now");
    int better = 0, worse = 0, scored = 0;
    for (const auto& r : rep.sweeps) {
        char settled[16] = "-", ew[16] = "-", en[16] = "-";
        if (r.settledKnown) {
            std::snprintf(settled, sizeof(settled), "%d", r.settled);
            std::snprintf(ew, sizeof(ew), "%d", r.errRecorded);
            std::snprintf(en, sizeof(en), "%d", r.errReplayed);
            ++scored;
            if (r.errReplayed < r.errRecorded) ++better;
            if (r.errReplayed > r.errRecorded) ++worse;
        }
        o.put("%-24s %-9s %9d %-22s %9d %-22s %9s %8s %8s\n", r.id.c_str(), r.target.c_str(),
                    r.recorded, r.recordedVerdict.c_str(), r.replayed, r.replayedVerdict.c_str(), settled, ew, en);
    }
    const auto reg = Regressions(rep);
    o.put("\n%d sweep(s) with a settled position: today's rules nearer on %d, further on %d.\n",
                scored, better, worse);
    if (!reg.empty()) {
        o.put("REGRESSION: %zu sweep(s) end more than 50 steps further from where the owner settled:\n", reg.size());
        for (const auto& r : reg) o.put("  %s: %d -> %d steps\n", r.id.c_str(), r.errRecorded, r.errReplayed);
        return 1;
    }
    o.put("No regression.\n");
    return 0;
}

    catch (const ToolArgError&) { return 2; }
}
inline void PhemuUsage(ToolOut& o) {
    o.put(
        "usage: phemu_lightcurve <event.ser> --list [--frame N]\n"
        "       phemu_lightcurve <event.ser> --pair XA YA XB YB --ref XR YR [--sheet ID.txt]\n"
        "                        [--radius PX] [--bin SEC] [--out FILE]\n"
        "       phemu_lightcurve <event.ser> --pair-idx IA IB --ref-idx IR [same options]\n");
}

// "Clock before: PC clock 0.231 s behind UTC (...)" -> +0.231;
// "... ahead of UTC" -> negative; "clock not checked" -> none.
inline bool PhemuParseClockLine(const std::string& line, const char* label, double& offset) {
    if (line.rfind(label, 0) != 0) return false;
    const size_t at = line.find("PC clock ");
    if (at == std::string::npos) return false;
    const double v = atof(line.c_str() + at + 9);
    if (line.find(" behind UTC") != std::string::npos) { offset = v; return true; }
    if (line.find(" ahead of UTC") != std::string::npos) { offset = -v; return true; }
    return false;
}


// ── phemu_lightcurve ──
inline int RunPhemuLightcurve(const std::vector<std::string>& args, ToolOut& o) {
    Argv av("phemu_lightcurve", args);
    const int argc = (int)args.size() + 1;
    const char* const* argv = av.p.data();
    (void)argc; (void)argv;
    try {

    if (argc < 3) { PhemuUsage(o); return 2; }
    const std::string serPath = argv[1];
    bool list = false;
    int64_t listFrame = 0;
    bool havePair = false, haveRef = false, pairIdx = false, refIdx = false;
    double xa = 0, ya = 0, xb = 0, yb = 0, xr = 0, yr = 0;
    int ia = -1, ib = -1, ir = -1;
    std::string sheetPath, outPath;
    moonphot::Config cfg;
    for (int i = 2; i < argc; ++i) {
        const std::string a = argv[i];
        auto need = [&](int n) { if (i + n >= argc) { PhemuUsage(o); throw ToolArgError(); } };
        if (a == "--list") list = true;
        else if (a == "--frame")    { need(1); listFrame = atoll(argv[++i]); }
        else if (a == "--pair")     { need(4); xa = atof(argv[++i]); ya = atof(argv[++i]); xb = atof(argv[++i]); yb = atof(argv[++i]); havePair = true; }
        else if (a == "--ref")      { need(2); xr = atof(argv[++i]); yr = atof(argv[++i]); haveRef = true; }
        else if (a == "--pair-idx") { need(2); ia = atoi(argv[++i]); ib = atoi(argv[++i]); pairIdx = true; }
        else if (a == "--ref-idx")  { need(1); ir = atoi(argv[++i]); refIdx = true; }
        else if (a == "--sheet")    { need(1); sheetPath = argv[++i]; }
        else if (a == "--radius")   { need(1); cfg.radius = atof(argv[++i]); }
        else if (a == "--bin")      { need(1); cfg.binSec = atof(argv[++i]); }
        else if (a == "--out")      { need(1); outPath = argv[++i]; }
        else { o.put("unknown option %s\n", a.c_str()); PhemuUsage(o); return 2; }
    }

    ser::Reader rd;
    if (!rd.Open(serPath)) { o.put("cannot read %s: %s\n", serPath.c_str(), rd.GetInfo().error.c_str()); return 1; }
    const ser::Info& in = rd.GetInfo();
    o.put("%s: %dx%d, %d-bit %s, %lld frames%s\n", serPath.c_str(), in.width, in.height, in.depth,
           ser::ColorName(in.colorId), (long long)in.frames,
           in.hasTimestamps ? "" : ", NO frame times");

    std::vector<uint8_t> raw;
    auto frame = [&](int64_t i, std::vector<uint16_t>& plane) {
        if (!rd.ReadFrame(i, raw)) return false;
        ser::ToPlane16(raw.data(), in, plane);
        return true;
    };
    auto when = [&](int64_t i) { return moonphot::JdFromSerTicks(rd.Timestamp(i)); };

    // The moons on one frame, for --list and for --*-idx.
    auto sourcesOn = [&](int64_t f) {
        std::vector<uint16_t> plane;
        if (!frame(f, plane)) return std::vector<moonphot::Source>{};
        return moonphot::FindSources(moonphot::Plane{plane.data(), in.width, in.height});
    };
    if (list || pairIdx || refIdx) {
        const auto src = sourcesOn(list ? listFrame : 0);
        if (list) {
            o.put("Moons on frame %lld (brightest first; Jupiter and edge-cut regions left out):\n",
                   (long long)listFrame);
            o.put("  idx        x        y           flux   size  note\n");
            for (size_t k = 0; k < src.size(); ++k)
                o.put("  %3zu %8.1f %8.1f %14.0f %6d  %s\n", k, src[k].x, src[k].y, src[k].flux,
                       src[k].area, src[k].saturated ? "CLIPPED: lower the gain or exposure" : "");
            if (src.empty()) o.put("  none found\n");
            return 0;
        }
        auto pick = [&](int k, double& x, double& y) {
            if (k < 0 || k >= (int)src.size()) { o.put("index %d: --list shows %zu moons\n", k, src.size()); throw ToolArgError(); }
            x = src[(size_t)k].x; y = src[(size_t)k].y;
        };
        if (pairIdx) { pick(ia, xa, ya); pick(ib, xb, yb); havePair = true; }
        if (refIdx)  { pick(ir, xr, yr); haveRef = true; }
    }
    if (!havePair || !haveRef) { PhemuUsage(o); return 2; }
    cfg.ax = xa; cfg.ay = ya; cfg.bx = xb; cfg.by = yb; cfg.rx = xr; cfg.ry = yr;

    // The clock offsets from Shift+J's sheet.
    std::vector<std::string> sheet;
    if (!sheetPath.empty()) {
        std::ifstream f(sheetPath);
        if (!f) { o.put("cannot read the sheet %s\n", sheetPath.c_str()); return 1; }
        std::string line;
        while (std::getline(f, line)) {
            double o;
            if (PhemuParseClockLine(line, "Clock before:", o)) { cfg.offsetBeforeSec = o; cfg.haveOffsetBefore = true; }
            if (PhemuParseClockLine(line, "Clock after:", o))  { cfg.offsetAfterSec = o;  cfg.haveOffsetAfter = true; }
            sheet.push_back(line);
        }
        if (outPath.empty()) {
            outPath = sheetPath;
            const size_t dot = outPath.find_last_of('.');
            if (dot != std::string::npos) outPath.erase(dot);
            outPath += ".dat";
        }
    }
    if (outPath.empty()) {
        outPath = serPath;
        const size_t dot = outPath.find_last_of('.');
        if (dot != std::string::npos) outPath.erase(dot);
        outPath += ".dat";
    }

    const moonphot::Result r = moonphot::Run(in.frames, in.width, in.height, frame, when, cfg);
    if (!r.ok) { o.put("no light curve: %s\n", r.why.c_str()); return 1; }

    FILE* fo = fopen(outPath.c_str(), "w");
    if (!fo) { o.put("cannot write %s\n", outPath.c_str()); return 1; }
    const std::string dat = moonphot::DatText(r);
    fwrite(dat.data(), 1, dat.size(), fo);
    fclose(fo);

    o.put("Light curve: %s\n", outPath.c_str());
    o.put("  %zu points, %.2f s bins, aperture radius %.1f px\n", r.bins.size(), r.binSec, r.radius);
    o.put("  %d frames measured, %d dropped as clipped, %d lost\n", r.framesUsed, r.framesSaturated, r.framesLost);
    if (r.baseRatio > 0)
        o.put("  deepest point: pair/reference at %.1f%% of its start (a quick look, not a fit)\n",
               100.0 * r.minRatio / r.baseRatio);
    if (r.framesSaturated > r.framesUsed / 10)
        o.put("  WARNING: over a tenth of the frames clipped; IMCCE asks that the moons never saturate\n");
    if (r.timesCorrected) {
        o.put("  dates are UTC: PC times plus the clock offsets from the sheet (%s%s)\n",
               cfg.haveOffsetBefore ? "before" : "", cfg.haveOffsetAfter ? (cfg.haveOffsetBefore ? " and after" : "after") : "");
    } else {
        o.put("  WARNING: dates are PC-clock times, NOT corrected to UTC (no clock offsets; use --sheet)\n");
    }

    // Say on the sheet what the .dat is, above its end marker.
    if (!sheetPath.empty()) {
        const size_t slash = outPath.find_last_of("\\/");
        const std::string datName = slash == std::string::npos ? outPath : outPath.substr(slash + 1);
        char note[320];
        snprintf(note, sizeof(note), "Light curve: %s, %zu points, %.2f s bins, aperture %.1f px; dates %s.",
                 datName.c_str(), r.bins.size(), r.binSec, r.radius,
                 r.timesCorrected ? "UTC (PC times plus the clock offsets above, interpolated across the run)"
                                  : "PC-clock times, not corrected");
        std::ofstream w(sheetPath, std::ios::trunc);
        bool added = false;
        for (const auto& line : sheet) {
            if (line.rfind("Light curve: ", 0) == 0) continue;   // replace an earlier run's line
            if (!added && line.rfind("--- end of the sheet", 0) == 0) { w << note << "\n\n"; added = true; }
            w << line << "\n";
        }
        if (!added) w << note << "\n";
        o.put("  noted on the sheet: %s\n", sheetPath.c_str());
    }
    return 0;
}

    catch (const ToolArgError&) { return 2; }
}

} // namespace raduk::core::tools
