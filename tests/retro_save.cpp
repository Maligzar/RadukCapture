// ============================================================
//  retro_save: phase 186.1b. A retro-record save keeps the rules every
//  recording keeps (RetroSave.h).
//
//    1. A whole window: a SER whose stamps are contiguous with zero drops
//       (the file read back through SerDropAudit), and an observation
//       record marked `capture = retro` with the run's own start, end and
//       timing.
//    2. Phase 135.1 before the file opens: not enough room keeps the
//       NEWEST frames that fit and says how many were cut; below 256 MiB
//       nothing is opened at all.
//    3. 135.1 while it writes: the free space falls mid-save, the save
//       stops, the file closes whole and the record says what it holds.
//    4. A failed write ends the save, said.
//    5. 135.4: a save that wrote nothing leaves no file, no sidecar and no
//       record.
//    6. The record reads back (capture and retro_frames_cut survive).
//    7. The status window's RETRO row.
// ============================================================

#include "core/RetroSave.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

using namespace raduk::core;

static int g_fail = 0;
static void Check(bool ok, const std::string& what, const std::string& detail = "") {
    std::printf("  [%s] %-64s %s\n", ok ? "PASS" : "FAIL", what.c_str(), detail.c_str());
    if (!ok) g_fail++;
}

// A real SER on disk (header, frames, 100 ns trailer) so the audit reads
// back what was written. failAt: the Nth Write fails (1-based), 0 never.
struct FileSink : RetroSink {
    std::string path;
    int w = 0, h = 0, bits = 8;
    std::vector<uint8_t> pixels;
    std::vector<int64_t> ticks;
    int failAt = 0, writes = 0;
    bool closed = false;
    bool Open(const std::string& p, int width, int height, int bitDepth, bool) override {
        path = p; w = width; h = height; bits = bitDepth; return true;
    }
    bool Write(const uint8_t* data, size_t bytes, uint64_t us) override {
        ++writes;
        if (failAt && writes >= failAt) return false;
        pixels.insert(pixels.end(), data, data + bytes);
        ticks.push_back((int64_t)us * 10 + 638000000000000000LL);
        return true;
    }
    bool Close() override {
        closed = true;
        std::vector<uint8_t> b(178, 0);
        auto put = [&](size_t at, int32_t v) { std::memcpy(b.data() + at, &v, 4); };
        std::memcpy(b.data(), "LUCAM-RECORDER", 14);
        put(18, 8); put(22, 0); put(26, w); put(30, h); put(34, bits); put(38, (int32_t)ticks.size());
        std::memcpy(b.data() + 82, "retro test", 10);
        b.insert(b.end(), pixels.begin(), pixels.end());
        for (int64_t t : ticks) { const size_t at = b.size(); b.resize(at + 8); std::memcpy(b.data() + at, &t, 8); }
        FILE* f = std::fopen(path.c_str(), "wb");
        if (!f) return false;
        std::fwrite(b.data(), 1, b.size(), f);
        std::fclose(f);
        return true;
    }
};

static bool Exists(const std::string& p) { FILE* f = std::fopen(p.c_str(), "rb"); if (f) std::fclose(f); return f != nullptr; }
static std::string ReadAll(const std::string& p) { std::ifstream f(p); std::stringstream s; s << f.rdbuf(); return s.str(); }
static bool WriteText(const std::string& p, const std::string& t) { FILE* f = std::fopen(p.c_str(), "wb"); if (!f) return false; std::fwrite(t.data(), 1, t.size(), f); std::fclose(f); return true; }
static bool Remove(const std::string& p) { return std::remove(p.c_str()) == 0; }
static void Clean(const std::string& ser) { std::remove(ser.c_str()); std::remove(ObservationPathFor(ser).c_str()); std::remove(RetroQualityPathFor(ser).c_str()); }

// A ring of n frames of 16x8 8-bit, 20 ms apart (50 fps), frozen.
struct Window {
    RetroRing ring;
    std::vector<RetroRing::SlotView> view;
    double newest = 0;
    explicit Window(int n, double t0 = 1000.0) {
        ring.Configure((size_t)n, 128);
        for (int i = 0; i < n; ++i) {
            uint8_t f[128]; std::memset(f, (uint8_t)(i & 0xff), sizeof f);
            ring.Push(f, sizeof f, t0 + i * 0.020);
            newest = t0 + i * 0.020;
        }
        view = ring.Freeze(0.0, 0.0);
    }
};

