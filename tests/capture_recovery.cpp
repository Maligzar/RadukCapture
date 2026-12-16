// ============================================================
//  Roadmap item 1 (2026-12-13): a run survives the app closing, crashing
//  or stopping mid-write, without losing what it captured.
//
//    capture_recovery               every group (CI)
//    capture_recovery journal       the journal: written, read back, a torn
//                                   tail and a foreign file refused
//    capture_recovery atomic        a record is replaced whole or not at all
//    capture_recovery ser-crash     a SER writer killed mid-run (a child
//                                   process ended by TerminateProcess): the
//                                   next launch's recovery gives every frame
//                                   its stamp, the header its count, and the
//                                   sidecar; a torn half frame is cut
//    capture_recovery fits-crash    the same for a FITS cube: NAXIS3, the
//                                   FRAMES table and the 2880-byte blocks
//    capture_recovery avi-crash     the same for an AVI (phase 147): the
//                                   OpenDML indexes and sizes rebuilt from
//                                   the layout, the same as Close writes
//    capture_recovery run-crash     a whole recording through CaptureManager
//                                   killed mid-run: the record kept at its
//                                   start comes back, ended = recovered
//    capture_recovery idempotent    a run closed whole but not tidied up is
//                                   rebuilt to the same bytes, twice over
//    capture_recovery in-use        a journal still open (another copy of
//                                   the app recording) is left alone
//    capture_recovery clean-run     a run that ends normally leaves no
//                                   journal, and its record says complete
//
//  The crashes are real: the child is this exe, killed with frames still
//  in flight, so nothing but what the OS was handed survives.
// ============================================================

#include "core/CaptureManager.h"
#include "core/AVIWriter.h"
#include "core/CaptureRecovery.h"
#include "core/FITSWriter.h"
#include "core/SERWriter.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

using namespace raduk::core;
namespace fs = std::filesystem;

static int g_fail = 0;
static void Check(bool ok, const std::string& what, const std::string& detail = "") {
    printf("  [%s] %-66s %s\n", ok ? "PASS" : "FAIL", what.c_str(), detail.c_str());
    fflush(stdout);
    if (!ok) g_fail++;
}

static std::string ReadAll(const std::string& p) {
    std::ifstream f(p, std::ios::binary);
    std::ostringstream ss; ss << f.rdbuf();
    return ss.str();
}

static fs::path Fresh(const char* name) {
    const fs::path d = fs::temp_directory_path() / (std::string("raduk_capture_recovery_") + name);
    std::error_code ec; fs::remove_all(d, ec); fs::create_directories(d, ec);
    return d;
}

static std::vector<uint8_t> Pixels(int w, int h, int bits, int f) {
    std::vector<uint8_t> px((size_t)w * h * (bits == 16 ? 2 : 1));
    for (size_t i = 0; i < px.size(); ++i) px[i] = (uint8_t)(i * 7 + f * 29);
    return px;
}

// The SER as the specification describes it, read with no code from src.
struct Ser { bool ok = false; int w = 0, h = 0, depth = 0, count = -1; uint64_t size = 0; std::vector<int64_t> trailer; };
static Ser ReadSer(const std::string& path) {
    Ser s;
    const std::string b = ReadAll(path);
    if (b.size() < 178 || b.compare(0, 14, "LUCAM-RECORDER") != 0) return s;
    auto i32 = [&](size_t o) { int32_t v; memcpy(&v, b.data() + o, 4); return v; };
    s.w = i32(26); s.h = i32(30); s.depth = i32(34); s.count = i32(38);
    s.size = b.size();
    const uint64_t fb = (uint64_t)s.w * s.h * (s.depth > 8 ? 2 : 1);
    const uint64_t body = 178 + fb * (uint64_t)s.count;
    if (b.size() == body + 8ull * s.count) {
        s.trailer.resize(s.count);
        if (s.count) memcpy(s.trailer.data(), b.data() + body, 8ull * s.count);
    }
    s.ok = true;
    return s;
}

// ── The children: each writes, then dies without closing anything ────

static int ChildSer(const std::string& path, int frames) {
    SERWriter* w = new SERWriter();   // leaked on purpose: no destructor may close it
    if (!w->Open(path, 41, 23, 16, false)) return 3;
    const uint64_t t0 = Timestamp::Now();
    for (int f = 0; f < frames; ++f) {
        const auto px = Pixels(41, 23, 16, f);
        if (!w->WriteFrame(px.data(), px.size(), t0 + (uint64_t)f * 20000, (float)(5 + f))) return 4;
    }
    fflush(stdout);
    TerminateProcess(GetCurrentProcess(), 0);
    return 0;
}

