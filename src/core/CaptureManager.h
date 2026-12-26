#pragma once
// ============================================================
// CaptureManager.h — Recording orchestration for RadukCapture
// Coordinates: RingBuffer (preview) -> WriteBuffer (RAM) ->
//              writer thread -> ICaptureWriter (disk).
//
// The capture thread keeps running at full speed (it only feeds
// the preview RingBuffer). CaptureManager taps the preview ring
// from the render loop: each preview frame is also pushed into
// the WriteBuffer when recording is active.
//
// The writer thread drains WriteBuffer to disk asynchronously,
// completely decoupled from the capture thread.
// ============================================================

#include "DiskBudget.h"
#include "WriteBuffer.h"
#include "SERWriter.h"
#include "FITSWriter.h"
#include "AVIWriter.h"   // phase 147
#include "SessionLog.h"
#include "FrameSlot.h"
#include "Sharpness.h"
#include "ObservationRecord.h"
#include "DetailMeter.h"
#include "SeeingRun.h"   // phase 188.1b
#include "AircraftRun.h" // phase 204.3
#include "DropLedger.h"
#include "CacheGuard.h"   // phase 210.0
#include "Paths.h"
#include "WinJuposPackage.h"   // phase 192.1
#include <string>
#include <thread>
#include <atomic>
#include <mutex>
#include <chrono>
#include <functional>   // SetOnComplete
#include <cctype>
#include <cstdio>
#include <ctime>
#include <windows.h>
#include "CoreLog.h"

namespace raduk::core {

enum class LimitType { Frames, Time };
// Phase 147: AVI joins SER and FITS. The order is the panel's list.
enum class CaptureFormat { SER, FITS, AVI };

// As rig.ini spells it, and the file's extension. Anything else is SER,
// the default.
inline CaptureFormat CaptureFormatFromName(const std::string& name) {
    if (name == "fits") return CaptureFormat::FITS;
    if (name == "avi")  return CaptureFormat::AVI;
    return CaptureFormat::SER;
}
inline const char* CaptureFormatName(CaptureFormat f) {
    switch (f) {
        case CaptureFormat::FITS: return "fits";
        case CaptureFormat::AVI:  return "avi";
        default:                  return "ser";
    }
}

// Phase 147: why a run cannot start in this format at this depth, or
// empty when it can. AVI holds 8-bit frames; a 16-bit run is refused
// before the file opens rather than losing its low byte without a word.
inline std::string CaptureFormatRefusal(CaptureFormat f, int bitDepth) {
    if (f == CaptureFormat::AVI && bitDepth != 8)
        return "AVI holds 8-bit frames: set the camera to RAW8, or choose SER or FITS for " +
               std::to_string(bitDepth) + "-bit";
    return std::string();
}

// AutoStakkert opens a FITS cube when a person loads it, but its headless
// /process /hide run never starts on one: measured 2026-11-01 on 100 and
// 1436 frames, the switches logged and no "Processing started", where a
// SER stacks in under a minute. The caller asks first, and shows the
// window instead of waiting on a hidden run that will time out.
// Case-insensitive: a path can come from a file dialog.
inline bool IsFitsCapture(const std::string& path) {
    const std::string ext = ".fits";
    if (path.size() < ext.size()) return false;
    const size_t at = path.size() - ext.size();
    for (size_t i = 0; i < ext.size(); ++i)
        if (tolower((unsigned char)path[at + i]) != ext[i]) return false;
    return true;
}

struct CaptureConfig {
    std::string outputDir   = Paths::Captures();
    std::string filePrefix  = "Capture";      // e.g. "Jupiter"
    std::string frameType   = "Light";        // Phase 44: Light/Dark/Flat/Bias
    LimitType   limitType   = LimitType::Frames;
    uint32_t    limitFrames = 1000;
    double      limitTimeSec = 60.0;
    // Phase 157.0d: the most write-buffer slots a run may take, 0 for no
    // cap (PlanWriteBufferSlots decides). Replaces writeBufferSlots, which
    // was set to 512 and read by nothing. Tests use it to fill a buffer
    // in seconds rather than minutes.
    int         writeBufferCap = 0;
    CaptureFormat format = CaptureFormat::SER;
    // Phase 108. Stop a run this far in, whatever the other limit says.
    // 0 never stops. Set per run, because it depends on the target.
    double      derotationStopSec = 0.0;
    // Rename a finished Light for WinJUPOS when it closes.
    bool        winJuposNames = false;
    // Phase 192.1: WinJUPOS-ready packaging (rig.ini NameConvention,
    // PackageRename, ObserverCode). Anything but Off takes the place of
    // winJuposNames' rename for a Light and writes <base>_winjupos.txt.
    NameConvention nameConvention = NameConvention::Off;
    bool        packageRename = true;
    std::string observerCode;
    // Phase 108's derotation-free span for this run, for the sidecar.
    // 0 unknown (the stop above is 0 whenever the stop is off).
    double      derotationAllowedSec = 0.0;
    // Phase 210.0: stop the run when the write buffer (the recording's RAM
    // cache) is this full, percent, and write out what it holds
    // (CacheGuard.h). rig.ini CacheStopPct, set in Settings. 0 is off,
    // for tests that fill the buffer on purpose to count drops.
    int         cacheStopPct = kCacheStopDefaultPct;
};

struct CaptureStatus {
    std::atomic<bool>     recording{false};
    std::atomic<uint32_t> framesRecorded{0};
    std::atomic<uint32_t> framesDropped{0};    // write buffer overruns
    std::atomic<uint64_t> bytesWritten{0};
    std::atomic<double>   elapsedSec{0.0};
    std::string           currentFile;         // guarded by m_mutex
    std::string           lastError;           // guarded by m_mutex
};

class CaptureManager {
public:
    CaptureManager() = default;
    ~CaptureManager() { StopRecording(); WaitForFlush(); }

