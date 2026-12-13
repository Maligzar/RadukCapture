#pragma once
// ============================================================
// CaptureWriter.h — Phase 106: what every capture format shares
//
// SERWriter used to own all of this, and none of it is about SER:
// where the scope pointed, how a stamp becomes a wall clock, and the
// quality sidecar. A second format would otherwise have lost the
// sidecar or carried a second definition of time, so it lives here and
// both writers use one copy.
//
// The interface sits on the writer thread beside a disk write, so a
// virtual call per frame costs nothing worth measuring. It is not the
// capture hot path that P5.2 was careful about.
// ============================================================

#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>
#include <windows.h>
#include "ObservationRecord.h"
#include "RigConfig.h"   // phase 149.0: the camera and telescope names
#include "Timestamp.h"
#include "CoreLog.h"
#include "CaptureSidecar.h"
#include "CaptureJournal.h"

namespace raduk::core {

// The imaging train, as both formats name it. Phase 149.0: from the
// camera that connected (CameraInfo.name, remembered in rig.ini) and
// rig.ini TelescopeName, never a model typed into code.
inline std::string CaptureInstrument() { return RigConfig::Get().cameraName; }
inline std::string CaptureTelescope()  { return RigConfig::Get().telescopeName; }

// Phase 135.2: the header's frame count is brought up to date on disk
// once a second during a run, by the frames' own timestamps (no extra
// clock reads), so a crash or a power cut leaves a file whose header
// counts its frames, not 0. Microseconds.
inline constexpr uint64_t kHeaderPatchIntervalUs = 1000000;
inline bool HeaderPatchDue(uint64_t lastUs, uint64_t nowUs, bool never) {
    return never || nowUs < lastUs || nowUs - lastUs >= kHeaderPatchIntervalUs;
}

// SkySummary, SkyAccumulator and the quality sidecar are in CaptureSidecar.h
// (roadmap item 1), so a crashed run can be rebuilt without Windows.

// A frame's capture stamp as a UTC wall clock, in SER ticks: 100 ns
// since 0001-01-01. Windows FILETIME counts from 1601-01-01, which is
// kEpochOffset ticks later.
//
// Phase 59 (review C2): correlate the QPC clock (FrameSlot capture
// stamps) with wall time ONCE, at Start(). Each entry is then derived
// from the frame's capture QPC -- not from when the writer thread
// drained it, which lagged up to ~10s with a full 512-slot backlog and
// made the trailer useless for WinJUPOS derotation.
class FrameClock {
public:
    static constexpr int64_t kEpochOffset = 504911232000000000LL;

    void Start() {
        m_qpcBaseUs = Timestamp::Now();
        m_ftBase    = NowUtcTicks();
    }

    // Base + (qpc - qpcBase). A zero timestamp (no capture stamp
    // available) falls back to now.
    int64_t TicksFor(uint64_t timestampUs) const {
        return (timestampUs != 0)
            ? m_ftBase + ((int64_t)timestampUs - (int64_t)m_qpcBaseUs) * 10
            : NowUtcTicks();
    }

    static int64_t NowUtcTicks() {
        FILETIME ft;
        GetSystemTimeAsFileTime(&ft);
        ULARGE_INTEGER ul;
        ul.LowPart  = ft.dwLowDateTime;
        ul.HighPart = ft.dwHighDateTime;
        return (int64_t)ul.QuadPart + kEpochOffset;
    }

private:
    uint64_t m_qpcBaseUs = 0;
    int64_t  m_ftBase    = 0;
};

// What CaptureManager records through. Everything a recording does to a
// file, and nothing about the file.
class ICaptureWriter {
public:
    virtual ~ICaptureWriter() = default;

    virtual bool Open(const std::string& path, int width, int height,
                      int bitDepth, bool bayerRGGB) = 0;

    // timestampUs: the frame's CAPTURE time (QPC microseconds, FrameSlot
    // convention). sharpness: 0-100 from FrameAnalyzer::sharpnessPct.
    // 0 = unknown.
    virtual bool WriteFrame(const uint8_t* data, size_t sizeBytes,
                            uint64_t timestampUs, float sharpness) = 0;

    // The run's whole record, handed over just before Close(). A
    // format that keeps its metadata inside the file overrides this;
    // a SER has nowhere to put it.
    virtual void NoteObservation(const ObservationRecord&) {}

    // Finalize the file and write the quality sidecar.
    virtual bool Close() = 0;

    virtual const std::string& Path() const = 0;

    virtual void NoteSkyConditions(double altitudeDeg, double azimuthDeg,
                                   double airmass, double seeingFactor,
                                   double dispersionArcsec) = 0;

    // Read it BEFORE Close(), which resets it.
    virtual SkySummary SkyConditionsSummary() const = 0;

    // Roadmap item 1: the run's journal (CaptureJournal.h). A writer used
    // on its own removes it when Close() succeeds. CaptureManager asks it
    // kept, and removes it once the run's records are written too, so a
    // crash anywhere before that is still rebuilt at the next launch.
    void KeepJournalAfterClose(bool keep) { m_keepJournal = keep; }

protected:
    bool m_keepJournal = false;
};

} // namespace raduk::core