static int ChildFits(const std::string& path, int frames) {
    FITSWriter* w = new FITSWriter();
    if (!w->Open(path, 33, 21, 8, true)) return 3;
    const uint64_t t0 = Timestamp::Now();
    for (int f = 0; f < frames; ++f) {
        const auto px = Pixels(33, 21, 8, f);
        if (!w->WriteFrame(px.data(), px.size(), t0 + (uint64_t)f * 15000, (float)(20 + f))) return 4;
    }
    TerminateProcess(GetCurrentProcess(), 0);
    return 0;
}

static int ChildAvi(const std::string& path, int frames) {
    AVIWriter* w = new AVIWriter();
    if (!w->Open(path, 37, 19, 8, true)) return 3;
    const uint64_t t0 = Timestamp::Now();
    for (int f = 0; f < frames; ++f) {
        const auto px = Pixels(37, 19, 8, f);
        if (!w->WriteFrame(px.data(), px.size(), t0 + (uint64_t)f * 25000, (float)(10 + f))) return 4;
    }
    TerminateProcess(GetCurrentProcess(), 0);
    return 0;
}

// A whole recording through CaptureManager, killed while it records.
static int ChildRun(const std::string& dir, int frames) {
    CaptureManager* cm = new CaptureManager();   // leaked: its destructor would finish the run
    CaptureConfig cfg;
    cfg.outputDir = dir; cfg.filePrefix = "Jupiter";
    cfg.limitType = LimitType::Time; cfg.limitTimeSec = 600.0;
    cfg.format = CaptureFormat::SER;
    cm->SetConfig(cfg);
    cm->SetObservationSource([](ObservationRecord& r) {
        r.target = "Jupiter"; r.profile = "Jupiter"; r.exposureMs = 8.0; r.gain = 250; r.colour = "MONO";
    });
    if (!cm->StartRecording(64, 48, 8)) return 3;
    std::vector<uint8_t> buf((size_t)64 * 48);
    FrameSlot slot;
    slot.data = buf.data(); slot.width = 64; slot.height = 48; slot.bitDepth = 8;
    const uint64_t t0 = Timestamp::Now();
    for (int f = 0; f < frames; ++f) {
        for (size_t i = 0; i < buf.size(); ++i) buf[i] = (uint8_t)(i + f);
        slot.timestamp = t0 + (uint64_t)f * 10000;
        // dataSize is the slot's own count of bytes in use
        slot.dataSize = buf.size();
        if (!cm->SubmitFrame(&slot, 40.0f, 32, 24)) return 4;
    }
    for (int i = 0; i < 500 && cm->FramesRecorded() < (uint32_t)frames; ++i) Sleep(10);
    printf("child: %u frames recorded, killing\n", cm->FramesRecorded());
    fflush(stdout);
    TerminateProcess(GetCurrentProcess(), 0);
    return 0;
}