    CaptureManager(const CaptureManager&) = delete;
    CaptureManager& operator=(const CaptureManager&) = delete;

    // ── Setup ──────────────────────────────────────────────────

    void SetConfig(const CaptureConfig& cfg) { m_config = cfg; }
    const CaptureConfig& Config() const      { return m_config; }

    void SetSessionLog(SessionLog* log) { m_log = log; }

    // The rate the camera is actually delivering, fed from the readout
    // loop. Used only to size the write buffer at StartRecording: how
    // many seconds of disk stall a given slot count absorbs depends
    // entirely on the frame rate, and the manager cannot know it
    // otherwise. 0 until the first measurement arrives.
    void SetObservedFps(double fps) { m_lastKnownFps = fps; }

    // Where the scope is pointing, forwarded into the SER sidecar so a
    // morning-after review can tell one run from another by how much
    // atmosphere it was shot through. Fed from the readout loop.
    void NoteSky(double altDeg, double azDeg, double airmass,
                 double seeingFactor, double dispersionArcsec) {
        if (m_status.recording.load())
            m_writer->NoteSkyConditions(altDeg, azDeg, airmass,
                                       seeingFactor, dispersionArcsec);
    }

    // Phase 188.1b: a seeing figure worked out while this run records
    // (main.cpp passes each one SeeingFeed gives, every 5 s). The stop
    // writes the run's median into the observation record and says it in
    // the log. Any thread; ignored when nothing is recording.
    void NoteSeeing(double arcsec, bool rough, double shakeHz, SeeingMode mode) {
        std::lock_guard<std::mutex> lk(m_seeingMu);
        if (m_status.recording.load()) m_seeingRun.Offer(arcsec, rough, shakeHz, mode);
    }
    SeeingRun RunSeeing() const {
        std::lock_guard<std::mutex> lk(m_seeingMu);
        return m_seeingRun;
    }

