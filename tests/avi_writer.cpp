// ============================================================
//  AVI recordings, through the real writer and CaptureManager
//
//  Phase 147. Frames go into AVIWriter (and, in the last groups,
//  into CaptureManager the way the capture thread sends them), and
//  the file is read back with a RIFF walker local to this file:
//  the RIFFs add up to the file, every frame comes back with its
//  pixels, and an OpenDML file (a test RIFF limit of a few KB)
//  splits into RIFF/AVIX parts that a player can follow.
//
//  The layout itself is gated without Windows by avi_format; this
//  suite is the writer around it: refusals, the live header, the
//  sidecar, the journal, and the format choice.
// ============================================================

#include "core/AVIWriter.h"
#include "core/CaptureJournal.h"
#include "core/CaptureManager.h"
#include "core/CaptureSidecar.h"
#include "core/FrameSlot.h"

#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

using namespace raduk::core;
namespace fs = std::filesystem;

static int g_fail = 0;
static void Check(bool ok, const std::string& what) {
    printf("  [%s] %s\n", ok ? "PASS" : "FAIL", what.c_str());
    fflush(stdout);
    if (!ok) g_fail++;
}

static std::string ReadAll(const std::string& p) {
    std::ifstream f(p, std::ios::binary);
    std::ostringstream ss; ss << f.rdbuf();
    return ss.str();
}

static fs::path Fresh(const char* name) {
    const fs::path d = fs::temp_directory_path() / (std::string("raduk_avi_writer_") + name);
    std::error_code ec; fs::remove_all(d, ec); fs::create_directories(d, ec);
    return d;
}

static std::vector<uint8_t> Pixels(int w, int h, int f) {
    std::vector<uint8_t> px((size_t)w * h);
    for (size_t i = 0; i < px.size(); ++i) px[i] = (uint8_t)(i * 13 + f * 7 + 1);
    return px;
}

static uint32_t U32(const std::string& b, size_t at) {
    if (at + 4 > b.size()) return 0;
    uint32_t v; memcpy(&v, b.data() + at, 4); return v;
}

// The file as RIFF describes it: every chunk's size nests, every 00db
// chunk is a frame. Knows nothing of AVIFormat.h.
struct Walk {
    bool ok = false;
    int riffs = 0;
    uint32_t strhLength = 0, dmlhFrames = 0, width = 0, height = 0;
    std::string fourcc;
    std::vector<size_t> frames;   // offset of each frame's pixels
};

static void WalkList(const std::string& b, size_t at, size_t end, Walk& w, bool& ok) {
    while (ok && at + 8 <= end) {
        const std::string id = b.substr(at, 4);
        const uint32_t sz = U32(b, at + 4);
        if (at + 8 + sz > end) { ok = false; return; }
        if (id == "LIST") WalkList(b, at + 12, at + 8 + sz, w, ok);
        else if (id == "00db") w.frames.push_back(at + 8);
        else if (id == "strh") { w.fourcc = b.substr(at + 12, 4); w.strhLength = U32(b, at + 8 + 32); }
        else if (id == "avih") { w.width = U32(b, at + 8 + 32); w.height = U32(b, at + 8 + 36); }
        else if (id == "dmlh") w.dmlhFrames = U32(b, at + 8);
        at += 8 + sz + (sz & 1);
    }
    if (at != end) ok = false;
}

static Walk WalkFile(const std::string& b) {
    Walk w;
    bool ok = true;
    size_t at = 0;
    while (ok && at < b.size()) {
        if (at + 12 > b.size() || b.compare(at, 4, "RIFF") != 0) { ok = false; break; }
        const std::string form = b.substr(at + 8, 4);
        if ((w.riffs == 0) ? form != "AVI " : form != "AVIX") { ok = false; break; }
        const size_t end = at + 8 + U32(b, at + 4);
        if (end > b.size()) { ok = false; break; }
        WalkList(b, at + 12, end, w, ok);
        ++w.riffs;
        at = end;
    }
    w.ok = ok && at == b.size();
    return w;
}