static RetroSaveRequest Request(const std::string& path, double stampAtFreeze) {
    RetroSaveRequest rq;
    rq.path = path; rq.width = 16; rq.height = 8; rq.bitDepth = 8; rq.bayer = false; rq.frameBytes = 128;
    rq.record.target = "Jupiter";
    rq.record.camera = "Test camera";
    rq.record.exposureMs = 5.0;
    rq.unixAtFreeze = 1797000000;   // 2026-12-12
    rq.stampAtFreeze = stampAtFreeze;
    return rq;
}

static RetroSaveEnv Env(uint64_t freeB) {
    RetroSaveEnv e;
    e.freeBytes = [freeB]() { return freeB; };
    e.removeFile = Remove;
    e.writeText = WriteText;
    return e;
}

int main() {
    std::printf("Retro save (phase 186.1b)\n");

    // 1. A whole window.
    {
        const std::string ser = "retro_save_whole.ser";
        Clean(ser);
        Window win(250);
        FileSink sink;
        const auto r = SaveRetroWindow(win.view, Request(ser, win.newest), sink, Env(UINT64_MAX));
        Check(r.ok && r.framesWritten == 250 && r.framesCut == 0 && r.stop.empty(), "250 frames held, 250 saved", RetroSaveSummary(r, ser));
        Check(r.audit.ok && r.audit.frames == 250, "the SER reads back", r.audit.error);
        Check(r.audit.report.gaps == 0 && r.audit.report.impliedMissing == 0 && r.audit.report.unexplained == 0,
              "its stamps are contiguous: zero gaps, zero missing", DropLine(r.audit.report, r.audit.camera));
        Check(std::fabs(r.audit.report.nominalFps - 50.0) < 0.01, "50 fps from the trailer", std::to_string(r.audit.report.nominalFps));
        Check(r.drops.gaps == 0 && r.drops.haveTiming && std::fabs(r.spanSec - 249 * 0.020) < 1e-6, "and the save's own ledger agrees");
        const std::string text = ReadAll(ObservationPathFor(ser));
        ObservationRecord rec; std::string why;
        Check(ParseObservation(text, rec, &why), "the observation record parses", why);
        Check(rec.capture == "retro", "it is marked capture = retro", rec.capture);
        Check(rec.frames == 250 && rec.framesDropped == 0 && rec.retroFramesCut == 0, "frames 250, none dropped, none cut");
        Check(rec.endUnix == 1797000000 && rec.startUnix == 1797000000 - 5, "start and end from the frames' own stamps",
              std::to_string(rec.startUnix) + " .. " + std::to_string(rec.endUnix));
        Check(std::fabs(rec.durationSec - 4.98) < 0.01 && rec.timestampGaps == 0 && rec.framesUnexplained == 0,
              "duration 4.98 s, no gaps, nothing unexplained");
        Check(rec.file == ser && rec.target == "Jupiter" && rec.frameType == "Light" && rec.ended == "complete",
              "file, target, Light, complete");
        Check(win.ring.Frozen(), "the ring stays frozen until the caller thaws it");
        Clean(ser);
    }

    // 2a. Too little room: the newest that fit, the oldest cut.
    {
        const std::string ser = "retro_save_cut.ser";
        Clean(ser);
        Window win(300);
        // Room for exactly 280 one-MiB frames above the sidecar allowance
        // (284 MiB, over the 256 MiB floor); 300 asked.
        const size_t fb = 1u << 20;   // 1 MiB frames, for the arithmetic only
        const uint64_t freeB = kDiskSidecarBytes + 280ull * (fb + kSerTrailerPerFrame) + 17;
        Check(RetroFramesThatFit(freeB, fb, 300) == 280, "the arithmetic: room for 280 of 300", std::to_string(RetroFramesThatFit(freeB, fb, 300)));
        Check(RetroFramesThatFit(kDiskSidecarBytes + 200ull * (fb + kSerTrailerPerFrame), fb, 300) == 0,
              "room for 200 but under 256 MiB free: none, as a recording would stop");
        Check(RetroFramesThatFit(kDiskFloorMinBytes - 1, 128, 10) == 0, "below 256 MiB free: nothing fits");
        Check(RetroFramesThatFit(UINT64_MAX, 128, 10) == 10, "plenty of room: all of them");
        // The save itself, at 128-byte frames: 256 MiB + a little holds
        // all 300, so make the volume 255 MiB to refuse it.
        FileSink sink;
        const auto r = SaveRetroWindow(win.view, Request(ser, win.newest), sink, Env(kDiskFloorMinBytes - 1));
        Check(!r.ok && r.framesWritten == 0 && r.framesCut == 300 && r.stop.find("disk nearly full") == 0,
              "below the floor: refused before the file opens", r.stop);
        Check(sink.path.empty() && !Exists(ser) && !Exists(ObservationPathFor(ser)), "no file and no record were made");
    }
    {
        // 2b. A partial fit at real frame sizes: 640x480 8-bit (307,200 B).
        const std::string ser = "retro_save_newest.ser";
        Clean(ser);
        const size_t fb = 640 * 480;
        const uint64_t freeB = kDiskSidecarBytes + 1000ull * (fb + kSerTrailerPerFrame) + 5;   // ~293 MiB
        Check(freeB > kDiskFloorMinBytes, "a volume just over the floor", std::to_string(freeB / 1048576) + " MiB");
        RetroRing ring;
        ring.Configure(1500, fb);
        std::vector<uint8_t> f(fb);
        for (int i = 0; i < 1500; ++i) { std::memset(f.data(), i & 0xff, fb); ring.Push(f.data(), fb, 50.0 + i * 0.005); }
        const auto view = ring.Freeze(0.0, 0.0);
        FileSink sink;
        auto rq = Request(ser, 50.0 + 1499 * 0.005);
        rq.width = 640; rq.height = 480; rq.frameBytes = fb;
        const auto r = SaveRetroWindow(view, rq, sink, Env(freeB));
        Check(r.framesWritten == 1000 && r.framesCut == 500 && !r.ok, "1000 of 1500 fit: 1000 saved, 500 cut", RetroSaveSummary(r, ser));
        Check(!sink.pixels.empty() && sink.pixels[0] == (uint8_t)(500 & 0xff) && sink.pixels.back() == (uint8_t)(1499 & 0xff),
              "the NEWEST 1000: frames 500 to 1499");
        ObservationRecord rec; ParseObservation(ReadAll(ObservationPathFor(ser)), rec);
        Check(rec.capture == "retro" && rec.retroFramesCut == 500 && rec.frames == 1000, "the record says 500 were cut");
        Check(RetroSaveSummary(r, ser).find("oldest 500 of 1500") != std::string::npos, "and the summary says so");
        Clean(ser);
    }

    // 3. The disk fills mid-save: stopped at the once-a-second check.
    {
        const std::string ser = "retro_save_midway.ser";
        Clean(ser);
        Window win(200);
        FileSink sink;
        double clock = 0.0;
        uint64_t freeB = UINT64_MAX;
        RetroSaveEnv e = Env(0);
        e.freeBytes = [&]() { return freeB; };
        // Each frame takes 10 ms of "disk"; after frame 60 the volume is
        // nearly full. The check runs once a second, so it sees it by ~100.
        e.nowSec = [&]() { clock += 0.010; if (sink.writes >= 60) freeB = 100ull << 20; return clock; };
        const auto r = SaveRetroWindow(win.view, Request(ser, win.newest), sink, e);
        Check(!r.ok && r.stop.find("disk nearly full") == 0 && r.framesWritten >= 60 && r.framesWritten < 200,
              "stopped by the free-space check, part way", std::to_string(r.framesWritten) + " frames; " + r.stop);
        Check(sink.closed && r.fileComplete, "the file was closed whole");
        Check(r.framesWritten <= 60 + 101, "within a second of the disk filling (100 frames at 10 ms)");
        ObservationRecord rec; ParseObservation(ReadAll(ObservationPathFor(ser)), rec);
        Check(rec.frames == (int)r.framesWritten && rec.capture == "retro", "the record counts what the file holds");
        Clean(ser);
    }

    // 4. A failed write ends the save.
    {
        const std::string ser = "retro_save_writefail.ser";
        Clean(ser);
        Window win(100);
        FileSink sink; sink.failAt = 41;
        const auto r = SaveRetroWindow(win.view, Request(ser, win.newest), sink, Env(UINT64_MAX));
        Check(!r.ok && r.stop == "disk write failed" && r.framesWritten == 40 && sink.closed,
              "write 41 fails: 40 kept, the file closed, the reason said", RetroSaveSummary(r, ser));
        Check(RetroSaveSummary(r, ser).find("saved in part") == 0, "the summary does not call it saved");
        Clean(ser);
    }

    // 5. Nothing written: nothing left behind.
    {
        const std::string ser = "retro_save_empty.ser";
        Clean(ser);
        Window win(50);
        FileSink sink; sink.failAt = 1;
        WriteText(RetroQualityPathFor(ser), "stale");
        const auto r = SaveRetroWindow(win.view, Request(ser, win.newest), sink, Env(UINT64_MAX));
        Check(!r.ok && r.framesWritten == 0 && r.removedEmpty, "the first write fails: the file is removed");
        Check(!Exists(ser) && !Exists(RetroQualityPathFor(ser)) && !Exists(ObservationPathFor(ser)),
              "no SER, no quality sidecar, no record");
        Check(RetroSaveSummary(r, ser).find("FAILED") == 0, "the summary says it failed", RetroSaveSummary(r, ser));
        const auto none = SaveRetroWindow({}, Request(ser, 0), sink, Env(UINT64_MAX));
        Check(!none.ok && none.stop == "nothing kept to save", "an empty ring saves nothing");
        Clean(ser);
    }

    // 6. Round trip of the new keys, and an ordinary record has neither.
    {
        ObservationRecord r; r.file = "a.ser"; r.capture = "retro"; r.retroFramesCut = 7;
        const std::string t = SerializeObservation(r);
        Check(t.find("capture = retro\n") != std::string::npos && t.find("retro_frames_cut = 7\n") != std::string::npos,
              "capture and retro_frames_cut are written");
        ObservationRecord back; ParseObservation(t, back);
        Check(back.capture == "retro" && back.retroFramesCut == 7, "and read back");
        ObservationRecord plain; plain.file = "b.ser";
        const std::string p = SerializeObservation(plain);
        Check(p.find("\ncapture =") == std::string::npos && p.find("retro_frames_cut") == std::string::npos,
              "an ordinary recording writes neither");
    }

    // 7. The status window's row.
    {
        Check(!RetroStatusFor(0, 0, 0, 0, false, false).show, "RetroSeconds 0: no row");
        const auto w = RetroStatusFor(60, 0, 0, 0, false, false);
        Check(w.show && w.bar == "waiting for the camera" && w.ram == "--", "set, no camera yet: waiting", w.bar);
        const auto h = RetroStatusFor(60, 45.2, 60, 2.5e9, false, false);
        Check(std::fabs(h.pct - 45.2f / 60 * 100) < 0.01f && h.bar == "45 s held of 60 s  Ctrl+Shift+K saves" && h.ram == "2.5 GB",
              "45 s of 60: three quarters, the key named", h.bar);
        const auto c = RetroStatusFor(60, 25, 20, 1e9, false, true);
        Check(c.warn && c.bar == "20 s held, RAM caps it at 20 of 60 s", "RAM-limited: says the cap", c.bar);
        const auto s = RetroStatusFor(60, 60, 60, 1e9, true, false);
        Check(s.pct == 100.0f && s.bar.find("saving") == 0, "while saving: says so", s.bar);
        for (const auto& x : {w, h, c, s}) Check(x.bar.size() < 64 && x.ram.size() < 24, "fits the window's row: " + x.bar);
    }

    std::printf(g_fail ? "retro_save: %d FAILED\n" : "retro_save: all passed\n", g_fail);
    return g_fail ? 1 : 0;
}