    // Phase 48: who fills in the observation record. Called on the
    // thread that calls StartRecording(), just before the file opens,
    // and expected to fill in what only the app knows -- target,
    // profile, exposure, gain, focuser, mount position. The manager
    // adds the file, the format and the run's own numbers itself, so
    // EVERY route into a recording leaves a record, including the
    // format-change restart, not just the RECORD button.
    void SetObservationSource(std::function<void(ObservationRecord&)> fn) {
        m_obsSource = std::move(fn);
    }
    // Phase 146.0: the camera's cumulative dropped-frame count (the
    // SDK's), read at the start and end of each run so the run is charged
    // only its own share. Unset: SDK drops are reported as 0.
    void SetSdkDropSource(std::function<int()> fn) { m_sdkDropSource = std::move(fn); }
    // The last finished run's ledger.
    DropReport LastDropReport() const { std::lock_guard<std::mutex> lk(m_mutex); return m_lastDrops; }
    // 2026-11-08: who names the run. Called on the thread that calls
    // StartRecording(), before the file path is built, with the
    // configured prefix; returns the prefix to use. Like the
    // observation source, set once, so every route into a recording --
    // RECORD, the remote command, a format-change restart -- is named
    // the same way. Unset, the configured prefix is used.
    void SetPrefixSource(std::function<std::string(const std::string&)> fn) {
        m_prefixSource = std::move(fn);
    }
    // Path of the most recently written record, empty if none yet.
    const std::string& LastObservationPath() const { return m_lastObsPath; }

    // ── Recording control ──────────────────────────────────────

    // Start recording. Allocates write buffer, opens the file, starts writer thread.
    // frameSizeBytes: expected bytes per frame (width * height * (bitDepth/8))
    bool StartRecording(int width, int height, int bitDepth);

    // Stop recording. Drains remaining write buffer, closes the file, and
    // waits for it (tests, leaving the app). The app's STOP uses RequestStop.
    void StopRecording(bool normal = true);
    // 2026-11-24: stop taking frames and return; a drain still to do runs
    // on the writer's thread and ServiceStop() finishes it (see Flushing()).
    void RequestStop(bool normal = true);
    // 2026-11-22, 03:07 at the scope: a 1280x960 16-bit run at 114 fps
    // (280 MB/s) to a disk that could not keep up filled the 9.6 GB write
    // buffer, and StopRecording, on the window thread, waited for all of
    // it to drain. The window froze, the mount's watchdog stopped the
    // mount, and Windows closed the app as hung (AppHangB1). While the
    // writer drains, this is called every ~200 ms with the frames still
    // to write: the app keeps the mount's heartbeat and Windows' idea of a
    // live window going, and shows the progress.
    void SetDrainWaitHook(std::function<void(uint64_t pending)> h) { m_drainHook = std::move(h); }

    // 2026-11-24, at the scope: STOP with the write buffer nearly full froze
    // the app again, because the drain still ran on the window thread. Now
    // STOP returns at once when frames are still in RAM: no new frames are
    // taken, the writer keeps draining on its own thread, and the window
    // keeps running and shows FLUSHING. ServiceStop(), called every pass of
    // the main loop, finishes the file (closing it, the records, the
    // completion callback) on the window thread once the writer is done.
    // A new recording is refused until then. WaitForFlush() is the old
    // blocking wait, for leaving the app.
    bool     Flushing()      const { return m_stopPending.load(); }
    uint64_t FlushPending()  const { return m_stopPending.load() ? m_writeBuffer.Pending() : 0; }
    uint64_t FlushStartPending() const { return m_flushStartPending.load(); }
    double   FlushElapsedSec() const;
    bool     ServiceStop();          // true when it finished a stop just now
    void     WaitForFlush();

    // ── Frame submission ───────────────────────────────────────

    // Called from the render loop for each preview frame when recording.
    // sharpness: current FrameAnalyzer sharpnessPct (0-100), 0 = no analysis yet.
    // Path of the most recently FINISHED recording, empty before the
    // first one completes.
    const std::string& LastFilePath() const { return m_lastPath; }

    // Fired once a recording has fully closed, with the finished path and
    // whether it ended NORMALLY. 'Normal' means the user pressed stop or
    // the configured frame/time limit was reached; it is false for an
    // emergency stop or an ROI change. Anything expensive hung off the
    // end of a capture must only run on a normal finish.
    //
    // This exists because the limit path matters most: a planned capture
    // ends by hitting its frame count inside SubmitFrame, not by anyone
    // pressing a button, so a hook on the button alone would almost never
    // fire in real use.
    void SetOnComplete(std::function<void(const std::string&, bool)> cb) {
        m_onComplete = std::move(cb);
    }

