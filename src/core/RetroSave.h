#pragma once
// ============================================================
// RetroSave.h -- phase 186.1b: a retro-record save, by the rules every
// recording keeps
//
// 186.1a wrote the ring straight to a SER: no observation record, no
// look at the disk, and a save that found no room or wrote nothing left
// whatever it had made. A recording has kept rules for all of that since
// phase 135, and a retro save is a recording of the last seconds, so it
// keeps the same ones:
//
//   * 135.1, the disk. Before the file opens, the frames to write, their
//     SER trailer and the sidecars must fit above the same floor
//     DiskFloorBytes gives a run (never less than 256 MiB free). When
//     they do not, the NEWEST frames that fit are kept and the oldest are
//     cut, because a save is pressed after the moment, so the moment is at
//     the end of the window. While it writes, the free space is checked
//     once a second (by time, as the writer does) against the frames still
//     to go; below the floor the save stops and closes the file whole. A
//     failed write ends the save the same way, said, not just logged.
//   * 135.2, the header on disk: SERWriter's own once-a-second count.
//   * 135.4, nothing written, nothing left: a save that wrote no frame
//     removes its file and quality sidecar and writes no record.
//   * 135.5, the thread is named (main.cpp, NameThisThread).
//
// The observation record (phase 48) says `capture = retro`, how many
// frames the disk rule cut (`retro_frames_cut`), and the run's own timing
// from the same DropLedger a recording uses, so a retro SER audits
// exactly like a recording (SerDropAudit.h). Its start and end are the
// frames' own: the wall clock when the ring froze, less how long before
// that each frame was stamped. The rig's settings in it are those at the
// save, the end of the window, not its start: the ring keeps pixels, not
// settings.
//
// Pure (no Windows): the file goes through a RetroSink, the disk through
// callbacks, so tests/retro_save.cpp drives every rule on the bench.
// ============================================================

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

#include "DiskGuard.h"
#include "DropLedger.h"
#include "ObservationRecord.h"
#include "RetroRing.h"
#include "SerDropAudit.h"

