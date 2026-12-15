// ============================================================
// SERWriter.cpp — SER v3 file writer
// Out-of-line definitions for SERWriter.h.
// ============================================================

#include "SERWriter.h"
#include "CoreLog.h"

namespace raduk::core {

bool SERWriter::Open(const std::string& path,
                     int width, int height,
                     int bitDepth,          // 8 or 16
                     bool bayerRGGB) {

    if (m_file) Close();
    m_lastPatchUs = 0;
    m_patchedOnce = false;

    m_file = fopen(path.c_str(), "wb");
    if (!m_file) {
        raduk::core::CoreLog("[SERWriter] Failed to open: %s\n", path.c_str());
        return false;
    }
    // Roadmap item 1: no CRT buffer. Each frame goes to the OS in its own
    // write, before its journal entry, so a crash of the app keeps every
    // frame it stamped; with the default 4 KB buffer a kill lost the last
    // frame or two. Frames are far larger than the buffer, so the cost is
    // one extra small write per frame at most, and the header patch's.
    setvbuf(m_file, nullptr, _IONBF, 0);

    m_path         = path;
    m_width        = width;
    m_height       = height;
    m_bitDepth     = bitDepth;
    m_framesWritten = 0;
    m_bytesWritten  = 0;
    m_frameBytes    = (size_t)width * height * (bitDepth == 16 ? 2 : 1);
    m_goodEnd       = 0;
    m_tailBad       = false;

    m_clock.Start();

    // Build header
    SERHeader hdr = {};
    memcpy(hdr.FileID, "LUCAM-RECORDER", 14);
    hdr.LuID              = 0;
    hdr.ColorID           = (int32_t)(bayerRGGB
                                ? SERColorId::BAYER_RGGB
                                : SERColorId::MONO);
    // 0 over little-endian samples. The SER spec says 1 means
    // little-endian, but FireCapture writes 0 and PIPP reads by that
    // habit: with 1, PIPP byte-swapped every 16-bit pixel into noise
    // (2026-11-10, an 11,836-frame Saturn file). 8-bit is unaffected.
    hdr.LittleEndian      = kSerLittleEndianFlag;
    hdr.ImageWidth        = width;
    hdr.ImageHeight       = height;
    hdr.PixelDepthPerPlane = bitDepth;
    hdr.FrameCount        = 0;  // filled at Close()
    ZeroFill(hdr.Observer,   "Raduk",            sizeof(hdr.Observer));
    ZeroFill(hdr.Instrument, CaptureInstrument().c_str(), sizeof(hdr.Instrument));
    ZeroFill(hdr.Telescope,  CaptureTelescope().c_str(),  sizeof(hdr.Telescope));
    hdr.DateTime    = CurrentFileTime();
    hdr.DateTimeUTC = FrameClock::NowUtcTicks();

    if (fwrite(&hdr, sizeof(hdr), 1, m_file) != 1) {
        raduk::core::CoreLog("[SERWriter] Failed to write header\n");
        fclose(m_file); m_file = nullptr;
        return false;
    }
    m_bytesWritten += sizeof(hdr);
    m_goodEnd       = (int64_t)sizeof(hdr);
    m_timestamps.clear();
    m_sharpnessScores.clear();

    // Roadmap item 1: the run's journal. A run without one still records;
    // it only loses the protection, and the log says so.
    if (!m_journal.Open(path, journal::Format::SER, width, height, bitDepth, bayerRGGB,
                        (uint32_t)((size_t)width * height * (bitDepth == 16 ? 2 : 1))))
        raduk::core::CoreLog("[SERWriter] No journal for %s: a crash would lose this run's timestamps\n",
                             path.c_str());

    raduk::core::CoreLog("[SERWriter] Opened: %s  %dx%d  %d-bit\n",
           path.c_str(), width, height, bitDepth);
    return true;
}

bool SERWriter::WriteFrame(const uint8_t* data, size_t sizeBytes,
                           uint64_t timestampUs, float sharpness) {
    if (!m_file || !data || sizeBytes == 0) return false;
    // Debt C5: SER frames are fixed size; one of another size moves every
    // frame after it, so it is refused (FITSWriter already did this).
    if (sizeBytes != m_frameBytes) {
        raduk::core::CoreLog("[SERWriter] Refused a frame of %zu bytes: this file's frames are %zu\n",
               sizeBytes, m_frameBytes);
        return false;
    }

    size_t written = WriteFrameBytes(m_frameWrite, data, sizeBytes, m_file);
    if (written != sizeBytes) {
        raduk::core::CoreLog("[SERWriter] Write error: only %zu of %zu bytes written\n",
               written, sizeBytes);
        // Debt C5: cut the partial frame off, so the trailer Close() writes
        // starts right after the last whole frame.
        if (TruncateFileTo(m_file, m_goodEnd)) {
            raduk::core::CoreLog("[SERWriter] Cut back to the last whole frame (%u frames)\n",
                                 m_framesWritten);
        } else {
            m_tailBad = true;
            raduk::core::CoreLog("[SERWriter] Could not cut the partial frame off: the journal "
                                 "is kept, the next launch finishes the file\n");
        }
        return false;
    }

    m_framesWritten++;
    m_bytesWritten += sizeBytes;
    m_goodEnd      += (int64_t)sizeBytes;
    const int64_t ticks = m_clock.TicksFor(timestampUs);
    m_timestamps.push_back(ticks);
    m_sharpnessScores.push_back(sharpness);  // Phase 11
    // Roadmap item 1: after the pixels, so the journal never stamps a
    // frame the file was not handed. Said once if it stops working.
    if (m_journal.IsOpen() && !m_journal.Failed() && !m_journal.Add(ticks, sharpness))
        raduk::core::CoreLog("[SERWriter] Journal write failed at frame %u: a crash would lose the "
                             "timestamps from here\n", m_framesWritten);

    // Phase 135.2: FrameCount right on disk while the run goes on. The
    // trailer is still written only at Close; the journal keeps the
    // stamps until then.
    if (HeaderPatchDue(m_lastPatchUs, timestampUs, !m_patchedOnce)) {
        m_lastPatchUs = timestampUs;
        m_patchedOnce = true;
        PatchFrameCount();
    }
    return true;
}

// Offset 38 of the 178-byte SER header is FrameCount. 64-bit seeks:
// a run passes 4 GB. Seeking flushes, so the four bytes reach the OS.
void SERWriter::PatchFrameCount() {
    static constexpr long long FRAME_COUNT_OFFSET = 38;
    if (fflush(m_file) != 0) return;
    if (_fseeki64(m_file, FRAME_COUNT_OFFSET, SEEK_SET) != 0) return;
    const int32_t fc = (int32_t)m_framesWritten;
    fwrite(&fc, sizeof(fc), 1, m_file);
    _fseeki64(m_file, 0, SEEK_END);
}

bool SERWriter::Close() {
    if (!m_file) return false;

    // Roadmap item 1: every step checked. Close used to report success
    // whatever the disk did, so a trailer that never landed was not seen.
    bool ok = true;

    // Debt C5: the trailer goes right after the last whole frame. After a
    // partial frame that could not be cut off, it is written over it and
    // the file cut after the trailer; the close still counts as failed,
    // so the journal stays.
    ok = _fseeki64(m_file, m_goodEnd, SEEK_SET) == 0 && ok;

    // Write timestamp trailer (one int64 per frame)
    if (!m_timestamps.empty()) {
        ok = fwrite(m_timestamps.data(), sizeof(int64_t), m_timestamps.size(), m_file)
                 == m_timestamps.size() && ok;
    }
    if (m_tailBad) {
        TruncateFileTo(m_file, m_goodEnd + (int64_t)(m_timestamps.size() * sizeof(int64_t)));
        ok = false;
    }

    // Patch frame count in header (offset 38 into the struct)
    static constexpr long long FRAME_COUNT_OFFSET = 38;
    ok = _fseeki64(m_file, FRAME_COUNT_OFFSET, SEEK_SET) == 0 && ok;
    int32_t fc = (int32_t)m_framesWritten;
    ok = fwrite(&fc, sizeof(fc), 1, m_file) == 1 && ok;

    ok = fflush(m_file) == 0 && ok;
    ok = fclose(m_file) == 0 && ok;
    m_file = nullptr;

    raduk::core::CoreLog("[SERWriter] Closed: %s  %u frames  %.1f MB%s\n",
           m_path.c_str(), m_framesWritten,
           m_bytesWritten / (1024.0 * 1024.0),
           ok ? "" : "  - CLOSE FAILED: the journal is kept, the next launch finishes the file");

    ok = WriteQualitySidecar(m_path, m_framesWritten, m_sharpnessScores, m_sky) && ok;

    // The journal goes only once the file is whole, and not at all when
    // CaptureManager wants it until the run's records are written.
    m_journal.Close(/*keep=*/!ok || m_keepJournal);

    m_timestamps.clear();
    m_sharpnessScores.clear();
    m_sky.Reset();
    return ok;
}

void SERWriter::ZeroFill(char* dst, const char* src, size_t dstSize) {
    memset(dst, 0, dstSize);
    if (src) strncpy_s(dst, dstSize, src, dstSize - 1);
}

int64_t SERWriter::CurrentFileTime() {
    FILETIME ft, local;
    GetSystemTimeAsFileTime(&ft);
    FileTimeToLocalFileTime(&ft, &local);
    ULARGE_INTEGER ul;
    ul.LowPart  = local.dwLowDateTime;
    ul.HighPart = local.dwHighDateTime;
    return (int64_t)ul.QuadPart + FrameClock::kEpochOffset;
}

} // namespace raduk::core