    // ── Recording from the capture thread (Phase: decoupling) ──
    //
    // SubmitFrame() below is called from the render loop, which takes
    // ONE frame per pass via GetLatestFrame(). That made the recorded
    // frame rate a property of the UI: Window::Run() ends in Sleep(1),
    // which on a default-granularity Windows costs 16 ms, so the loop
    // tops out near 62 passes a second before any rendering work. Every
    // frame the camera produced in between was overwritten in the ring
    // and silently lost -- on a camera that does well over 100 fps at
    // this ROI, more than half of every capture.
    //
    // So the capture thread submits directly now, and these carry what
    // it needs from the render loop, which still owns the policy.
    //
    // The gate decision is published rather than recomputed: it keys off
    // a seeing score that only updates at about 2 Hz, so there is
    // nothing to gain by evaluating it per frame and a shared analysis
    // object to race if we tried.
    void SetGateOpen(bool open) { m_gateOpen.store(open, std::memory_order_relaxed); }

    // Where to measure sharpness, and the live gate's hint. The writer
    // thread scores each frame itself; this only tells it where to look.
    void SetFrameHints(uint32_t cropCX, uint32_t cropCY, float sharpnessHint) {
        m_hintCX.store(cropCX, std::memory_order_relaxed);
        m_hintCY.store(cropCY, std::memory_order_relaxed);
        m_hintSharp.store(sharpnessHint, std::memory_order_relaxed);
    }

    // Called ON THE CAPTURE THREAD, once per frame the camera delivers.
    // Never blocks and never stops the recording: StopRecording() joins
    // the writer thread, and a buffer sized to a whole run can take
    // seconds to drain. Stalling frame acquisition for that long would
    // overflow the camera's own buffer -- so hitting the limit only
    // raises a flag, and the render loop does the stopping.
    bool SubmitFromCaptureThread(const FrameSlot* slot);

    // Set when a frame or time limit was reached. The render loop polls
    // this and calls StopRecording() on its own thread.
    bool LimitReached() const { return m_limitReached.load(std::memory_order_relaxed); }
    // Phase 108: and it was the derotation window that did it.
    bool DerotationStopped() const { return m_derotationStopped.load(std::memory_order_relaxed); }

    // ── Phase 135.1: the disk stopped the run ─────────────────
    // A failed write used to end the writer thread and leave the run
    // "recording" into a RAM buffer nobody drained: the panel showed a
    // live capture and every later frame was lost. Now the writer
    // raises this, the capture thread stops submitting, and the render
    // loop stops the run through the same path as a limit, and says why.
    // DiskFull: free space fell below DiskFloorBytes; the writer keeps
    // draining, so every captured frame reaches the file. WriteFailed:
    // a write itself failed; frames still in RAM are lost.
    // Phase 210.0: CacheFull, the write buffer reached the safety stop
    // (CacheGuard.h). Like DiskFull, nothing more is taken and the writer
    // drains every frame already in RAM, so nothing captured is lost.
    enum class DiskStop { None = 0, DiskFull = 1, WriteFailed = 2, CacheFull = 3 };
    DiskStop DiskStopped() const { return (DiskStop)m_diskStop.load(std::memory_order_acquire); }
    static const char* DiskStopReason(DiskStop d) {
        return d == DiskStop::WriteFailed ? "disk write failed"
             : d == DiskStop::DiskFull    ? "disk nearly full"
             : d == DiskStop::CacheFull   ? "recording cache full" : "";
    }
    // Phase 210.0: the safety stop in effect, percent (0 off). Taken from
    // the config at StartRecording; SetCacheStopPct changes it during a
    // run too (Settings), read on the capture thread without a lock.
    int  CacheStopPct() const { return m_cacheStopPct.load(std::memory_order_relaxed); }
    void SetCacheStopPct(int pct) {
        m_config.cacheStopPct = pct;   // not read by the capture thread
        m_cacheStopPct.store(pct, std::memory_order_relaxed);
    }
    // The fill when the guard tripped, percent (0 when it did not).
    int  CacheStopFillPct() const { return m_cacheStopFill.load(std::memory_order_relaxed); }
    // Tests: a writer to use instead of SER/FITS, and the free-space probe
    // (bytes free on the volume holding the path). Null restores the real one.
    void SetWriterOverride(ICaptureWriter* w) { m_writerOverride = w; }
    void SetFreeSpaceProbe(std::function<uint64_t(const std::string&)> f) { m_freeSpace = std::move(f); }

