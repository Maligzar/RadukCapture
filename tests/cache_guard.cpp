// ============================================================
//  Phase 210.0: the recording cache safety stop (core/CacheGuard.h)
//
//  The owner, 2026-12-20: "Need a safety feature when the recording memory
//  cache hits 95% it stops recording and flushes", adjustable in Settings.
//
//    1. The rule on its own: the threshold, the range Settings offers, the
//       steps, what rig.ini may hold, the words.
//    2. A slow disk fills a 40-slot buffer: the run is flagged at 95% (38
//       frames waiting), nothing more is taken and nothing is counted as
//       dropped after it, the stop drains every frame to the file, the SER
//       header counts exactly them, and the record says why it stopped.
//    3. At 100% it still loses nothing: the push that fills the last slot
//       raises the flag.
//    4. Off (0, tests only): the old behaviour, the buffer fills and drops.
//    5. Lowered during a run (Settings while recording): the new value
//       counts from the next frame.
//    6. The render loop's own path (SubmitFrame) is guarded too, and the
//       next run starts clean.
//    7. The camera keeps calling while the writer drains: no call waits.
// ============================================================

#include "core/CaptureManager.h"
#include "core/CacheGuard.h"
#include "core/FrameSlot.h"
#include "core/ObservationRecord.h"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

using namespace raduk::core;

static int g_fail = 0;
static void Check(bool ok, const std::string& what, const std::string& detail = "") {
    printf("  [%s] %-66s %s\n", ok ? "PASS" : "FAIL", what.c_str(), detail.c_str());
    fflush(stdout);
    if (!ok) g_fail++;
}

static const int W = 320, H = 240;

static std::string TempDir() {
    const char* t = getenv("TEMP");
    return std::string(t ? t : ".") + "\\raduk_cache_guard_test";
}

// A SER read from the specification: 178-byte header, "LUCAM-RECORDER",
// width, height, depth at 26, 30, 34, FrameCount at 38. Whether the file is
// exactly that many frames, with or without the 8-byte-per-frame trailer.
struct SerCheck { bool ok = false; int frames = -1; bool sizeMatches = false; };
static SerCheck ReadSer(const std::string& path) {
    SerCheck c;
    FILE* f = nullptr;
    if (path.empty() || fopen_s(&f, path.c_str(), "rb") != 0 || !f) return c;
    unsigned char h[178] = {};
    const size_t got = fread(h, 1, sizeof(h), f);
    _fseeki64(f, 0, SEEK_END);
    const long long size = _ftelli64(f);
    fclose(f);
    if (got != sizeof(h) || memcmp(h, "LUCAM-RECORDER", 14) != 0) return c;
    auto i32 = [&](int o) {
        return (int)((unsigned)h[o] | ((unsigned)h[o + 1] << 8) | ((unsigned)h[o + 2] << 16) | ((unsigned)h[o + 3] << 24));
    };
    const int w = i32(26), hh = i32(30), depth = i32(34);
    c.frames = i32(38);
    const long long frameBytes = (long long)w * hh * (depth > 8 ? 2 : 1);
    const long long body = 178 + (long long)c.frames * frameBytes;
    c.sizeMatches = size == body || size == body + 8ll * c.frames;
    c.ok = true;
    return c;
}

static std::string ReadText(const std::string& path) {
    FILE* f = nullptr;
    if (fopen_s(&f, path.c_str(), "rb") != 0 || !f) return std::string();
    std::string s; char b[4096]; size_t n;
    while ((n = fread(b, 1, sizeof(b), f)) > 0) s.append(b, n);
    fclose(f);
    return s;
}

struct Frames {
    std::vector<uint8_t> px = std::vector<uint8_t>((size_t)W * H, 100);
    FrameSlot slot{};
    uint64_t n = 0;
    Frames() { slot.data = px.data(); slot.dataSize = px.size(); slot.width = W; slot.height = H; slot.bitDepth = 8; }
    FrameSlot* Next() { slot.timestamp = ++n * 10000; return &slot; }   // 100 fps, in us
};

