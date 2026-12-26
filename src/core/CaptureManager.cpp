// ============================================================
// CaptureManager.cpp — Recording orchestration
// Out-of-line definitions for CaptureManager.h.
// ============================================================

#include <chrono>
#include <thread>
#include "CaptureManager.h"
#include "ThreadName.h"
#include <cstdio>
#include "DerotationLimit.h"
#include "DiskGuard.h"
#include "TelemetryRecords.h"   // phase 196.0
#include "SerRecord.h"          // phase 203 A.1
#include "PixelSamples.h"       // phase 196.2
#include "../sky/JupiterEvents.h"   // phase 143: central meridians

#include <cmath>
#include "CoreLog.h"

namespace raduk::core {

bool CaptureManager::StartRecording(int width, int height, int bitDepth) {
    if (m_status.recording.load()) {
        Say("Already recording");
        return false;
    }
    // 2026-11-24: the last recording is still going from RAM to disk.
    if (m_stopPending.load()) {
        Say("Still writing the last recording from RAM: wait for FLUSHING to end");
        return false;
    }

    // Phase 147: a format that cannot hold this depth says so now, before
    // any buffer or file, whatever route asked for the run.
    {
        const std::string no = CaptureFormatRefusal(m_config.format, bitDepth);
        if (!no.empty()) {
            Say(no);
            std::lock_guard<std::mutex> lk(m_mutex);
            m_status.lastError = no;
            if (m_log) m_log->Capture("ERROR: %s", no.c_str());
            return false;
        }
    }

    // Ensure output directory exists
    CreateDirectoryA(m_config.outputDir.c_str(), nullptr);

    // Name the run for what the telescope is on (see SetPrefixSource).
    // The configured prefix is not changed, so the panel keeps showing
    // the operator's own setting.
    std::string prefix = m_config.filePrefix;
    if (m_prefixSource) {
        const std::string named = m_prefixSource(prefix);
        if (!named.empty()) prefix = named;
    }

    // Build output filename
    std::string path = BuildFilePath(prefix, width, height, bitDepth);

    // Allocate write buffer (RAM ring).
    // Phase 59 (review C3): reallocate when the per-slot CAPACITY no
    // longer fits the frame, not just when the slot count changed —
    // recording a larger ROI into small slots made every Push fail,
    // yielding a zero-frame SER with console spam only. And a failed
    // Allocate (512 full-frame slots ≈ 4.2GB) must abort the start,
    // not silently "record" nothing.
    size_t frameBytes = (size_t)width * height * (bitDepth == 16 ? 2 : 1);
    {
        char b[160];
        snprintf(b, sizeof(b),
                 "Write buffer sized for %dx%d %d-bit = %zu bytes/slot",
                 width, height, bitDepth, frameBytes);
        Say(b);
    }
    // Size the buffer to the RUN, not to a constant. A planetary
    // capture is bounded -- 3000 frames is 3.7 GB at 1280x960 RAW8 --
    // and this machine has the memory to hold one outright, which takes
    // the disk off the critical path entirely rather than merely
    // cushioning it. See PlanWriteBufferSlots().
    MEMORYSTATUSEX mem{};
    mem.dwLength = sizeof(mem);
    GlobalMemoryStatusEx(&mem);

    const double planFps = (m_lastKnownFps > 1.0) ? m_lastKnownFps : 60.0;
    const int planned = PlanWriteBufferSlots(
        m_config.limitType == LimitType::Frames ? m_config.limitFrames : 0,
        m_config.limitType == LimitType::Time   ? m_config.limitTimeSec : 0.0,
        planFps, frameBytes, mem.ullAvailPhys);
    const int slots = (m_config.writeBufferCap > 0 && planned > m_config.writeBufferCap)
                    ? m_config.writeBufferCap : planned;   // phase 157.0d

    {
        char b[220];
        snprintf(b, sizeof(b),
                 "Write buffer %d slots = %.0f MB, absorbs %.1f s of total "
                 "disk stall at %.0f fps",
                 slots, slots * (double)frameBytes / 1048576.0,
                 slots / planFps, planFps);
        Say(b);
    }

    // Debt C8: keep a buffer that is already big enough. The plan moves
    // with free RAM, so it differed by a few slots almost every run, and
    // each difference meant freeing and re-touching gigabytes on the UI
    // thread. A bigger buffer costs nothing more -- it is already
    // committed -- unless a cap now forbids its size.
    const bool reuse = m_writeBuffer.IsAllocated() &&
                       m_writeBuffer.NumSlots() >= slots &&
                       m_writeBuffer.SlotCapacity() >= frameBytes &&
                       (m_config.writeBufferCap <= 0 ||
                        m_writeBuffer.NumSlots() <= m_config.writeBufferCap);
    if (!reuse) {
        if (!m_writeBuffer.Allocate(slots, frameBytes)) {
            raduk::core::CoreLog("[CaptureManager] Write buffer allocation FAILED "
                   "(%d x %zu bytes) — recording not started\n",
                   slots, frameBytes);
            std::lock_guard<std::mutex> lk(m_mutex);
            m_status.lastError = "Write buffer allocation failed (RAM)";
            if (m_log) m_log->Capture("ERROR: write buffer allocation failed");
            return false;
        }
    }

    // Phase 48: the observation record, snapshotted at the start --
    // where the mount was pointing when the run began is the framing
    // worth returning to, not wherever it had drifted to by the end.
    // Ahead of the file, because it says whether the frames are Bayer
    // and the file has to be told that as it opens.
    m_obs = ObservationRecord{};
    {
        const size_t slash = path.find_last_of("\\/");
        m_obs.file = (slash == std::string::npos) ? path : path.substr(slash + 1);
    }
    m_obs.frameType = m_config.frameType;
    m_obs.startUnix = (int64_t)time(nullptr);
    m_obs.width     = width;
    m_obs.height    = height;
    m_obs.bitDepth  = bitDepth;
    m_obs.colour    = "RGGB";   // the source corrects it from the camera
    if (m_obsSource) m_obsSource(m_obs);
    { std::lock_guard<std::mutex> lk(m_detailMu); m_detailBest.Begin(); }   // phase 185.1b
    { std::lock_guard<std::mutex> lk(m_seeingMu); m_seeingRun.Begin(); }   // phase 188.1b
    { std::lock_guard<std::mutex> lk(m_aircraftMu); m_aircraftRun.Begin(); }   // phase 204.3

    m_writer = m_writerOverride ? m_writerOverride
             : (m_config.format == CaptureFormat::FITS) ? static_cast<ICaptureWriter*>(&m_fits)
             : (m_config.format == CaptureFormat::AVI)  ? static_cast<ICaptureWriter*>(&m_avi)
             : &m_ser;
    // Roadmap item 1: the writer's journal stays after Close until this
    // run's records are written too (FinishStop removes it).
    m_writer->KeepJournalAfterClose(true);
    if (!m_writer->Open(path, width, height, bitDepth, m_obs.colour != "MONO")) {
        { char b[512]; snprintf(b, sizeof(b), "Failed to open capture file: %s", path.c_str()); Say(b); }
        return false;
    }
    // Roadmap item 1: the record as it stands at the start, beside the
    // journal, so a run the app never finishes still has one at the next
    // launch (CaptureRecovery.h).
    m_obs.ended = "recording";
    if (!AtomicWriteText(journal::RecordPathFor(path), SerializeObservation(m_obs)))
        Say("Could not keep this run's opening record: a crash would leave it without one");
    m_obs.ended.clear();

    // Phase 146.0: this run's ledger, charged only its own SDK drops.
    m_ledger.Begin(m_sdkDropSource ? m_sdkDropSource() : 0);
    m_skippedByChoice.store(0);

    // Reset stats
    m_status.framesRecorded.store(0);
    m_speed.Reset();
    m_status.framesDropped.store(0);
    m_status.bytesWritten.store(0);
    m_paused.store(false);  // always start unpaused
    m_status.elapsedSec.store(0.0);
    m_frameWidth  = width;
    m_frameHeight = height;
    m_bitDepth    = bitDepth;
    m_startTime   = std::chrono::steady_clock::now();
    m_startNs.store(std::chrono::duration_cast<std::chrono::nanoseconds>(
        m_startTime.time_since_epoch()).count(), std::memory_order_relaxed);

    {
        std::lock_guard<std::mutex> lk(m_mutex);
        m_status.currentFile = path;
        m_status.lastError.clear();
    }

    m_pushFailureReported.store(false);
    m_framesSubmitted.store(0);
    m_limitReached.store(false);
    m_derotationStopped.store(false);
    m_diskStop.store(0);
    // Phase 210.0: this run's safety stop, and nothing left of the last one.
    m_cacheStopPct.store(m_config.cacheStopPct, std::memory_order_relaxed);
    m_cacheStopFill.store(0, std::memory_order_relaxed);
    m_cacheStopPending.store(0, std::memory_order_relaxed);
    m_cacheStopSaid.store(false, std::memory_order_relaxed);
    m_writeBuffer.Discard();   // nothing from an earlier run, ever

    // Start writer thread
    m_writerRunning.store(true);
    m_writerDone.store(false);
    m_writerThread = std::thread([this]() { WriterLoop(); m_writerDone.store(true); });

    m_status.recording.store(true);

    { char b[512]; snprintf(b, sizeof(b), "Recording started: %s", path.c_str()); Say(b); }
    if (m_log) m_log->Capture("Recording started: %s  %dx%d  %d-bit",
                               path.c_str(), width, height, bitDepth);
    return true;
}

void CaptureManager::StopRecording(bool normal) {
    RequestStop(normal);
    WaitForFlush();
}

void CaptureManager::RequestStop(bool normal) {
    if (!m_status.recording.load()) return;

    m_status.recording.store(false);

    // Phase 48: the run ends HERE, not when the drain below finishes --
    // a buffer sized to the whole run can take minutes to reach disk.
    // Measured directly because elapsedSec is only kept up to date for
    // time-limited runs; a frame-limited run left it at 0, and the
    // first record written in the app said a 3.5 minute capture took
    // 0.00 s.
    m_obs.endUnix     = (int64_t)time(nullptr);
    m_obs.durationSec = std::chrono::duration<double>(
        std::chrono::steady_clock::now() - m_startTime).count();

    // Phase 105: and keep it, so ElapsedSec() can report the finished
    // run. It derives the live value from m_startNs while recording
    // and falls back to this once recording stops, which is what lets
    // the panel say how long the capture ran after it has ended.
    //
    // Note this is stored AFTER m_status.recording went false just
    // above, which is the order the reader needs: a reader that sees
    // recording false must not then read a stale elapsed.
    m_status.elapsedSec.store(m_obs.durationSec);

    // Signal writer thread to finish draining and exit
    m_writerRunning.store(false);
    const uint64_t pending0 = m_writeBuffer.Pending();
    if (m_writerThread.joinable() && !m_writerDone.load() && pending0 > 0) {
        // 2026-11-24: frames still in RAM. The window thread does not wait
        // for them: ServiceStop() finishes once the writer has drained.
        char b[200];
        snprintf(b, sizeof(b), "Flushing the recording: %llu frames still to write from RAM; "
                 "the app stays live meanwhile", (unsigned long long)pending0);
        Say(b);
        m_stopNormal = normal;
        m_flushStartPending.store(pending0);
        m_flushT0 = std::chrono::steady_clock::now();
        m_stopPending.store(true);
        return;
    }
    // Nothing waiting: the writer ends within a frame's write.
    const auto t0 = std::chrono::steady_clock::now();
    while (m_writerThread.joinable() && !m_writerDone.load())
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    FinishStop(normal, pending0, std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
}

double CaptureManager::FlushElapsedSec() const {
    if (!m_stopPending.load()) return 0.0;
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - m_flushT0).count();
}

bool CaptureManager::ServiceStop() {
    if (!m_stopPending.load()) return false;
    if (m_drainHook) m_drainHook(m_writeBuffer.Pending());
    if (!m_writerDone.load()) return false;
    const double secs = FlushElapsedSec();
    m_stopPending.store(false);
    FinishStop(m_stopNormal, m_flushStartPending.load(), secs);
    m_flushStartPending.store(0);
    return true;
}

void CaptureManager::WaitForFlush() {
    while (m_stopPending.load()) {
        if (!ServiceStop()) std::this_thread::sleep_for(std::chrono::milliseconds(200));
    }
}

void CaptureManager::FinishStop(bool normal, uint64_t pending0, double drainSecs) {
    if (m_writerThread.joinable()) {
        m_writerThread.join();
        if (pending0 > 0 || drainSecs > 1.0) {
            char b[160];
            snprintf(b, sizeof(b), "Finished writing: %llu frames were waiting, took %.1f s",
                     (unsigned long long)pending0, drainSecs);
            Say(b);
        }
        if (m_drainHook) m_drainHook(0);
        const double mbs = m_speed.MBs();
        if (mbs > 0.0) {
            char b[160];
            snprintf(b, sizeof(b), "This disk wrote %.0f MB/s on this run (%.1f GB, busy time)",
                     mbs, m_speed.Bytes() / 1.0e9);
            Say(b);
            if (m_speedReport) m_speedReport(m_writer->Path(), mbs);
        }
    }

    // Phase 135.1: a failed write left frames in RAM that will never
    // reach this file. Counted as dropped, said, and discarded.
    if (DiskStopped() == DiskStop::WriteFailed) {
        const uint64_t lost = m_writeBuffer.Pending();
        m_status.framesDropped.fetch_add((uint32_t)lost);
        m_writeBuffer.Discard();
        char b[160];
        snprintf(b, sizeof(b), "Disk write failed: %llu captured frames could not be written",
                 (unsigned long long)lost);
        Say(b);
        std::lock_guard<std::mutex> lk(m_mutex);
        m_status.lastError = b;
    } else if (DiskStopped() == DiskStop::DiskFull) {
        std::lock_guard<std::mutex> lk(m_mutex);
        m_status.lastError = "Stopped: the disk is nearly full";
    } else if (DiskStopped() == DiskStop::CacheFull) {
        // Phase 210.0: the writer drained every frame the buffer held.
        char b[200];
        snprintf(b, sizeof(b), "Stopped at the %d%% recording cache safety stop: all %u frames "
                 "taken were written", m_cacheStopPct.load(), m_status.framesRecorded.load());
        Say(b);
        if (m_log) m_log->Capture("%s", b);
        std::lock_guard<std::mutex> lk(m_mutex);
        m_status.lastError = b;
    }

    // Phase 146.0: every frame this run did not keep, accounted. The
    // writer thread has been joined, so the ledger is ours alone now.
    {
        const DropReport dr = m_ledger.Finish(m_sdkDropSource ? m_sdkDropSource() : 0,
                                              m_status.framesDropped.load(),
                                              m_skippedByChoice.load(),
                                              m_obs.exposureMs > 0 ? m_obs.exposureMs : 0.0);
        m_obs.droppedSdk      = (int)dr.droppedSdk;
        m_obs.skippedByChoice = (int)dr.skippedByChoice;
        if (dr.haveTiming) {
            m_obs.timestampGaps     = (int)dr.gaps;
            m_obs.framesUnexplained = (int)dr.unexplained;
            m_obs.medianIntervalMs  = dr.medianIntervalMs;
            m_obs.effectiveFps      = dr.effectiveFps;
            m_obs.rateLimit         = dr.exposureLimited ? "exposure" : "transfer";
        }
        Say("Frames: " + DropLine(dr, m_obs.camera));
        if (m_log) m_log->Capture("Frames: %s", DropLine(dr, m_obs.camera).c_str());
        std::lock_guard<std::mutex> lk(m_mutex);
        m_lastDrops = dr;
    }

    // Remember the finished file before closing, so the caller can
    // hand it straight to AutoStakkert without reconstructing a path.
    m_lastPath = m_writer->Path();

    // The run's sky figures, read before Close() resets them.
    {
        const SkySummary sky = m_writer->SkyConditionsSummary();
        if (sky.valid) {
            m_obs.altStartDeg = sky.altStart;  m_obs.altEndDeg = sky.altEnd;
            m_obs.altMinDeg   = sky.altMin;    m_obs.altMaxDeg = sky.altMax;
            m_obs.azEndDeg    = sky.azEnd;
            m_obs.airmassMean = sky.airmassMean;
            m_obs.airmassMax  = sky.airmassMax;
        }
    }

    // Phase 143: Jupiter's central meridians at the middle of the run,
    // for whoever measures the images (WinJUPOS, PVOL, the BAA and ALPO).
    {
        auto has = [](const std::string& s) {
            std::string l = s; for (auto& c : l) c = (char)tolower((unsigned char)c);
            return l.find("jupiter") != std::string::npos;
        };
        if ((has(m_obs.target) || has(m_obs.profile)) && m_obs.startUnix > 0) {
            const double midUnix = m_obs.startUnix + (std::isnan(m_obs.durationSec) ? 0.0 : m_obs.durationSec / 2.0);
            const auto cm = raduk::sky::jupiter::CentralMeridians(midUnix / 86400.0 + 2440587.5);
            m_obs.cmSysIDeg = cm.sysI; m_obs.cmSysIIDeg = cm.sysII; m_obs.cmSysIIIDeg = cm.sysIII;
        }
    }

    // Phase 185.1b: the run's best detail, ahead of the FITS header (built
    // at Close from this record) and the observation record.
    {
        const DetailRunBest d = RunDetail();
        if (d.Has()) {
            m_obs.detailArcsec = d.finestArcsec;
            if (d.fraction > 0.0) m_obs.detailFraction = d.fraction;
        }
    }

    // Phase 204.3: the aircraft that came near where the scope pointed.
    {
        std::lock_guard<std::mutex> lk(m_aircraftMu);
        m_obs.aircraft = m_aircraftRun.Text();
        if (m_aircraftRun.Any() && m_logFn)
            m_logFn(std::string("[FLIGHTS] this run: ") +
                    (m_aircraftRun.Crossed() ? "an aircraft crossed the field: " : "aircraft near the field: ") +
                    m_obs.aircraft);
    }

    // Phase 188.1b: the run's seeing, the median of the figures worked
    // out while it recorded, into the record and one line in the log.
    {
        const SeeingRun sr = RunSeeing();
        if (sr.Has()) {
            m_obs.seeingArcsec  = sr.MedianArcsec();
            m_obs.seeingFigures = sr.Figures();
            m_obs.seeingMode    = sr.Mode();
            m_obs.seeingRough   = sr.Rough() ? 1 : 0;
            if (sr.ShakeFigures() > 0) m_obs.seeingShakeHz = sr.ShakeHz();
        }
        if (m_logFn) m_logFn("[SEEING] " + sr.LogLine());
    }

    // Close the writer (finalizes the file, writes the quality sidecar).
    // Roadmap item 1: a close that did not reach the disk is said, and
    // the journal is kept so the next launch finishes the file.
    m_writer->NoteObservation(m_obs);
    const bool fileComplete = m_writer->Close();
    if (!fileComplete && !m_lastPath.empty()) {
        const std::string msg = "Could not finish writing " + m_lastPath +
                                ": the frames are kept, and the next launch completes the file from its journal";
        Say(msg);
        if (m_log) m_log->Capture("ERROR: %s", msg.c_str());
        std::lock_guard<std::mutex> lk(m_mutex);
        m_status.lastError = msg;
    }

    // Phase 135.4: a run that recorded nothing (a closed gate, an abort
    // before the first frame) leaves no file behind: no header-only SER
    // or FITS, no sidecar, no WinJUPOS name, no observation record, no
    // DeTeCt or submission line pointing at it. Those files looked like
    // runs in the morning and in AutoStakkert's file list.
    if (m_status.framesRecorded.load() == 0 && !m_lastPath.empty()) {
        const std::string gone = m_lastPath;
        std::string qual = gone;
        const size_t dot = qual.rfind('.');   // CaptureWriter names it this way
        if (dot != std::string::npos) qual.resize(dot);
        qual += "_quality.txt";
        const bool removed = std::remove(gone.c_str()) == 0;
        std::remove(qual.c_str());   // usually absent: no frames, no scores
        journal::Remove(gone);       // roadmap item 1: nothing to rebuild
        Say(std::string(removed ? "No frames recorded - removed the empty file " : "No frames recorded - could not remove ") + gone);
        m_lastPath.clear();
        {
            std::lock_guard<std::mutex> lk(m_mutex);
            m_status.currentFile.clear();
        }
        raduk::core::CoreLog("[CaptureManager] Recording stopped: 0 frames, nothing kept\n");
        if (m_log) m_log->Capture("Recording stopped: 0 frames, nothing kept");
        if (m_onComplete) m_onComplete(std::string(), normal);
        return;
    }

    // Phase 108: here, because the middle of the run is known only now,
    // and ahead of the observation record, which names the file.
    // Phase 192.1: a naming convention, when one is set, takes the place
    // of phase 108's stamp-in-front rename.
    if (m_config.nameConvention != NameConvention::Off && m_config.frameType == "Light") {
        PackageForMeasurers();
    } else if (m_config.winJuposNames && m_config.frameType == "Light") {
        const int64_t mid = m_obs.startUnix +
                            (int64_t)std::llround(m_obs.durationSec / 2.0);
        const std::string renamed = RenameForWinJupos(m_lastPath, mid);
        if (renamed == m_lastPath) {
            Say("Could not rename for WinJUPOS, keeping: " + m_lastPath);
        } else {
            journal::Rename(m_lastPath, renamed);   // roadmap item 1: it follows the file
            m_lastPath = renamed;
            const size_t slash = renamed.find_last_of("\\/");
            m_obs.file = (slash == std::string::npos)
                       ? renamed : renamed.substr(slash + 1);
            {
                std::lock_guard<std::mutex> lk(m_mutex);
                m_status.currentFile = renamed;
            }
            Say("Renamed for WinJUPOS: " + renamed);
        }
    }

    // Phase 142: Jupiter runs go on the night's DeTeCt list.
    std::string detectList;
    if (IsJupiterRun(m_obs) && !m_lastPath.empty() && m_status.framesRecorded.load() > 0) {
        m_obs.detect = "queued";
        const time_t st = (time_t)m_obs.startUnix;
        struct tm lt {}; localtime_s(&lt, &st);
        char name[64];
        snprintf(name, sizeof(name), "\\detect_jupiter_%04d%02d%02d.txt", lt.tm_year + 1900, lt.tm_mon + 1, lt.tm_mday);
        detectList = m_config.outputDir + name;
    }

    const bool recordWritten = WriteObservationRecord(fileComplete);

    if (!detectList.empty()) {
        FILE* f = nullptr;
        const bool fresh = (fopen_s(&f, detectList.c_str(), "rb") != 0 || !f);
        if (f) fclose(f);
        if (fopen_s(&f, detectList.c_str(), "ab") == 0 && f) {
            if (fresh) fputs(DetectListHeader().c_str(), f);
            fputs(DetectListLine(m_obs, m_lastPath).c_str(), f);
            fclose(f);
            std::string all;
            if (fopen_s(&f, detectList.c_str(), "rb") == 0 && f) {
                char buf[4096]; size_t n;
                while ((n = fread(buf, 1, sizeof(buf), f)) > 0) all.append(buf, n);
                fclose(f);
            }
            char b[200];
            snprintf(b, sizeof(b), "On tonight's DeTeCt list (%.1f min of Jupiter so far): %s",
                     DetectListMinutes(all), detectList.c_str());
            Say(b);
        }
    }

    // Phase 143.1: one line on the night's submission sheet.
    if (m_config.frameType == "Light" && !m_lastPath.empty()) {
        m_obs.frames = (int)m_status.framesRecorded.load();
        const time_t st = (time_t)m_obs.startUnix;
        struct tm lt {}; localtime_s(&lt, &st);
        char name[64];
        snprintf(name, sizeof(name), "\\submission_%04d%02d%02d.txt", lt.tm_year + 1900, lt.tm_mon + 1, lt.tm_mday);
        const std::string sheet = m_config.outputDir + name;
        FILE* f = nullptr;
        const bool fresh = (fopen_s(&f, sheet.c_str(), "rb") != 0 || !f);
        if (f) fclose(f);
        if (fopen_s(&f, sheet.c_str(), "ab") == 0 && f) {
            if (fresh) fputs(SubmissionSheetHeader().c_str(), f);
            fputs(SubmissionSheetLine(m_obs, CaptureTelescope().c_str(), CaptureInstrument().c_str()).c_str(), f);
            fclose(f);
        }
    }

    // Roadmap item 1: the file and its record are both on disk, so the
    // journal has nothing left to rebuild. Any failure above keeps it.
    // This is the end of the run's own writing. The SER record (phase 203
    // A.1) posts beside FrameFile in WriteObservationRecord; a run rebuilt
    // at launch posts the same rows from main.cpp ([RECOVER]).
    if (fileComplete && recordWritten) journal::Remove(m_lastPath);

    uint32_t frames = m_status.framesRecorded.load();
    uint32_t drops  = m_status.framesDropped.load();
    double   mb     = m_status.bytesWritten.load() / (1024.0 * 1024.0);
    double   secs   = m_status.elapsedSec.load();

    raduk::core::CoreLog("[CaptureManager] Recording stopped: %u frames  %u drops  %.1f MB  %.1fs\n",
           frames, drops, mb, secs);

    if (m_log) m_log->Capture("Recording stopped: %u frames  %u drops  %.1f MB  %.1fs",
                               frames, drops, mb, secs);

    // Fires on EVERY path out of a recording, including the frame/time
    // limit inside SubmitFrame - which is how a planned capture
    // normally ends. Callers distinguish by the flag.
    if (m_onComplete) m_onComplete(m_lastPath, normal);
}

// Phase 192.1: WinJUPOS-ready packaging. The run's midpoint is the
// start plus half the duration, as phase 108's rename has it; the
// meridians are phase 143's, worked out above for a Jupiter run. A name
// that cannot be made (PVOL for an object no source gives a letter for)
// or a rename that fails leaves the plain name, and the sidecar is
// written either way, because it is what tells a measurer the midpoint.
void CaptureManager::PackageForMeasurers() {
    if (m_lastPath.empty()) return;
    const NameConvention conv = m_config.nameConvention;

    WinJuposRun r;
    const RotatingBody* body = FindRotatingBody(m_obs.target);
    if (!body) body = FindRotatingBody(m_obs.profile);
    r.planet    = body ? body->name : m_obs.target;
    r.filter    = m_obs.filter;
    r.telescope = CaptureTelescope();
    r.camera    = m_obs.camera.empty() ? CaptureInstrument() : m_obs.camera;
    r.observer  = m_config.observerCode;
    if (m_obs.startUnix > 0) {
        const double dur = std::isnan(m_obs.durationSec) || m_obs.durationSec < 0 ? 0.0 : m_obs.durationSec;
        r.firstJd = (double)m_obs.startUnix / 86400.0 + 2440587.5;
        r.lastJd  = r.firstJd + dur / 86400.0;
    }
    if (ObsKnown(m_obs.cmSysIDeg) && ObsKnown(m_obs.cmSysIIDeg) && ObsKnown(m_obs.cmSysIIIDeg)) {
        r.haveMeridians = true;
        r.cmI = m_obs.cmSysIDeg; r.cmII = m_obs.cmSysIIDeg; r.cmIII = m_obs.cmSysIIIDeg;
    }
    r.allowedSec = m_config.derotationAllowedSec;
    // WinJUPOS's free field: the file's prefix (the target's name in
    // CAPTURE, "Moon", a mutual event's PHEMU_ name), so runs keep what
    // they were called; failing that the target, failing that the planet.
    r.info = !m_config.filePrefix.empty() ? m_config.filePrefix
           : !m_obs.target.empty()       ? m_obs.target : r.planet;
    r.convention = NameConventionText(conv);

    std::string why;
    r.packagedName = PackagedName(conv, r, r.info, CaptureExtension(m_lastPath), &why);
    if (r.packagedName.empty()) {
        Say(std::string("No ") + NameConventionText(conv) + " name for this run (" + why + "), keeping: " + m_lastPath);
    } else if (m_config.packageRename) {
        const std::string renamed = RenameCaptureAs(m_lastPath, r.packagedName);
        if (renamed == m_lastPath) {
            Say(std::string("Could not rename for ") + NameConventionText(conv) + ", keeping: " + m_lastPath);
        } else {
            journal::Rename(m_lastPath, renamed);   // roadmap item 1: it follows the file
            m_lastPath = renamed;
            m_obs.file = r.packagedName;
            {
                std::lock_guard<std::mutex> lk(m_mutex);
                m_status.currentFile = renamed;
            }
            Say(std::string("Renamed for ") + NameConventionText(conv) + ": " + renamed);
        }
    }

    {
        const size_t slash = m_lastPath.find_last_of("\\/");
        r.fileName = (slash == std::string::npos) ? m_lastPath : m_lastPath.substr(slash + 1);
    }
    const std::string side = WinJuposSidecarFor(m_lastPath);
    if (AtomicWriteText(side, WinJuposSidecar(r))) {
        Say("WinJUPOS sidecar: " + side);
    } else {
        Say("Could not write the WinJUPOS sidecar: " + side);
        if (m_log) m_log->Capture("ERROR: could not write %s", side.c_str());
    }
}

// Phase 48: <base>_observation.txt beside <base>.ser. Written on every
// way out of a recording, an emergency stop included -- the frames on
// disk are the same frames whatever ended the run, and a record that
// only exists for tidy finishes is one nobody can rely on.
bool CaptureManager::WriteObservationRecord(bool fileComplete) {
    if (m_lastPath.empty()) return false;
    m_obs.frames       = (int)m_status.framesRecorded.load();
    m_obs.framesDropped = (int)m_status.framesDropped.load();
    // Roadmap item 1. "incomplete": the file did not close whole, and the
    // next launch rebuilds it from the journal and rewrites this record.
    m_obs.ended = fileComplete ? "complete" : "incomplete";
    // Phase 210.0: and whether the cache safety stop ended it.
    m_obs.cacheStopPct = DiskStopped() == DiskStop::CacheFull ? m_cacheStopPct.load() : -1;

    const std::string obsPath = ObservationPathFor(m_lastPath);
    const std::string text    = SerializeObservation(m_obs);

    // Phase 196.0: the run and its drop ledger into the telemetry database,
    // before the file write, so a sidecar that fails to write still leaves
    // the run on record. A no-op unless main.cpp installed the store (never
    // for the emulator). Queues only: nothing here waits on a disk.
    {
        DropReport dr;
        { std::lock_guard<std::mutex> lk(m_mutex); dr = m_lastDrops; }
        telemetry::Emit(telemetry::RunRow(m_obs, text, telemetry::SessionId()));
        // Phase 204.3: run_tag aircraft, and golden_candidate when one
        // crossed the field (core/AircraftRun.h).
        {
            std::lock_guard<std::mutex> lk(m_aircraftMu);
            const long long nowMs = (long long)std::time(nullptr) * 1000;
            for (auto& tag : AircraftRunTags(m_obs.file, m_aircraftRun, nowMs)) telemetry::Emit(std::move(tag));
        }
        telemetry::Emit(telemetry::DropRow(m_obs.file, m_obs.camera, dr, telemetry::SessionId()));
        // Phase 196.1: every frame's sharpness, read from the sidecar on the
        // telemetry thread (the name after any WinJUPOS rename).
        telemetry::Emit(telemetry::FrameFile(m_obs.file, QualitySidecarFor(m_lastPath)));
        // Phase 203 A.1: the SER's record (header, timing, gaps, sharpness
        // summary), read by the store on its own thread. The file is closed
        // and renamed by now; no hash here (the tool adds it later).
        if (telemetry::IsSerPath(m_lastPath))
            telemetry::Emit(telemetry::SerFileFor(m_obs, m_lastPath, QualitySidecarFor(m_lastPath),
                                                  telemetry::MachineName()));
        // Phase 196.2: the run's pixel samples (a 300-frame clip round its
        // best second, its best and worst five frames, a stack thumbnail),
        // cut from the closed SER on the telemetry thread. No root: none.
        if (telemetry::IsSerPath(m_lastPath) && !telemetry::SamplesRoot().empty())
            telemetry::Emit(telemetry::SampleFileFor(m_obs, m_lastPath, QualitySidecarFor(m_lastPath),
                                                     telemetry::SamplesRoot()));
    }
    // Roadmap item 1: written whole or not at all (to .tmp, then renamed
    // over), so a close or crash mid-write never leaves an empty record.
    if (!AtomicWriteText(obsPath, text)) {
        Say("Could not write the observation record: " + obsPath +
            " (the run's journal is kept; the next launch writes it)");
        return false;
    }
    m_lastObsPath = obsPath;
    Say("Observation record: " + obsPath);
    return true;
}

// Why a Push() failed, said once per recording -- the failing case
// fails on every frame and a line each would bury everything else.
//
// The two causes need opposite fixes: a full buffer means the disk is
// not keeping up, a frame too large means the buffer was sized for a
// different format than the camera is sending. Calling both "FULL"
// sent anyone reading the log after the wrong one.
void CaptureManager::ReportPushFailure(size_t frameBytes) {
    if (m_pushFailureReported.exchange(true)) return;
    char b[200];
    const size_t cap = m_writeBuffer.SlotCapacity();
    if (frameBytes > cap)
        snprintf(b, sizeof(b),
                 "FRAME TOO LARGE for the write buffer: frame is %zu "
                 "bytes, slots hold %zu. Nothing will be recorded. The "
                 "buffer was sized for a different format than the "
                 "camera is sending.",
                 frameBytes, cap);
    else
        snprintf(b, sizeof(b),
                 "Write buffer FULL (%llu of %d slots pending) - the "
                 "disk is not keeping up",
                 (unsigned long long)m_writeBuffer.Pending(),
                 m_writeBuffer.NumSlots());
    Say(b);
}

// Called ON THE CAPTURE THREAD. See the header for why this exists.
bool CaptureManager::SubmitFromCaptureThread(const FrameSlot* slot) {
    if (!m_status.recording.load()) return false;
    // Phase 135.1: the disk has stopped the run; nothing more goes in.
    if (m_diskStop.load(std::memory_order_relaxed) != 0) return false;
    if (!slot || !slot->data) return false;
    if (m_paused.load()) { m_skippedByChoice.fetch_add(1, std::memory_order_relaxed); return false; }

    // Limits are checked here but acted on elsewhere. StopRecording()
    // joins the writer thread, and with a buffer sized to a whole run
    // that drain can take seconds -- during which this thread would not
    // be pulling frames and the camera's own buffer would overflow. So
    // raise the flag and let the render loop stop us.
    if (m_config.limitType == LimitType::Frames &&
        m_framesSubmitted.load(std::memory_order_relaxed) >= m_config.limitFrames) {
        m_limitReached.store(true, std::memory_order_relaxed);
        return false;
    }
    if (m_config.limitType == LimitType::Time) {
        // Phase 105: the limit check only. The store that used to sit
        // here was the single reason elapsedSec ever had a value, and
        // being inside this branch is why a frame-limited run showed
        // 00:00 throughout. ElapsedSec() derives it now.
        const double elapsed = std::chrono::duration<double>(
            std::chrono::steady_clock::now() - m_startTime).count();
        if (elapsed >= m_config.limitTimeSec) {
            m_limitReached.store(true, std::memory_order_relaxed);
            return false;
        }
    }
    // Phase 108: on top of either limit, because a frame-limited run is
    // the planetary default and the window is in seconds.
    if (m_config.derotationStopSec > 0.0) {
        const double elapsed = std::chrono::duration<double>(
            std::chrono::steady_clock::now() - m_startTime).count();
        if (elapsed >= m_config.derotationStopSec) {
            m_derotationStopped.store(true, std::memory_order_relaxed);
            m_limitReached.store(true, std::memory_order_relaxed);
            return false;
        }
    }

    // A gated frame is deliberately skipped, not lost, so it must not
    // count as a drop.
    if (!m_gateOpen.load(std::memory_order_relaxed)) {
        m_skippedByChoice.fetch_add(1, std::memory_order_relaxed);   // phase 146.0
        return false;
    }

    const bool ok = m_writeBuffer.Push(
        slot->data, slot->dataSize, slot->timestamp,
        slot->width, slot->height, slot->bitDepth,
        m_hintSharp.load(std::memory_order_relaxed),
        m_hintCX.load(std::memory_order_relaxed),
        m_hintCY.load(std::memory_order_relaxed));

    if (ok) {
        m_framesSubmitted.fetch_add(1, std::memory_order_relaxed);
        CheckCacheStop();   // phase 210.0
    } else {
        m_status.framesDropped.fetch_add(1);
        ReportPushFailure(slot->dataSize);
    }
    return ok;
}

// Phase 210.0. Called right after a successful push, on the pushing thread
// (the capture thread, or the render loop through SubmitFrame). Pending()
// is the producer's own write position less the writer's read position, so
// it can only fall between here and the stop: the run never stops later
// than the threshold, only, at worst, a frame earlier than a fresh read
// would say. It raises the flag and returns; the render loop stops the run,
// and the writer, which drains while the flag stands, logs it. compare_
// exchange so a DiskFull or WriteFailed the writer raised first stands.
void CaptureManager::CheckCacheStop() {
    const int pct = m_cacheStopPct.load(std::memory_order_relaxed);
    if (pct <= 0) return;
    const uint64_t pending = m_writeBuffer.Pending();
    if (!CacheAtStop(pending, m_writeBuffer.NumSlots(), pct)) return;
    if (m_diskStop.load(std::memory_order_relaxed) != (int)DiskStop::None) return;
    // The figures first, so the writer, which reads them after it sees the
    // flag (acquire), always gets this trip's.
    m_cacheStopPending.store(pending, std::memory_order_relaxed);
    m_cacheStopFill.store(CacheFillPct(pending, m_writeBuffer.NumSlots()),
                          std::memory_order_relaxed);
    int none = (int)DiskStop::None;
    if (!m_diskStop.compare_exchange_strong(none, (int)DiskStop::CacheFull,
                                            std::memory_order_acq_rel)) {
        m_cacheStopPending.store(0, std::memory_order_relaxed);   // the disk stopped it first
        m_cacheStopFill.store(0, std::memory_order_relaxed);
    }
}

bool CaptureManager::SubmitFrame(const FrameSlot* slot, float sharpness,
                                 uint32_t cropCX, uint32_t cropCY) {
    if (!m_status.recording.load()) return false;
    if (m_diskStop.load(std::memory_order_relaxed) != 0) return false;   // phase 135.1
    if (!slot || !slot->data) return false;

    // Phase 41 — Pause: skip frames without closing the SER file
    if (m_paused.load()) { m_skippedByChoice.fetch_add(1, std::memory_order_relaxed); return false; }

    uint32_t recorded = m_status.framesRecorded.load();
    if (m_config.limitType == LimitType::Frames &&
        recorded >= m_config.limitFrames) {
        StopRecording();
        return false;
    }

    auto now = std::chrono::steady_clock::now();
    double elapsed = std::chrono::duration<double>(now - m_startTime).count();

    if (m_config.limitType == LimitType::Time &&
        elapsed >= m_config.limitTimeSec) {
        StopRecording();
        return false;
    }

    bool ok = m_writeBuffer.Push(
        slot->data, slot->dataSize, slot->timestamp,
        slot->width, slot->height, slot->bitDepth, sharpness,
        cropCX, cropCY);

    if (!ok) {
        m_status.framesDropped.fetch_add(1);
        ReportPushFailure(slot->dataSize);
        return false;
    }
    CheckCacheStop();   // phase 210.0

    return true;
}

std::string CaptureManager::CurrentFile() {
    std::lock_guard<std::mutex> lk(m_mutex);
    return m_status.currentFile;
}

uint64_t CaptureManager::FreeBytesAt(const std::string& path) const {
    if (m_freeSpace) return m_freeSpace(path);
    ULARGE_INTEGER avail{};
    // The folder, not the file: it is the volume that matters.
    std::string dir = path;
    const size_t slash = dir.find_last_of("\\/");
    if (slash != std::string::npos) dir.resize(slash + 1);
    if (!GetDiskFreeSpaceExA(dir.c_str(), &avail, nullptr, nullptr))
        return UINT64_MAX;   // cannot tell: do not stop a run on a guess
    return avail.QuadPart;
}

void CaptureManager::WriterLoop() {
    NameThisThread(L"Raduk writer");   // 135.5
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);
    Say("Writer thread started");
    const std::string path = m_writer->Path();
    auto lastDiskCheck = std::chrono::steady_clock::now() - std::chrono::seconds(2);