    // ── Phase 157.0d: a slow disk, on purpose ─────────────────
    // While in effect, the writer waits msPerFrame before each frame it
    // writes, as a disk that has slowed down would make it. Seconds are
    // from the start of each run; durationSec < 0 lasts the whole run.
    // Set by AppCore::ApplyEmuFaults (RADUK_EMU_FAULT=disk-slow@T+D) in
    // the emulator build, and by tests; never in the hardware build.
    void SetSlowWrite(double startSec, double durationSec, int msPerFrame) {
        m_slowStartSec = startSec; m_slowDurSec = durationSec;
        m_slowMs.store(msPerFrame > 0 ? msPerFrame : 0, std::memory_order_relaxed);
    }
    void ClearSlowWrite() { m_slowMs.store(0, std::memory_order_relaxed); }

    bool SubmitFrame(const FrameSlot* slot, float sharpness = 0.0f,
                     uint32_t cropCX = 0, uint32_t cropCY = 0);

    // ── Pause / Resume (Phase 41) ─────────────────────────────
    // Pause skips incoming frames without closing the SER file.
    // The writer thread keeps draining the buffer during pause.
    void Pause()   { m_paused.store(true);  raduk::core::CoreLog("[CaptureManager] PAUSED\n"); }
    void Resume()  { m_paused.store(false); raduk::core::CoreLog("[CaptureManager] RESUMED\n"); }
    void TogglePause() { m_paused.load() ? Resume() : Pause(); }
    bool IsPaused() const { return m_paused.load(); }

    // Phase 185.1b: a Detail meter reading taken while this run records
    // (main.cpp passes PreviewRenderer's DetailRunStack readings on). The
    // run keeps its best, which the stop writes into the observation
    // record and the FITS header. Any thread: a frame or time limit stops
    // the run on the capture thread. Ignored when nothing is recording.
    void NoteDetail(const DetailResult& r) {
        std::lock_guard<std::mutex> lk(m_detailMu);
        if (m_status.recording.load()) m_detailBest.Offer(r);
    }
    DetailRunBest RunDetail() const {
        std::lock_guard<std::mutex> lk(m_detailMu);
        return m_detailBest;
    }

    // Phase 204.3: an aircraft near where the scope points while this run
    // records (main.cpp, about once a second, net/FlightWatch.h). The run
    // keeps each one's closest approach and its time in the field; the stop
    // writes them into the observation record and telemetry.db's run_tag.
    // Any thread. Ignored when nothing is recording.
    void NoteAircraft(const AircraftSighting& s) {
        if (!m_status.recording.load()) return;
        const long long frames = (long long)m_status.framesRecorded.load();
        const double secs = ElapsedSec();
        const double fps = secs > 0.5 && frames > 0 ? (double)frames / secs : 0.0;
        std::lock_guard<std::mutex> lk(m_aircraftMu);
        m_aircraftRun.Note(s, frames, fps);
    }

    // ── Status ─────────────────────────────────────────────────