static bool RunChild(const std::string& args) {
    char exe[MAX_PATH] = {};
    GetModuleFileNameA(nullptr, exe, MAX_PATH);
    std::string cmd = "\"" + std::string(exe) + "\" " + args;
    STARTUPINFOA si{}; si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    if (!CreateProcessA(nullptr, cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) return false;
    WaitForSingleObject(pi.hProcess, 60000);
    DWORD code = 99;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
    return code == 0;
}

// ── The groups ──────────────────────────────────────────────────────

static void GroupJournal() {
    printf("journal: written as frames arrive, read back\n");
    const fs::path d = Fresh("journal");
    const std::string cap = (d / "a.ser").string();
    {
        journal::Writer w;
        Check(w.Open(cap, journal::Format::SER, 10, 8, 16, true, 160), "a journal opens");
        for (int i = 0; i < 5; ++i) w.Add(1000 + i, (float)i);
        // Read while still open, as recovery of a crashed run would see it.
        const auto c = journal::Read(journal::PathFor(cap));
        Check(c.ok && c.entries.size() == 5, "every entry is on disk before the journal closes",
              std::to_string(c.entries.size()) + " entries");
        Check(journal::InUse(journal::PathFor(cap)), "and an open journal reads as in use");
        w.Close(true);
    }
    Check(!journal::InUse(journal::PathFor(cap)), "a closed one does not");
    {
        std::ofstream f(journal::PathFor(cap), std::ios::binary | std::ios::app);
        f.write("\x01\x02\x03\x04\x05\x06\x07", 7);   // a torn last entry
    }
    auto c = journal::Read(journal::PathFor(cap));
    Check(c.ok && c.entries.size() == 5 && c.tornTail, "a torn tail is ignored, not read as a frame");
    Check(c.header.width == 10 && c.header.height == 8 && c.header.bitDepth == 16 &&
          c.header.bayer == 1 && c.header.frameBytes == 160, "the header says what the file is");
    Check(c.entries[4].ticks == 1004 && c.entries[4].index == 4 && c.entries[4].sharpness == 4.0f,
          "entries keep their stamp, score and order");
    {
        std::ofstream f((d / "x.ser.journal").string(), std::ios::binary);
        f << "not a journal at all, but long enough to have a header";
    }
    Check(!journal::Read((d / "x.ser.journal").string()).ok, "a foreign file is refused");
    {
        journal::Writer w;
        w.Open(cap, journal::Format::SER, 10, 8, 16, true, 160);
        w.Close(false);
    }
    Check(!fs::exists(journal::PathFor(cap)), "closing without keep removes it");
}

static void GroupAtomic() {
    printf("atomic: a record is replaced whole or not at all\n");
    const fs::path d = Fresh("atomic");
    const std::string p = (d / "r_observation.txt").string();
    Check(AtomicWriteText(p, "first\n") && ReadAll(p) == "first\n", "written");
    Check(AtomicWriteText(p, "second\n") && ReadAll(p) == "second\n", "replaced");
    Check(!fs::exists(p + ".tmp"), "no temporary left behind");
    Check(!AtomicWriteText((d / "no such folder" / "r.txt").string(), "x"), "a write that cannot happen says so");
    Check(ReadAll(p) == "second\n", "and the old record is untouched");
}

static void GroupSerCrash() {
    printf("ser-crash: a SER writer killed mid-run\n");
    const fs::path d = Fresh("ser_crash");
    const std::string cap = (d / "Jupiter_crash.ser").string();
    const int K = 9;
    Check(RunChild("child-ser \"" + cap + "\" " + std::to_string(K)), "the child wrote and was killed");
    const Ser before = ReadSer(cap);
    Check(before.ok && before.trailer.empty(), "the killed file has no trailer", std::to_string(before.size) + " bytes");
    Check(fs::exists(journal::PathFor(cap)), "and its journal is beside it");
    // A half frame past the last whole one, as a kill mid-fwrite leaves.
    { std::ofstream f(cap, std::ios::binary | std::ios::app); std::string half(41 * 23, 'x'); f << half; }

    const auto rs = recovery::RecoverFolder(d.string());
    Check(rs.size() == 1 && rs[0].ok, "the next launch recovers it", rs.empty() ? "nothing found" : rs[0].Line());
    const Ser s = ReadSer(cap);
    Check(s.ok && s.count == K, "the header counts every frame", std::to_string(s.count));
    Check((int)s.trailer.size() == K, "the trailer has one stamp per frame, the half frame cut");
    bool rising = s.trailer.size() == (size_t)K;
    for (size_t i = 1; rising && i < s.trailer.size(); ++i)
        rising = s.trailer[i] - s.trailer[i - 1] == 200000;   // 20 ms in 100 ns ticks
    Check(rising, "the stamps are the frames' own, 20 ms apart");
    const int64_t unixFirst = recovery::UnixFromTicks(s.trailer.empty() ? 0 : s.trailer[0]);
    Check(std::llabs((long long)unixFirst - (long long)time(nullptr)) < 120, "and are today's UTC");
    {   // every frame's pixels unchanged
        const std::string b = ReadAll(cap);
        bool same = true;
        for (int f = 0; f < K && same; ++f) {
            const auto px = Pixels(41, 23, 16, f);
            same = memcmp(b.data() + 178 + (size_t)f * px.size(), px.data(), px.size()) == 0;
        }
        Check(same, "every frame's pixels are as written");
    }
    const std::string q = ReadAll(QualitySidecarPathFor(cap));
    Check(q.find("# Frames: 9") != std::string::npos && q.find("Recovered") != std::string::npos,
          "the quality sidecar is written from the journal's scores");
    ObservationRecord r;
    Check(ParseObservation(ReadAll(ObservationPathFor(cap)), r) && r.ended == "recovered" && r.frames == K &&
          r.width == 41 && r.bitDepth == 16 && ObsKnown(r.durationSec),
          "an observation record says it was recovered, with frames and duration");
    Check(!fs::exists(journal::PathFor(cap)), "the journal is gone once the run is whole");
    Check(recovery::RecoverFolder(d.string()).empty(), "and the next launch finds nothing to do");
}

static void GroupFitsCrash() {
    printf("fits-crash: a FITS writer killed mid-run\n");
    const fs::path d = Fresh("fits_crash");
    const std::string cap = (d / "Saturn_crash.fits").string();
    const int K = 7;
    Check(RunChild("child-fits \"" + cap + "\" " + std::to_string(K)), "the child wrote and was killed");
    const auto rs = recovery::RecoverFolder(d.string());
    Check(rs.size() == 1 && rs[0].ok && rs[0].frames == (uint32_t)K, "recovered with every frame",
          rs.empty() ? "nothing found" : rs[0].Line());
    const std::string b = ReadAll(cap);
    Check(b.size() % 2880 == 0, "the file is whole 2880-byte blocks", std::to_string(b.size()));
    // A card's value, searched from `from` to the next END card.
    auto card = [&](const char* key, size_t from) {
        for (size_t o = from; o + 80 <= b.size(); o += 80) {
            if (b.compare(o, 3, "END") == 0 && b[o + 3] == ' ') break;
            const size_t n = strlen(key);
            if (b.compare(o, n, key) == 0 && (n == 8 || b[o + n] == ' ') && b[o + 8] == '=')
                return b.substr(o + 10, 20);
        }
        return std::string();
    };
    Check(std::atoi(card("NAXIS3", 0).c_str()) == K, "NAXIS3 counts the frames", card("NAXIS3", 0));
    // DATE-AVG: a writer used on its own has no exposure, so no DATE-OBS.
    const std::string dateAvg = card("DATE-AVG", 0);
    Check(dateAvg.find("20") != std::string::npos, "the run's time cards are back", dateAvg);
    const size_t data = fits::kHeaderBytes + (size_t)33 * 21 * K;
    const size_t table = data + fits::PaddingFor((uint64_t)33 * 21 * K);
    Check(b.size() > table && b.compare(table, 8, "XTENSION") == 0, "the FRAMES table follows the image");
    Check(b.size() > table && std::atoi(card("NAXIS2", table).c_str()) == K, "with one row per frame",
          b.size() > table ? card("NAXIS2", table) : std::string());
    Check(!fs::exists(journal::PathFor(cap)), "and the journal is gone");
}

// The AVI's frames as RIFF lays them out: every 00db chunk, in order.
static std::vector<std::string> AviFrames(const std::string& b, bool& whole, uint32_t& strhLength) {
    std::vector<std::string> out;
    whole = b.size() >= 12 && b.compare(0, 4, "RIFF") == 0 && b.compare(8, 4, "AVI ") == 0;
    strhLength = 0;
    if (!whole) return out;
    uint32_t riffSize; memcpy(&riffSize, b.data() + 4, 4);
    whole = (size_t)riffSize + 8 == b.size();
    size_t at = 12;
    while (at + 8 <= b.size()) {
        const std::string id = b.substr(at, 4);
        uint32_t sz; memcpy(&sz, b.data() + at + 4, 4);
        if (id == "LIST") { at += 12; continue; }
        if (id == "00db") out.push_back(b.substr(at + 8, sz));
        if (id == "strh" && at + 44 <= b.size()) memcpy(&strhLength, b.data() + at + 8 + 32, 4);
        at += 8 + sz + (sz & 1);
    }
    whole = whole && at == b.size();
    return out;
}

static void GroupAviCrash() {
    printf("avi-crash: an AVI writer killed mid-run\n");
    const fs::path d = Fresh("avi_crash");
    const std::string cap = (d / "Mars_crash.avi").string();
    const int K = 11;
    Check(RunChild("child-avi \"" + cap + "\" " + std::to_string(K)), "the child wrote and was killed");
    Check(fs::exists(journal::PathFor(cap)), "its journal is beside it");
    { std::ofstream f(cap, std::ios::binary | std::ios::app); std::string half(300, 'x'); f << half; }
    const auto rs = recovery::RecoverFolder(d.string());
    Check(rs.size() == 1 && rs[0].ok, "the next launch recovers it", rs.empty() ? "nothing found" : rs[0].Line());
    bool whole = false; uint32_t len = 0;
    const auto frames = AviFrames(ReadAll(cap), whole, len);
    Check(whole, "the RIFF size is the file's, the torn half frame cut");
    Check((int)frames.size() == K && len == (uint32_t)K, "every frame is there and the header counts it",
          std::to_string(frames.size()) + " frames, strh " + std::to_string(len));
    bool same = (int)frames.size() == K;
    for (int f = 0; same && f < K; ++f) {
        const auto px = Pixels(37, 19, 8, f);
        same = frames[f].size() == px.size() && memcmp(frames[f].data(), px.data(), px.size()) == 0;
    }
    Check(same, "every frame's pixels are as written");
    const std::string ix = ReadAll(cap);
    Check(ix.find("ix00") != std::string::npos && ix.find("idx1") != std::string::npos, "both indexes are written");
    Check(fs::exists(QualitySidecarPathFor(cap)), "the quality sidecar is written");
    Check(!fs::exists(journal::PathFor(cap)), "the journal is gone once the run is whole");
    Check(recovery::RecoverFolder(d.string()).empty(), "and the next launch finds nothing to do");
}

static void GroupRunCrash() {
    printf("run-crash: a recording killed mid-run, through CaptureManager\n");
    const fs::path d = Fresh("run_crash");
    const int K = 25;
    Check(RunChild("child-run \"" + d.string() + "\" " + std::to_string(K)), "the app recorded and was killed");
    std::string cap;
    for (auto& e : fs::directory_iterator(d)) if (e.path().extension() == ".ser") cap = e.path().string();
    Check(!cap.empty() && fs::exists(journal::RecordPathFor(cap)), "the record kept at the start is there");
    Check(!cap.empty() && !fs::exists(ObservationPathFor(cap)), "and no finished record, as expected of a crash");
    const auto rs = recovery::RecoverFolder(d.string());
    Check(rs.size() == 1 && rs[0].ok && rs[0].frames == (uint32_t)K, "every frame recovered with its stamp",
          rs.empty() ? "nothing found" : rs[0].Line());
    ObservationRecord r;
    Check(ParseObservation(ReadAll(ObservationPathFor(cap)), r), "the observation record is written");
    Check(r.target == "Jupiter" && r.exposureMs == 8.0 && r.gain == 250.0,
          "with what the app knew at the start", r.target);
    Check(r.ended == "recovered" && r.frames == K && r.startUnix > 0 && r.endUnix >= r.startUnix,
          "and the run's end from the journal", r.ended);
    Check(rs.size() == 1 && rs[0].wroteRecord && !rs[0].recordText.empty(),
          "handed back for the telemetry database");
    const Ser s = ReadSer(cap);
    Check(s.count == K && (int)s.trailer.size() == K, "the SER reads whole, read from the spec");
}

static void GroupIdempotent() {
    printf("idempotent: closed whole, then the app died before tidying up\n");
    const fs::path d = Fresh("idem");
    const std::string cap = (d / "Mars.ser").string();
    SERWriter w;
    w.KeepJournalAfterClose(true);   // as CaptureManager asks
    Check(w.Open(cap, 20, 10, 8, false), "a run opens");
    const uint64_t t0 = Timestamp::Now();
    for (int f = 0; f < 6; ++f) { auto px = Pixels(20, 10, 8, f); w.WriteFrame(px.data(), px.size(), t0 + f * 10000ull, 1.0f); }
    Check(w.Close(), "and closes whole");
    Check(fs::exists(journal::PathFor(cap)), "the journal is kept for the manager to remove");
    const std::string whole = ReadAll(cap);
    auto rs = recovery::RecoverFolder(d.string());
    Check(rs.size() == 1 && rs[0].ok && rs[0].framesCut == 0, "recovery finds nothing missing",
          rs.empty() ? "" : rs[0].Line());
    Check(ReadAll(cap) == whole, "and leaves the file byte for byte as it was");
    // Twice: a crash during recovery is recovered by the next launch.
    { journal::Writer j; j.Open(cap, journal::Format::SER, 20, 10, 8, false, 200);
      for (int f = 0; f < 6; ++f) j.Add(ReadSer(cap).trailer[f], 1.0f); j.Close(true); }
    rs = recovery::RecoverFolder(d.string());
    Check(rs.size() == 1 && rs[0].ok && ReadAll(cap) == whole, "a second pass gives the same bytes");
    ObservationRecord r;
    Check(ParseObservation(ReadAll(ObservationPathFor(cap)), r) && r.frames == 6, "and one record");
}

static void GroupInUse() {
    printf("in-use: a journal still being written is left alone\n");
    const fs::path d = Fresh("inuse");
    const std::string cap = (d / "Venus.ser").string();
    SERWriter w;
    Check(w.Open(cap, 16, 16, 8, false), "a run is recording");
    auto px = Pixels(16, 16, 8, 0);
    w.WriteFrame(px.data(), px.size(), Timestamp::Now(), 1.0f);
    const auto rs = recovery::RecoverFolder(d.string());
    Check(rs.size() == 1 && rs[0].skipped && !rs[0].ok, "recovery leaves it alone", rs.empty() ? "" : rs[0].Line());
    Check(w.WriteFrame(px.data(), px.size(), Timestamp::Now() + 10000, 1.0f), "the run goes on");
    Check(w.Close() && ReadSer(cap).count == 2, "and closes whole");
    Check(!fs::exists(journal::PathFor(cap)), "a writer used on its own removes its journal at close");
}

static void GroupCleanRun() {
    printf("clean-run: a run that ends normally\n");
    const fs::path d = Fresh("clean");
    CaptureManager cm;
    CaptureConfig cfg;
    cfg.outputDir = d.string(); cfg.filePrefix = "Jupiter";
    cfg.limitType = LimitType::Time; cfg.limitTimeSec = 600.0;
    cm.SetConfig(cfg);
    cm.SetObservationSource([](ObservationRecord& r) { r.target = "Jupiter"; r.colour = "MONO"; });
    Check(cm.StartRecording(32, 16, 8), "a run starts");
    std::string cap = cm.CurrentFile();
    Check(fs::exists(journal::PathFor(cap)) && fs::exists(journal::RecordPathFor(cap)),
          "it keeps a journal and its opening record while it records");
    ObservationRecord opening;
    Check(ParseObservation(ReadAll(journal::RecordPathFor(cap)), opening) && opening.ended == "recording" &&
          opening.target == "Jupiter", "the opening record says recording");
    std::vector<uint8_t> buf(32 * 16, 7);
    FrameSlot slot; slot.data = buf.data(); slot.dataSize = buf.size(); slot.width = 32; slot.height = 16; slot.bitDepth = 8;
    for (int f = 0; f < 10; ++f) { slot.timestamp = Timestamp::Now() + f * 1000ull; cm.SubmitFrame(&slot, 1.0f, 16, 8); }
    cm.StopRecording(true);
    cap = cm.LastFilePath();
    Check(cm.FramesRecorded() == 10 && ReadSer(cap).count == 10, "every frame is in the file");
    Check(!fs::exists(journal::PathFor(cap)) && !fs::exists(journal::RecordPathFor(cap)),
          "and no journal is left");
    ObservationRecord r;
    Check(ParseObservation(ReadAll(ObservationPathFor(cap)), r) && r.ended == "complete" && r.frames == 10,
          "the record says complete");
    Check(!fs::exists(ObservationPathFor(cap) + ".tmp"), "no temporary left behind");
}

int main(int argc, char** argv) {
    Timestamp::Init();
    if (argc >= 4 && strcmp(argv[1], "child-ser") == 0)  return ChildSer(argv[2], atoi(argv[3]));
    if (argc >= 4 && strcmp(argv[1], "child-fits") == 0) return ChildFits(argv[2], atoi(argv[3]));
    if (argc >= 4 && strcmp(argv[1], "child-avi") == 0)  return ChildAvi(argv[2], atoi(argv[3]));
    if (argc >= 4 && strcmp(argv[1], "child-run") == 0)  return ChildRun(argv[2], atoi(argv[3]));
    const std::string g = argc > 1 ? argv[1] : "all";
    bool ran = false;
    if (g == "all" || g == "journal")    { GroupJournal();    ran = true; }
    if (g == "all" || g == "atomic")     { GroupAtomic();     ran = true; }
    if (g == "all" || g == "ser-crash")  { GroupSerCrash();   ran = true; }
    if (g == "all" || g == "fits-crash") { GroupFitsCrash();  ran = true; }
    if (g == "all" || g == "avi-crash")  { GroupAviCrash();   ran = true; }
    if (g == "all" || g == "run-crash")  { GroupRunCrash();   ran = true; }
    if (g == "all" || g == "idempotent") { GroupIdempotent(); ran = true; }
    if (g == "all" || g == "in-use")     { GroupInUse();      ran = true; }
    if (g == "all" || g == "clean-run")  { GroupCleanRun();   ran = true; }
    if (!ran) { printf("unknown group '%s'\n", g.c_str()); return 2; }
    if (g_fail) { printf("capture_recovery: %d FAILED\n", g_fail); return 1; }
    printf("capture_recovery: all passed\n");
    return 0;
}