    while (m_writerRunning.load() || m_writeBuffer.Pending() > 0) {
        // Phase 135.1: the volume's free space, once a second (by time,
        // not by frame count: frames vary 24x in size across formats).
        // Below the floor the run is stopped while every frame already
        // captured still fits; the writer goes on draining them.
        const auto nowD = std::chrono::steady_clock::now();
        if (m_diskStop.load(std::memory_order_relaxed) == 0 &&
            nowD - lastDiskCheck >= std::chrono::seconds(1)) {
            lastDiskCheck = nowD;
            const uint64_t pending = m_writeBuffer.Pending();
            const uint64_t frameBytes = m_writeBuffer.SlotCapacity();
            const uint64_t floor = DiskFloorBytes(pending, frameBytes,
                                                  m_status.framesRecorded.load() + pending);
            const uint64_t freeB = FreeBytesAt(path);
            if (freeB < floor) {
                m_diskStop.store((int)DiskStop::DiskFull, std::memory_order_release);
                char b[200];
                snprintf(b, sizeof(b), "Disk nearly full: %.0f MB free, %.0f MB needed for the "
                         "frames still in RAM - stopping the run",
                         freeB / 1048576.0, floor / 1048576.0);
                Say(b);
            }
        }


        // Phase 210.0: the capture thread raised the safety stop; said
        // here, once, because that thread must not wait on a log write.
        if (m_diskStop.load(std::memory_order_acquire) == (int)DiskStop::CacheFull &&
            !m_cacheStopSaid.exchange(true)) {
            const std::string line = CacheStopLogLine(m_cacheStopPending.load(),
                                                      m_writeBuffer.NumSlots(),
                                                      m_cacheStopPct.load(),
                                                      (double)m_writeBuffer.SlotCapacity());
            Say(line);
            if (m_log) m_log->Capture("%s", line.c_str());
        }

        const WriteSlot* slot = m_writeBuffer.Peek();
        if (!slot) {
            Sleep(1);
            continue;
        }

        // Phase 76: score THIS frame, here, rather than recording
        // whatever the analyser last happened to produce. The
        // analyser runs at ~2Hz and drops most frames, so the old
        // sidecar held one value across long runs of frames and
        // could not rank anything. Scoring costs microseconds on a
        // thread already waiting on disk.
        uint32_t ccx = slot->cropCX ? slot->cropCX : slot->width  / 2;
        uint32_t ccy = slot->cropCY ? slot->cropCY : slot->height / 2;
        float realSharp = SharpnessPercent(
            BayerLaplacianVariance(slot->data, slot->width, slot->height,
                                   slot->bitDepth, ccx, ccy));
        // Phase 157.0d: the slow-disk fault, inside its window.
        if (const int slowMs = m_slowMs.load(std::memory_order_relaxed)) {
            const double t = std::chrono::duration<double>(
                std::chrono::steady_clock::now() - m_startTime).count();
            if (t >= m_slowStartSec && (m_slowDurSec < 0.0 || t < m_slowStartSec + m_slowDurSec))
                Sleep((DWORD)slowMs);
        }
        // Debt C7 (2026-12-15): Pop() hands the slot back to the capture
        // thread, which may refill it at once. Everything read from the
        // slot after the write is copied here first; until now the byte
        // count and the drop ledger read it after Pop, so they could take
        // the next frame's size and stamp when the disk was the bottleneck.
        const size_t   slotBytes = slot->dataSize;
        const auto     slotStamp = slot->timestampUs;
        const auto tw0 = std::chrono::steady_clock::now();
        bool ok = m_writer->WriteFrame(slot->data, slotBytes,
                                      slotStamp, realSharp);
        // 2026-11-22: the disk's own speed, from the time spent writing.
        m_speed.Add((double)slotBytes,
                    std::chrono::duration<double>(std::chrono::steady_clock::now() - tw0).count());
        m_writeBuffer.Pop();
        slot = nullptr;   // the capture thread owns it again

        if (ok) {
            m_status.framesRecorded.fetch_add(1);
            m_status.bytesWritten.fetch_add(slotBytes);
            m_ledger.OnWritten(slotStamp);   // phase 146.0
        } else {
            // Phase 135.1: raise the flag before leaving, so the capture
            // thread stops submitting and the render loop ends the run.
            m_diskStop.store((int)DiskStop::WriteFailed, std::memory_order_release);
            Say("Disk write error - stopping the run");
            break;
        }
    }

    { char b[128]; snprintf(b, sizeof(b), "Writer thread finished - %u frames written",
                            m_status.framesRecorded.load()); Say(b); }
}

std::string CaptureManager::BuildFilePath(const std::string& prefix,
                                          int width, int height, int bitDepth) {
    time_t now = time(nullptr);
    struct tm t; localtime_s(&t, &now);
    char timebuf[32];
    sprintf_s(timebuf, "%04d%02d%02d_%02d%02d%02d",
        t.tm_year+1900, t.tm_mon+1, t.tm_mday,
        t.tm_hour, t.tm_min, t.tm_sec);

    // Find next run number for this prefix+date combination
    int run = 1;
    while (true) {
        char name[256];
        sprintf_s(name, "%s_%s_%s_%dx%d_%dbit_%04d.%s",
            prefix.c_str(), timebuf,
            m_config.frameType.c_str(),
            width, height, bitDepth, run,
            CaptureFormatName(m_config.format));
        std::string path = m_config.outputDir + "\\" + name;
        FILE* f = nullptr;
        if (fopen_s(&f, path.c_str(), "rb") != 0) return path; // doesn't exist
        fclose(f);
        run++;
    }
}

} // namespace raduk::core