    bool IsRecording()      const { return m_status.recording.load(); }
    uint32_t FramesRecorded() const { return m_status.framesRecorded.load(); }
    uint32_t FramesDropped()  const { return m_status.framesDropped.load(); }
    // How long the current run has been going, in seconds.
    //
    // Phase 105. This used to return m_status.elapsedSec, a field that
    // something else had to remember to keep current -- and only one
    // path did. In SubmitFromCaptureThread the store sat INSIDE
    // `if (m_config.limitType == LimitType::Time)`, so a frame-limited
    // or unlimited run never updated it and the panel's timer sat at
    // 00:00 for the whole capture.
    //
    // Phase 48 hit the same field from the other side: the observation
    // record said a three and a half minute capture took 0.00 s. It
    // worked around it by measuring from m_startTime by hand and left
    // the field broken, so the bug stayed live for the display.
    //
    // Derived now, not remembered. A clock that is computed cannot go
    // stale, and it keeps running when no frames are arriving -- while
    // paused, or with the gate shut -- which a frame-driven counter
    // could not. After the run it returns the final figure
    // StopRecording stored, so the panel can say how long it ran.
    double   ElapsedSec() const {
        if (!m_status.recording.load()) return m_status.elapsedSec.load();
        const int64_t startNs = m_startNs.load(std::memory_order_relaxed);
        if (startNs == 0) return 0.0;
        const int64_t nowNs = std::chrono::duration_cast<std::chrono::nanoseconds>(
            std::chrono::steady_clock::now().time_since_epoch()).count();
        const int64_t d = nowNs - startNs;
        return d > 0 ? (double)d * 1e-9 : 0.0;
    }
    uint64_t BytesWritten()   const { return m_status.bytesWritten.load(); }

    // Every diagnostic in here was a printf, and this is a GUI build
    // where that reaches nothing. The writer thread can stop on a disk
    // error, the buffer can fail to allocate and frames can be dropped,
    // and all three announced themselves into a void. A capture that
    // silently produces a 0-byte file is exactly the case where these
    // lines are the whole answer.
    void SetLogCallback(std::function<void(const std::string&)> cb) {
        m_logFn = std::move(cb);
    }
    uint64_t BufferPending()  const { return m_writeBuffer.Pending(); }
    // The write buffer's size in bytes (slots x slot size), once allocated.
    double   BufferBytes()    const { return (double)m_writeBuffer.NumSlots() * (double)m_writeBuffer.SlotCapacity(); }
    // 2026-11-22 (core/DiskBudget.h): what the output disk showed it can
    // write on the last run, MB/s, from the writer's busy time; 0 when too
    // little was written to tell. Called with it after each run's writer
    // has finished, on the thread that stopped the run.
    void SetWriteSpeedReport(std::function<void(const std::string& path, double mbs)> f) { m_speedReport = std::move(f); }
    uint64_t BufferTotal()    const { return (uint64_t)m_writeBuffer.NumSlots(); }

    uint32_t LimitFrames()    const { return m_config.limitFrames; }
    LimitType GetLimitType()  const { return m_config.limitType; }
    double    LimitTimeSec()  const { return m_config.limitTimeSec; }

    std::string CurrentFile();

private:
    // ── Writer thread ──────────────────────────────────────────
    // Drains write buffer to disk as fast as the disk allows.
    // Completely independent of the capture thread.

    void WriterLoop();

    // ── File naming ────────────────────────────────────────────

    std::string BuildFilePath(const std::string& prefix, int width, int height, int bitDepth);

    std::string     m_lastPath;      // most recently finished recording
    std::function<void(ObservationRecord&)> m_obsSource;
    std::function<int()> m_sdkDropSource;          // phase 146.0
    DropLedger           m_ledger;                 // writer thread, then the stop after join
    std::atomic<uint64_t> m_skippedByChoice{0};    // gate shut or paused, this run
    DropReport           m_lastDrops;
    std::function<std::string(const std::string&)> m_prefixSource;
    ObservationRecord m_obs;         // this run's record, filled at start
    mutable std::mutex m_detailMu;   // phase 185.1b: guards m_detailBest only
    DetailRunBest   m_detailBest;    // this run's best Detail meter reading
    mutable std::mutex m_aircraftMu; // phase 204.3: guards m_aircraftRun only
    AircraftRunTally   m_aircraftRun;
    mutable std::mutex m_seeingMu;   // phase 188.1b: guards m_seeingRun only
    SeeingRun       m_seeingRun;     // this run's seeing figures
    std::string     m_lastObsPath;
    // True when the record reached the disk. `fileComplete`: the writer
    // closed the file whole (roadmap item 1; the record says so).
    bool WriteObservationRecord(bool fileComplete);
    // Phase 192.1: the convention's name and <base>_winjupos.txt for a
    // finished Light. Runs where phase 108's rename did, before the
    // observation record, which names the file.
    void PackageForMeasurers();
    std::function<void(const std::string&, bool)> m_onComplete;
    CaptureConfig   m_config;
    WriteBuffer     m_writeBuffer;
    // Named m_logFn, not m_log: m_log is already the SessionLog pointer
    // below, which writes the session summary file. Different jobs.
    std::function<void(const std::string&)> m_logFn;
    void Say(const std::string& s) const { if (m_logFn) m_logFn("[CAPTURE] " + s); }
    SERWriter       m_ser;
    FITSWriter      m_fits;
    AVIWriter       m_avi;     // phase 147
    ICaptureWriter* m_writer = &m_ser;
    SessionLog*     m_log = nullptr;
    CaptureStatus   m_status;
    mutable std::mutex m_mutex;