static bool FramesAre(const std::string& b, const Walk& w, int width, int height, int n) {
    if ((int)w.frames.size() != n) return false;
    for (int f = 0; f < n; ++f) {
        const auto px = Pixels(width, height, f);
        if (w.frames[f] + px.size() > b.size() ||
            memcmp(b.data() + w.frames[f], px.data(), px.size()) != 0) return false;
    }
    return true;
}

static void GroupFrames() {
    printf("frames: a run written and read back\n");
    const fs::path d = Fresh("frames");
    const std::string p = (d / "Jupiter.avi").string();
    AVIWriter w;
    Check(w.Open(p, 64, 48, 8, true), "an 8-bit run opens");
    Check(fs::exists(journal::PathFor(p)), "with a journal beside it");
    const uint64_t t0 = Timestamp::Now();
    for (int f = 0; f < 25; ++f) {
        const auto px = Pixels(64, 48, f);
        w.WriteFrame(px.data(), px.size(), t0 + (uint64_t)f * 20000, (float)f);   // 50 fps
    }
    Check(w.FramesWritten() == 25, "25 frames written");
    Check(w.Close(), "closes");
    const std::string b = ReadAll(p);
    const Walk k = WalkFile(b);
    Check(k.ok && k.riffs == 1, "one RIFF, chunks nest and add up to the file");
    Check(k.fourcc == "Y800" && k.width == 64 && k.height == 48, "Y800, 64x48");
    Check(k.strhLength == 25 && k.dmlhFrames == 25, "the header counts 25 frames");
    Check(FramesAre(b, k, 64, 48, 25), "every frame's pixels as written");
    const uint32_t scale = U32(b, b.find("strh") + 8 + 20), rate = U32(b, b.find("strh") + 8 + 24);
    Check(scale && rate / scale == 50, "the rate is the frames' own, 50 fps");
    Check(fs::exists(QualitySidecarPathFor(p)), "the quality sidecar is written");
    Check(!fs::exists(journal::PathFor(p)), "the journal goes once the run is whole");
}

static void GroupOpenDml() {
    printf("opendml: past the RIFF limit the file goes on in AVIX parts\n");
    const fs::path d = Fresh("odml");
    const std::string p = (d / "Saturn.avi").string();
    AVIWriter w;
    w.SetRiffLimitForTest(16384);
    Check(w.Open(p, 31, 17, 8, false), "opens with a 16 KB RIFF limit (odd frame size)");
    const uint64_t t0 = Timestamp::Now();
    const int N = 300;
    for (int f = 0; f < N; ++f) {
        const auto px = Pixels(31, 17, f);
        w.WriteFrame(px.data(), px.size(), t0 + (uint64_t)f * 10000, 1.0f);
    }
    Check(w.Close(), "closes");
    const std::string b = ReadAll(p);
    const Walk k = WalkFile(b);
    Check(k.ok && k.riffs > 3, "several RIFFs, each nesting and adding up (" + std::to_string(k.riffs) + ")");
    Check(k.strhLength == (uint32_t)N && k.dmlhFrames == (uint32_t)N, "the header counts every frame");
    Check(FramesAre(b, k, 31, 17, N), "every frame's pixels, in order, across the parts");
    Check(b.find("indx") != std::string::npos && b.find("ix00") != std::string::npos &&
          b.find("idx1") != std::string::npos, "super index, standard indexes and idx1 are there");
}

static void GroupRefusals() {
    printf("refusals: what an AVI cannot hold\n");
    const fs::path d = Fresh("refuse");
    {
        AVIWriter w;
        Check(!w.Open((d / "a.avi").string(), 64, 48, 16, true), "16-bit frames are refused at open");
        Check(!fs::exists(d / "a.avi"), "and no file is left");
    }
    {
        AVIWriter w;
        Check(w.Open((d / "b.avi").string(), 64, 48, 8, true), "8-bit opens");
        std::vector<uint8_t> tooShort(100);
        Check(!w.WriteFrame(tooShort.data(), tooShort.size(), Timestamp::Now(), 0.0f), "a frame of the wrong size is refused");
        Check(w.FramesWritten() == 0, "and not counted");
        w.Close();
        const Walk k = WalkFile(ReadAll((d / "b.avi").string()));
        Check(k.ok && k.frames.empty() && k.strhLength == 0, "an empty run closes as a valid empty AVI");
    }
    Check(!CaptureFormatRefusal(CaptureFormat::AVI, 16).empty(), "the format choice refuses AVI for 16-bit");
    Check(CaptureFormatRefusal(CaptureFormat::AVI, 8).empty() &&
          CaptureFormatRefusal(CaptureFormat::SER, 16).empty(), "and nothing else");
    Check(CaptureFormatFromName("avi") == CaptureFormat::AVI &&
          std::string(CaptureFormatName(CaptureFormat::AVI)) == "avi", "the name round-trips");
}

