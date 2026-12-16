#pragma once
// ============================================================
// AVIWriter.h — phase 147: one run as one uncompressed AVI
//
// The bytes and their places are AVIFormat.h's. This is only the run:
// open, a frame at a time, the header kept current once a second (135.2),
// each RIFF's index written as the RIFF fills, and Close() finishing it.
//
// 8-bit only. CaptureManager refuses a 16-bit run in AVI before the file
// opens, with the reason; Open() refuses one too, so no route gets past.
//
// Roadmap item 1: each frame's stamp also goes to <file>.journal as the
// frame is written, so a run the app never closed is finished at the next
// launch (CaptureRecovery.h), with its indexes, as Close() would have.
// The sidecar and the observation record hold the true time of every
// frame; the AVI itself keeps only the run's mean rate.
// ============================================================

#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "AVIFormat.h"
#include "CaptureWriter.h"
#include "FileTail.h"

namespace raduk::core {

class AVIWriter : public ICaptureWriter {
public:
    AVIWriter() = default;
    ~AVIWriter() override { if (IsOpen()) Close(); }

    AVIWriter(const AVIWriter&) = delete;
    AVIWriter& operator=(const AVIWriter&) = delete;

    bool IsOpen() const { return m_file != nullptr; }
    uint32_t FramesWritten() const { return m_framesWritten; }
    const std::string& Path() const override { return m_path; }

    bool Open(const std::string& path, int width, int height,
              int bitDepth, bool bayerRGGB) override;

    // Refuses a frame that is not exactly one width x height 8-bit frame,
    // since the layout fixes every frame's place. A write that comes up
    // short is cut back to the last whole frame (as SER, debt C5).
    bool WriteFrame(const uint8_t* data, size_t sizeBytes,
                    uint64_t timestampUs, float sharpness = 0.0f) override;

    bool Close() override;

    void NoteSkyConditions(double altitudeDeg, double azimuthDeg,
                           double airmass, double seeingFactor,
                           double dispersionArcsec) override {
        m_sky.Note(altitudeDeg, azimuthDeg, airmass, seeingFactor,
                   dispersionArcsec);
    }

    SkySummary SkyConditionsSummary() const override { return m_sky.Summary(); }

    // Tests only: a RIFF limit of a few MB, so the OpenDML path runs in
    // seconds. Set before Open(). 0 = the real limit.
    void SetRiffLimitForTest(uint64_t bytes) { m_riffLimitForTest = bytes; }
    // Tests only: replaces fwrite for frame pixels (see SERWriter).
    void SetFrameWriteForTest(FrameWriteFn fn) { m_frameWrite = std::move(fn); }

private:
    void PatchHeader();

    FILE*                 m_file = nullptr;
    std::string           m_path;
    avi::Geometry         m_geom;
    uint64_t              m_riffLimitForTest = 0;
    uint32_t              m_framesWritten = 0;
    bool                  m_full = false;            // the super index's room is used up
    bool                  m_tailBad = false;         // a short write could not be cut back
    uint64_t              m_lastPatchUs = 0;         // phase 135.2
    bool                  m_patchedOnce = false;
    FrameWriteFn          m_frameWrite;              // tests only
    FrameClock            m_clock;
    int64_t               m_firstTicks = 0, m_lastTicks = 0;
    std::vector<float>    m_sharpnessScores;
    journal::Writer       m_journal;
    SkyAccumulator        m_sky;
};

} // namespace raduk::core