    std::thread     m_writerThread;
    std::atomic<bool> m_writerRunning{false};
    std::atomic<bool> m_writerDone{true};      // set by WriterLoop as it returns
    std::function<void(uint64_t)> m_drainHook;
    // 2026-11-24: a stop whose drain is still running (see Flushing()).
    std::atomic<bool> m_stopPending{false};
    bool              m_stopNormal = true;
    std::atomic<uint64_t> m_flushStartPending{0};
    std::chrono::steady_clock::time_point m_flushT0{};
    void FinishStop(bool normal, uint64_t pending0, double drainSecs);
    WriteSpeedMeter m_speed;   // written by the writer thread, read after it is joined
    std::function<void(const std::string&, double)> m_speedReport;
    // Push failures repeat every frame; report the reason once.
    std::atomic<bool> m_pushFailureReported{false};
    std::atomic<bool> m_paused{false};         // Phase 41: pause without closing SER

    void      ReportPushFailure(size_t frameBytes);

    // Frames handed to the write buffer, which is what a frame LIMIT
    // actually means. Deliberately not m_status.framesRecorded: that is
    // incremented by the WRITER thread once a frame reaches the disk,
    // so checking a limit against it asks "how many have landed" when
    // the question is "how many have I taken".
    //
    // The difference did not show while the render loop did the
    // submitting, because at ~60 submissions a second the writer kept
    // pace and the two counts stayed within a frame or two. Submitting
    // from the capture thread runs far ahead of the disk by design --
    // that is the entire point of the buffer -- and a 5-frame limit
    // then recorded 40 frames before the writer caught up enough to
    // trip it.
    std::atomic<uint32_t> m_framesSubmitted{0};

    double    m_lastKnownFps = 0.0;
    std::atomic<bool>     m_gateOpen{true};
    std::atomic<bool>     m_limitReached{false};
    std::atomic<bool>     m_derotationStopped{false};
    std::atomic<int>      m_diskStop{0};          // DiskStop, phase 135.1
    std::atomic<int>      m_cacheStopPct{kCacheStopDefaultPct};   // phase 210.0
    std::atomic<int>      m_cacheStopFill{0};
    std::atomic<uint64_t> m_cacheStopPending{0};
    std::atomic<bool>     m_cacheStopSaid{false};   // the writer logged it
    // Phase 210.0, on the thread that pushed: raise CacheFull when the
    // buffer is at the safety stop. Never blocks.
    void CheckCacheStop();
    ICaptureWriter*       m_writerOverride = nullptr;
    std::function<uint64_t(const std::string&)> m_freeSpace;
    std::atomic<int> m_slowMs{0};                 // phase 157.0d
    double    m_slowStartSec = 0.0, m_slowDurSec = -1.0;
    uint64_t  FreeBytesAt(const std::string& path) const;
    std::atomic<uint32_t> m_hintCX{0}, m_hintCY{0};
    std::atomic<float>    m_hintSharp{0.0f};
    int       m_frameWidth  = 0;
    int       m_frameHeight = 0;
    int       m_bitDepth    = 8;
    std::chrono::steady_clock::time_point m_startTime;

    // Phase 105. The same instant as m_startTime, as a plain integer
    // of nanoseconds, so ElapsedSec() can read it from the UI thread
    // without racing the capture thread that sets it. A
    // steady_clock::time_point is not atomic and this is read on every
    // status tick while the capture thread is running.
    std::atomic<int64_t>  m_startNs{0};
};

} // namespace raduk::core