namespace raduk::core {

// Where the frames go. main.cpp wraps SERWriter in one; the test writes a
// real SER of its own so the audit reads it back.
struct RetroSink {
    virtual ~RetroSink() = default;
    virtual bool Open(const std::string& path, int width, int height, int bitDepth, bool bayer) = 0;
    virtual bool Write(const uint8_t* data, size_t bytes, uint64_t timestampUs) = 0;
    virtual bool Close() = 0;
};

struct RetroSaveRequest {
    std::string path;            // <dir>\<target>_retro_<time>.ser
    int    width = 0, height = 0, bitDepth = 8;
    bool   bayer = false;
    size_t frameBytes = 0;
    ObservationRecord record;    // from the rig, at the save
    int64_t unixAtFreeze = 0;    // wall clock (UTC s) when the ring froze
    double  stampAtFreeze = 0.0; // the capture clock (s) at the same moment: the newest frame's stamp
};

struct RetroSaveEnv {
    std::function<uint64_t()> freeBytes;   // on the output volume; UINT64_MAX when it cannot tell
    std::function<double()>   nowSec;      // a monotonic clock, for the once-a-second check
    std::function<bool(const std::string&)> removeFile;
    std::function<bool(const std::string&, const std::string&)> writeText;   // AtomicWriteText
};

struct RetroSaveResult {
    bool        ok = false;          // every frame kept after the disk rule, file whole, record written
    size_t      framesHeld = 0;      // in the ring when it froze
    size_t      framesCut = 0;       // oldest, left out because the disk had no room for them
    uint32_t    framesWritten = 0;
    std::string stop;                // empty, or why the save ended early
    bool        fileComplete = false;
    bool        removedEmpty = false;
    bool        recordWritten = false;
    std::string recordPath;
    double      spanSec = 0.0;       // first written frame to last
    DropReport  drops;               // from the frames written, as they were written
    SerAudit    audit;               // the file read back (phase 146.1)
};

inline std::string RetroQualityPathFor(const std::string& path) {
    return CaptureBasePath(path) + "_quality.txt";
}

// The most frames of `frameBytes` that fit in `freeB` under phase 135.1's
// floor. 0 when the volume is already below 256 MiB.
inline size_t RetroFramesThatFit(uint64_t freeB, size_t frameBytes, size_t want) {
    if (want == 0 || frameBytes == 0) return 0;
    if (DiskFloorBytes(want, frameBytes, want) <= freeB) return want;
    if (freeB < kDiskFloorMinBytes || freeB <= kDiskSidecarBytes) return 0;
    const uint64_t per = (uint64_t)frameBytes + kSerTrailerPerFrame;
    const uint64_t fit = (freeB - kDiskSidecarBytes) / per;
    return (size_t)(std::min<uint64_t>)(fit, want);
}

inline RetroSaveResult SaveRetroWindow(const std::vector<RetroRing::SlotView>& held,
                                       const RetroSaveRequest& rq, RetroSink& sink,
                                       const RetroSaveEnv& env) {
    RetroSaveResult res;
    res.framesHeld = held.size();
    if (held.empty() || rq.frameBytes == 0) { res.stop = "nothing kept to save"; return res; }

    auto freeNow = [&]() -> uint64_t { return env.freeBytes ? env.freeBytes() : UINT64_MAX; };

    // 135.1 before the file opens: the newest frames that fit.
    const size_t keep = RetroFramesThatFit(freeNow(), rq.frameBytes, held.size());
    res.framesCut = held.size() - keep;
    if (keep == 0) { res.stop = "disk nearly full: no room for any frame"; return res; }
    const size_t first = held.size() - keep;

    if (!sink.Open(rq.path, rq.width, rq.height, rq.bitDepth, rq.bayer)) {
        res.stop = "could not open the file";
        return res;
    }

    DropLedger ledger;
    ledger.Begin(0);
    double lastCheck = env.nowSec ? env.nowSec() : 0.0;
    double firstStamp = 0.0, lastStamp = 0.0;
    for (size_t i = first; i < held.size(); ++i) {
        // 135.1 while it writes: once a second, the frames still to go.
        if (env.nowSec) {
            const double t = env.nowSec();
            if (t - lastCheck >= 1.0) {
                lastCheck = t;
                const uint64_t left = held.size() - i;
                const uint64_t floor = DiskFloorBytes(left, rq.frameBytes, res.framesWritten + left);
                const uint64_t freeB = freeNow();
                if (freeB < floor) {
                    char b[160];
                    std::snprintf(b, sizeof b, "disk nearly full: %.0f MB free, %.0f MB needed for the %llu frames left",
                                  freeB / 1048576.0, floor / 1048576.0, (unsigned long long)left);
                    res.stop = b;
                    break;
                }
            }
        }
        const uint64_t us = (uint64_t)std::llround(held[i].timestamp * 1e6);
        if (!sink.Write(held[i].data, rq.frameBytes, us)) { res.stop = "disk write failed"; break; }
        if (res.framesWritten == 0) firstStamp = held[i].timestamp;
        lastStamp = held[i].timestamp;
        ledger.OnWritten(us);
        ++res.framesWritten;
    }
    res.fileComplete = sink.Close();

    // 135.4: nothing written, nothing left behind.
    if (res.framesWritten == 0) {
        if (env.removeFile) {
            const bool gone = env.removeFile(rq.path);
            env.removeFile(RetroQualityPathFor(rq.path));
            res.removedEmpty = gone;
        }
        if (res.stop.empty()) res.stop = "no frame written";
        return res;
    }

    res.spanSec = lastStamp - firstStamp;
    res.drops = ledger.Finish(0, 0, 0, ObsKnown(rq.record.exposureMs) ? rq.record.exposureMs : 0.0);

    ObservationRecord r = rq.record;
    {
        const size_t slash = rq.path.find_last_of("\\/");
        r.file = slash == std::string::npos ? rq.path : rq.path.substr(slash + 1);
    }
    if (r.frameType.empty()) r.frameType = "Light";
    r.capture = "retro";
    r.retroFramesCut = (int)res.framesCut;
    r.width = rq.width; r.height = rq.height; r.bitDepth = rq.bitDepth;
    if (rq.unixAtFreeze > 0) {
        r.startUnix = rq.unixAtFreeze - (int64_t)std::llround(rq.stampAtFreeze - firstStamp);
        r.endUnix   = rq.unixAtFreeze - (int64_t)std::llround(rq.stampAtFreeze - lastStamp);
    }
    r.durationSec = res.spanSec;
    r.frames = (int)res.framesWritten;
    r.framesDropped = 0;        // nothing between the ring and the file was lost
    r.skippedByChoice = 0;      // the ring keeps every frame, gate or pause
    if (res.drops.haveTiming) {
        r.timestampGaps = (int)res.drops.gaps;
        r.framesUnexplained = (int)res.drops.unexplained;
        r.medianIntervalMs = res.drops.medianIntervalMs;
        r.effectiveFps = res.drops.effectiveFps;
        r.rateLimit = res.drops.exposureLimited ? "exposure" : "transfer";
    }
    r.ended = res.fileComplete ? "complete" : "incomplete";

    res.recordPath = ObservationPathFor(rq.path);
    res.recordWritten = env.writeText && env.writeText(res.recordPath, SerializeObservation(r));
    res.audit = AuditSer(rq.path);
    res.ok = res.stop.empty() && res.fileComplete && res.recordWritten &&
             res.framesCut == 0 && res.framesWritten == keep;
    return res;
}

// One line for the log and the notification.
inline std::string RetroSaveSummary(const RetroSaveResult& r, const std::string& path) {
    char b[600];
    if (r.framesWritten == 0) {
        std::snprintf(b, sizeof b, "FAILED: %s; nothing saved%s", r.stop.c_str(),
                      r.removedEmpty ? " (the empty file was removed)" : "");
        return b;
    }
    std::string why;
    if (r.framesCut) {
        char c[120];
        std::snprintf(c, sizeof c, "; the oldest %zu of %zu frames left out, no room on the disk",
                      r.framesCut, r.framesHeld);
        why += c;
    }
    if (!r.stop.empty()) why += "; stopped early: " + r.stop;
    if (!r.fileComplete) why += "; the file did not close whole";
    if (!r.recordWritten) why += "; the observation record was not written";
    std::snprintf(b, sizeof b, "%s: %u frames, %.1f s, to %s%s",
                  r.ok ? "saved" : "saved in part", r.framesWritten, r.spanSec, path.c_str(), why.c_str());
    return b;
}

// ── The status window's RETRO row ───────────────────────────
//
// How many seconds the ring holds now, against the seconds asked for in
// rig.ini, so whoever is about to press Ctrl+Shift+K knows what it would
// keep. Shown only while RetroSeconds is set.
struct RetroStatus {
    bool        show = false;
    float       pct = 0.0f;
    std::string bar;      // fits the window's 64-character bar text
    std::string ram;      // the right-hand value
    bool        warn = false;
};

inline RetroStatus RetroStatusFor(double askedSec, double heldSec, double capacitySec,
                                  double ramBytes, bool saving, bool ramLimited) {
    RetroStatus s;
    if (!(askedSec > 0.0)) return s;
    s.show = true;
    char b[80];
    if (ramBytes > 0.0) {
        std::snprintf(b, sizeof b, "%.1f GB", ramBytes / 1e9);
        s.ram = b;
    } else {
        s.ram = "--";
    }
    if (saving) {
        s.pct = 100.0f;
        s.bar = "saving: new frames not kept until it ends";
        return s;
    }
    if (!(capacitySec > 0.0)) {
        s.bar = "waiting for the camera";
        return s;
    }
    if (heldSec < 0.0) heldSec = 0.0;
    if (heldSec > capacitySec) heldSec = capacitySec;
    s.pct = (float)(std::min)(100.0, heldSec / askedSec * 100.0);
    if (ramLimited) {
        std::snprintf(b, sizeof b, "%.0f s held, RAM caps it at %.0f of %.0f s",
                      heldSec, capacitySec, askedSec);
        s.warn = true;
    } else {
        std::snprintf(b, sizeof b, "%.0f s held of %.0f s  Ctrl+Shift+K saves", heldSec, askedSec);
    }
    s.bar = b;
    return s;
}

} // namespace raduk::core