static CaptureConfig Config(const std::string& dir, const char* prefix, int slots, int pct) {
    CaptureConfig cfg;
    cfg.outputDir      = dir;
    cfg.filePrefix     = prefix;
    cfg.limitType      = LimitType::Frames;
    cfg.limitFrames    = 100000;
    cfg.writeBufferCap = slots;
    cfg.cacheStopPct   = pct;
    return cfg;
}

// Submits as the capture thread would, as fast as it can, until the
// manager refuses (the guard tripped) or `most` frames went. The longest
// single call, in microseconds, goes to *worstUs.
static int Fill(CaptureManager& cm, Frames& fx, int most, double* worstUs = nullptr) {
    int accepted = 0;
    double worst = 0.0;
    for (int i = 0; i < most; ++i) {
        const auto t0 = std::chrono::steady_clock::now();
        const bool ok = cm.SubmitFromCaptureThread(fx.Next());
        const double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count();
        if (us > worst) worst = us;
        if (ok) ++accepted;
        else if (cm.DiskStopped() != CaptureManager::DiskStop::None) break;
    }
    if (worstUs) *worstUs = worst;
    return accepted;
}

int main() {
    printf("\n=== Phase 210.0: the recording cache safety stop ===\n\n");
    const std::string dir = TempDir();
    CreateDirectoryA(dir.c_str(), nullptr);

    printf("1. The rule\n");
    {
        Check(kCacheStopDefaultPct == 95, "the default is 95%");
        Check(!CacheAtStop(37, 40, 95) && CacheAtStop(38, 40, 95), "95% of 40 slots is 38 frames waiting, not 37");
        Check(!CacheAtStop(39, 40, 100) && CacheAtStop(40, 40, 100), "100% is the whole buffer");
        Check(!CacheAtStop(4096, 4096, 0) && !CacheAtStop(10, 0, 95), "0 is off, and an unallocated buffer never trips");
        Check(CacheAtStop(3892, 4096, 95) && !CacheAtStop(3891, 4096, 95),
              "the app's 4,096-slot buffer stops at 3,892 frames waiting");
        Check(ClampCacheStopPct(10) == 50 && ClampCacheStopPct(120) == 100 && ClampCacheStopPct(80) == 80,
              "Settings offers 50 to 100");
        Check(ParseCacheStopPct("") == 95 && ParseCacheStopPct("abc") == 95 && ParseCacheStopPct("90") == 90 &&
              ParseCacheStopPct("0") == 50 && ParseCacheStopPct("-5") == 50 && ParseCacheStopPct("250") == 100,
              "rig.ini: missing or junk is 95, and nothing there turns it off");
        Check(StepCacheStopPct(95, -1) == 90 && StepCacheStopPct(95, +1) == 100 &&
              StepCacheStopPct(100, +1) == 100 && StepCacheStopPct(50, -1) == 50,
              "minus and plus move 5% and stop at the ends");
        Check(StepCacheStopPct(97, -1) == 95 && StepCacheStopPct(97, +1) == 100 && StepCacheStopPct(97, 0) == 97,
              "a hand-edited 97 steps to the 5% grid");
        Check(CacheStopLabel(90) == L"Stop at 90% full", "Settings says it plainly");
        const std::string n = CacheStopNotice(95);
        Check(n.find("reached 95%") != std::string::npos && n.find("being written to disk") != std::string::npos,
              "the bar names the percent and says the frames are being written", n);
        const std::string l = CacheStopLogLine(38, 40, 95, 76800.0);
        Check(l.find("95% full (38 of 40 frames") != std::string::npos && l.find("95% safety stop") != std::string::npos,
              "the log line gives the fill and the setting", l);
        Check(CacheFillPct(38, 40) == 95 && CacheFillPct(41, 40) == 100 && CacheFillPct(5, 0) == 0, "fill in whole percent");

        // Tonight's numbers (2026-12-19): 38.3 fps of 3840x2160 in, about
        // 60% of it written, into 4,096 slots: the buffer gains ~15 frames
        // a second, so from empty it reaches 95% (3,892) in about 4:20.
        CacheFillWatch w;
        double left = -1.0;
        Check(w.Update(0.0, 0, 4096, 95) < 0.0, "the readout gives no time from one sample");
        for (int i = 1; i <= 3; ++i) left = w.Update(i * 0.5, (uint64_t)(i * 0.5 * 15.0), 4096, 95);
        Check(left < 0.0, "nor before 2 s of samples");
        for (int i = 4; i <= 40; ++i) left = w.Update(i * 0.5, (uint64_t)(i * 0.5 * 15.0), 4096, 95);
        char d[96]; snprintf(d, sizeof(d), "%.0f s left at 300 frames waiting", left);
        Check(left > 235.0 && left < 245.0, "15 frames a second gained: (3892 - 300) / 15, about 4:00", d);
        Check(CacheStopEta(95, left) == L"  stop at 95% in ~3:59" || CacheStopEta(95, left) == L"  stop at 95% in ~4:00" ||
              CacheStopEta(95, left) == L"  stop at 95% in ~4:01", "and says it in minutes");
        CacheFillWatch k;
        for (int i = 0; i <= 40; ++i) left = k.Update(i * 0.5, 120, 4096, 95);
        Check(left < 0.0 && CacheStopEta(95, left).empty(), "a buffer holding steady: no time, the disk keeps up");
        CacheFillWatch g;
        for (int i = 0; i <= 40; ++i) left = g.Update(i * 0.5, (uint64_t)(2000 - i * 20), 4096, 95);
        Check(left < 0.0, "a buffer draining: no time");
        CacheFillWatch o;
        for (int i = 0; i <= 40; ++i) left = o.Update(i * 0.5, (uint64_t)(i * 10), 4096, 0);
        Check(left < 0.0, "the stop off: no time");
    }

    printf("\n2. A slow disk fills a 40-slot buffer: stop at 95%%, flush it all\n");
    {
        CaptureManager cm;
        std::vector<std::string> log;
        std::mutex logMu;   // the writer thread logs too
        cm.SetLogCallback([&](const std::string& s) { std::lock_guard<std::mutex> lk(logMu); log.push_back(s); });
        cm.SetConfig(Config(dir, "guard95", 40, 95));
        Check(cm.StartRecording(W, H, 8), "a run starts with a 40-slot buffer", "");
        cm.SetGateOpen(true);
        cm.SetSlowWrite(0.0, -1.0, 20);   // 50 frames a second at most
        Frames fx;
        double worstUs = 0.0;
        const int accepted = Fill(cm, fx, 5000, &worstUs);
        char d[200];
        snprintf(d, sizeof(d), "%d frames taken, fill %d%%", accepted, cm.CacheStopFillPct());
        Check(cm.DiskStopped() == CaptureManager::DiskStop::CacheFull, "the run is flagged as stopped by the cache", d);
        Check(cm.CacheStopFillPct() == 95, "at 95%, not past it", d);
        Check(accepted < 200, "long before 5,000 frames went", d);
        Check(cm.FramesDropped() == 0, "no frame was dropped on the way");
        // The camera keeps sending while the render loop gets round to it.
        int refused = 0;
        for (int i = 0; i < 300; ++i) if (!cm.SubmitFromCaptureThread(fx.Next())) ++refused;
        Check(refused == 300 && cm.FramesDropped() == 0,
              "after the flag nothing more is taken, and nothing counts as dropped",
              std::to_string(refused) + " refused, " + std::to_string(cm.FramesDropped()) + " dropped");
        Check(std::string(CaptureManager::DiskStopReason(cm.DiskStopped())) == "recording cache full",
              "its reason, for the log's [REC] stopped line");
        // RecordingController calls RequestStop; this test waits for the drain.
        cm.RequestStop(false);
        Check(cm.Flushing() || cm.FramesRecorded() == (uint32_t)accepted,
              "the stop returns at once and flushes on the writer's thread",
              std::to_string(cm.FlushPending()) + " still in RAM");
        cm.WaitForFlush();
        snprintf(d, sizeof(d), "%u written of %d taken", cm.FramesRecorded(), accepted);
        Check(cm.FramesRecorded() == (uint32_t)accepted, "every frame taken reached the file", d);
        const SerCheck c = ReadSer(cm.LastFilePath());
        Check(c.ok && c.frames == accepted && c.sizeMatches, "the SER is whole and its header counts them",
              std::to_string(c.frames) + " in the header");
        const DropReport dr = cm.LastDropReport();
        Check(dr.droppedBuffer == 0 && dr.framesWritten == (uint64_t)accepted, "the drop ledger agrees: none lost",
              std::to_string(dr.droppedBuffer) + " lost to the buffer");
        const std::string rec = ReadText(ObservationPathFor(cm.LastFilePath()));
        Check(rec.find("cache_stop_pct = 95") != std::string::npos && rec.find("ended = complete") != std::string::npos,
              "the observation record says the cache stop ended it, file complete");
        bool saidTrip = false, saidDone = false;
        std::lock_guard<std::mutex> lk(logMu);
        for (const auto& s : log) {
            if (s.find("Recording cache 95% full (38 of 40 frames") != std::string::npos) saidTrip = true;
            if (s.find("Stopped at the 95% recording cache safety stop") != std::string::npos) saidDone = true;
        }
        Check(saidTrip, "the log says when it tripped, with the fill");
        Check(saidDone, "and that every frame taken was written");
        snprintf(d, sizeof(d), "slowest call %.0f us", worstUs);
        Check(worstUs < 50000.0, "no call from the camera waited on the disk", d);
    }

    printf("\n3. At 100%% it still loses nothing\n");
    {
        CaptureManager cm;
        cm.SetConfig(Config(dir, "guard100", 40, 100));
        Check(cm.StartRecording(W, H, 8), "a run starts at 100%");
        cm.SetSlowWrite(0.0, -1.0, 20);
        Frames fx;
        const int accepted = Fill(cm, fx, 5000);
        Check(cm.DiskStopped() == CaptureManager::DiskStop::CacheFull && cm.CacheStopFillPct() == 100,
              "flagged when the last slot fills", std::to_string(cm.CacheStopFillPct()) + "%");
        Check(cm.FramesDropped() == 0, "and not one frame dropped");
        cm.StopRecording(false);
        Check(cm.FramesRecorded() == (uint32_t)accepted, "every frame taken written");
    }

    printf("\n4. Off: the old behaviour\n");
    {
        CaptureManager cm;
        cm.SetConfig(Config(dir, "guardoff", 8, 0));
        Check(cm.StartRecording(W, H, 8), "a run starts with the stop off");
        cm.SetSlowWrite(0.0, -1.0, 20);
        Frames fx;
        int accepted = 0;
        for (int i = 0; i < 400; ++i) if (cm.SubmitFromCaptureThread(fx.Next())) ++accepted;
        Check(cm.DiskStopped() == CaptureManager::DiskStop::None && cm.IsRecording(), "the run goes on");
        Check(cm.FramesDropped() > 0, "and the full buffer drops frames", std::to_string(cm.FramesDropped()) + " dropped");
        cm.StopRecording(false);
        Check(cm.FramesRecorded() == (uint32_t)accepted, "the frames it took are written");
    }

    printf("\n5. Lowered during a run\n");
    {
        CaptureManager cm;
        cm.SetConfig(Config(dir, "guardlive", 100, 95));
        Check(cm.StartRecording(W, H, 8), "a run starts at 95% of 100 slots");
        cm.SetSlowWrite(0.0, -1.0, 20);
        Check(cm.CacheStopPct() == 95, "the run took the config's 95%");
        Frames fx;
        for (int i = 0; i < 30; ++i) cm.SubmitFromCaptureThread(fx.Next());
        Check(cm.DiskStopped() == CaptureManager::DiskStop::None, "30 frames in: well under");
        cm.SetCacheStopPct(50);
        const int more = Fill(cm, fx, 5000);
        char d[80]; snprintf(d, sizeof(d), "%d more taken, fill %d%%", more, cm.CacheStopFillPct());
        Check(cm.DiskStopped() == CaptureManager::DiskStop::CacheFull && cm.CacheStopFillPct() == 50,
              "set to 50%: it stops at 50", d);
        Check(cm.Config().cacheStopPct == 50, "and the config keeps the new value for the next run");
        cm.StopRecording(false);
        Check(cm.FramesDropped() == 0, "nothing dropped");
    }

    printf("\n6. The render loop's path, then a clean next run\n");
    {
        CaptureManager cm;
        cm.SetConfig(Config(dir, "guardsubmit", 20, 90));
        Check(cm.StartRecording(W, H, 8), "a run starts at 90% of 20 slots");
        cm.SetSlowWrite(0.0, -1.0, 20);
        Frames fx;
        int accepted = 0;
        for (int i = 0; i < 2000 && cm.DiskStopped() == CaptureManager::DiskStop::None; ++i)
            if (cm.SubmitFrame(fx.Next())) ++accepted;
        Check(cm.DiskStopped() == CaptureManager::DiskStop::CacheFull && cm.CacheStopFillPct() == 90,
              "SubmitFrame trips it too", std::to_string(cm.CacheStopFillPct()) + "%");
        Check(!cm.SubmitFrame(fx.Next()) && cm.FramesDropped() == 0, "and takes nothing after");
        cm.StopRecording(false);
        Check(cm.FramesRecorded() == (uint32_t)accepted, "every frame taken written");
        cm.ClearSlowWrite();
        Check(cm.StartRecording(W, H, 8), "the next run starts");
        Check(cm.DiskStopped() == CaptureManager::DiskStop::None && cm.CacheStopFillPct() == 0,
              "with nothing left of the last stop");
        Check(cm.SubmitFromCaptureThread(fx.Next()), "and takes frames");
        cm.StopRecording(false);
    }

    printf("\n7. The camera keeps calling while the writer drains\n");
    {
        // A second thread plays the camera at full speed through the trip
        // and the drain; the stop must finish and no call may wait.
        CaptureManager cm;
        cm.SetConfig(Config(dir, "guardrace", 64, 95));
        Check(cm.StartRecording(W, H, 8), "a run starts with 64 slots");
        cm.SetSlowWrite(0.0, -1.0, 5);
        std::atomic<bool> go{true};
        std::atomic<int> taken{0};
        std::atomic<double> worst{0.0};
        std::thread cam([&] {
            Frames fx;
            while (go.load()) {
                const auto t0 = std::chrono::steady_clock::now();
                if (cm.SubmitFromCaptureThread(fx.Next())) taken.fetch_add(1);
                const double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count();
                if (us > worst.load()) worst.store(us);
            }
        });
        for (int i = 0; i < 500 && cm.DiskStopped() == CaptureManager::DiskStop::None; ++i)
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        Check(cm.DiskStopped() == CaptureManager::DiskStop::CacheFull, "the stop trips under a live camera");
        cm.RequestStop(false);
        const auto t0 = std::chrono::steady_clock::now();
        cm.WaitForFlush();
        const double drainSec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        go.store(false);
        cam.join();
        char d[120];
        snprintf(d, sizeof(d), "%u of %d written, drain %.1f s, slowest call %.0f us",
                 cm.FramesRecorded(), taken.load(), drainSec, worst.load());
        Check(cm.FramesRecorded() == (uint32_t)taken.load() && cm.FramesDropped() == 0,
              "the drain finishes with every frame taken, none dropped", d);
        Check(worst.load() < 50000.0, "and no camera call waited on it", d);
    }

    printf("\n");
    if (g_fail == 0) printf("=== cache_guard: all passed ===\n\n");
    else             printf("=== cache_guard: %d CHECK(S) FAILED ===\n\n", g_fail);
    return g_fail == 0 ? 0 : 1;
}