static void GroupLiveHeader() {
    printf("live: the header follows a run that is still going\n");
    const fs::path d = Fresh("live");
    const std::string p = (d / "Mars.avi").string();
    AVIWriter w;
    Check(w.Open(p, 40, 30, 8, true), "opens");
    const uint64_t t0 = Timestamp::Now();
    for (int f = 0; f < 6; ++f) {
        const auto px = Pixels(40, 30, f);
        w.WriteFrame(px.data(), px.size(), t0 + (uint64_t)f * 10000, 1.0f);
    }
    // The patch runs once a second of frame time, as SER's does (the
    // frames' own stamps, not the wall clock), so the seventh frame comes
    // 1.2 s after the first.
    const auto px = Pixels(40, 30, 6);
    w.WriteFrame(px.data(), px.size(), t0 + 1200000, 1.0f);
    const std::string b = ReadAll(p);
    const Walk k = WalkFile(b);
    Check(k.ok, "the open file walks as a valid AVI mid-run");
    Check(k.strhLength == 7 && FramesAre(b, k, 40, 30, 7), "with the frames so far counted");
    w.Close();
}

static std::string Record(const fs::path& dir, int bits, int frames, bool& started) {
    CaptureManager cm;
    CaptureConfig cfg;
    cfg.outputDir = dir.string();
    cfg.filePrefix = "Jupiter";
    cfg.limitType = LimitType::Frames;
    cfg.limitFrames = 100000;
    cfg.format = CaptureFormat::AVI;
    cm.SetConfig(cfg);
    started = cm.StartRecording(64, 48, bits);
    if (!started) return "";
    std::vector<uint8_t> px((size_t)64 * 48);
    const uint64_t t0 = Timestamp::Now() + 100000;
    for (int f = 0; f < frames; ++f) {
        const auto p = Pixels(64, 48, f);
        std::copy(p.begin(), p.end(), px.begin());
        FrameSlot slot{};
        slot.data = px.data(); slot.dataSize = px.size();
        slot.width = 64; slot.height = 48; slot.bitDepth = 8;
        slot.timestamp = t0 + (uint64_t)f * 10000;
        cm.SubmitFromCaptureThread(&slot);
        while (cm.FramesRecorded() < (uint32_t)f + 1 && cm.FramesDropped() == 0)
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    const std::string path = cm.CurrentFile();
    cm.StopRecording();
    return path;
}

static void GroupManager() {
    printf("manager: AVI chosen as the recording format\n");
    const fs::path d = Fresh("manager");
    bool started = false;
    const std::string p = Record(d, 8, 12, started);
    Check(started, "an 8-bit AVI run starts");
    Check(fs::path(p).extension() == ".avi", "the file is named .avi");
    const std::string b = ReadAll(p);
    const Walk k = WalkFile(b);
    Check(k.ok && k.strhLength == 12 && FramesAre(b, k, 64, 48, 12), "12 frames, read back whole");
    Record(d, 16, 1, started);
    Check(!started, "a 16-bit run in AVI does not start");
}

int main(int argc, char** argv) {
    Timestamp::Init();
    const std::string g = argc > 1 ? argv[1] : "all";
    if (g == "all" || g == "frames")   GroupFrames();
    if (g == "all" || g == "opendml")  GroupOpenDml();
    if (g == "all" || g == "refusals") GroupRefusals();
    if (g == "all" || g == "live")     GroupLiveHeader();
    if (g == "all" || g == "manager")  GroupManager();
    if (g_fail == 0) printf("\nPASS\n"); else printf("\nFAIL: %d\n", g_fail);
    return g_fail == 0 ? 0 : 1;
}
