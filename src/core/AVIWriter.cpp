// ============================================================
// AVIWriter.cpp — phase 147: uncompressed AVI, out of line
// ============================================================

#include "AVIWriter.h"
#include "CoreLog.h"

namespace raduk::core {

bool AVIWriter::Open(const std::string& path, int width, int height,
                     int bitDepth, bool bayerRGGB) {
    if (m_file) Close();
    if (bitDepth != 8) {
        CoreLog("[AVIWriter] Refused %d-bit frames: AVI holds 8-bit; choose SER or FITS for 16-bit\n",
                bitDepth);
        return false;
    }
    m_geom = avi::MakeGeometry(width, height,
                               m_riffLimitForTest ? m_riffLimitForTest : avi::kRiffLimit);
    if (!m_geom.ok) {
        CoreLog("[AVIWriter] Cannot write %dx%d: %s\n", width, height, m_geom.why.c_str());
        return false;
    }
    m_file = fopen(path.c_str(), "w+b");
    if (!m_file) {
        CoreLog("[AVIWriter] Failed to open: %s\n", path.c_str());
        return false;
    }
    // As SERWriter: no CRT buffer, so each frame reaches the OS before its
    // journal entry and a crash keeps every frame it stamped.
    setvbuf(m_file, nullptr, _IONBF, 0);

    m_path = path;
    m_framesWritten = 0;
    m_full = false;
    m_tailBad = false;
    m_lastPatchUs = 0;
    m_patchedOnce = false;
    m_firstTicks = m_lastTicks = 0;
    m_sharpnessScores.clear();
    m_clock.Start();

    const std::vector<uint8_t> hdr = avi::BuildHeader(m_geom, 0, avi::Rate{}, /*finished=*/false);
    if (fwrite(hdr.data(), 1, hdr.size(), m_file) != hdr.size()) {
        CoreLog("[AVIWriter] Failed to write header\n");
        fclose(m_file); m_file = nullptr;
        return false;
    }

    if (!m_journal.Open(path, journal::Format::AVI, width, height, 8, bayerRGGB,
                        (uint32_t)m_geom.frameBytes))
        CoreLog("[AVIWriter] No journal for %s: a crash would lose this run's timestamps\n",
                path.c_str());

    CoreLog("[AVIWriter] Opened: %s  %dx%d  8-bit Y800 (%s)\n", path.c_str(), width, height,
            bayerRGGB ? "Bayer, written as grey" : "mono");
    return true;
}

bool AVIWriter::WriteFrame(const uint8_t* data, size_t sizeBytes,
                           uint64_t timestampUs, float sharpness) {
    if (!m_file || !data || sizeBytes == 0) return false;
    if (sizeBytes != m_geom.frameBytes) {
        CoreLog("[AVIWriter] Refused a frame of %zu bytes: this file's frames are %llu\n",
                sizeBytes, (unsigned long long)m_geom.frameBytes);
        return false;
    }
    const uint64_t i = m_framesWritten;
    if (i >= avi::MaxFrames(m_geom)) {
        if (!m_full)
            CoreLog("[AVIWriter] %s is full (%u frames, the AVI index's room): later frames are not kept\n",
                    m_path.c_str(), m_framesWritten);
        m_full = true;
        return false;
    }

    // The first frame of a later RIFF: the RIFF before it gets its index,
    // then this RIFF its own headers (provisional until Close).
    const uint64_t r = avi::RiffOf(m_geom, i);
    if (r > 0 && avi::IndexInRiff(m_geom, i) == 0) {
        const uint64_t prevFrames = r == 1 ? m_geom.perFirst : m_geom.perLater;
        bool ok = avi::WriteRiffIndex(m_file, m_geom, r - 1, prevFrames);
        const std::vector<uint8_t> rh = avi::BuildLaterRiffHeader(m_geom, r, m_geom.perLater);
        ok = ok && fwrite(rh.data(), 1, rh.size(), m_file) == rh.size();
        if (!ok) {
            CoreLog("[AVIWriter] Could not start RIFF %llu of %s (disk full?)\n",
                    (unsigned long long)r, m_path.c_str());
            TruncateFileTo(m_file, (int64_t)avi::FrameAt(m_geom, i - 1) + (int64_t)m_geom.chunkBytes);
            return false;
        }
    }

    const int64_t at = (int64_t)avi::FrameAt(m_geom, i);
    const std::vector<uint8_t> ch = avi::BuildFrameChunkHeader(m_geom);
    bool ok = _fseeki64(m_file, at, SEEK_SET) == 0 &&
              fwrite(ch.data(), 1, ch.size(), m_file) == ch.size();
    const size_t written = ok ? WriteFrameBytes(m_frameWrite, data, sizeBytes, m_file) : 0;
    ok = ok && written == sizeBytes;
    if (ok && (sizeBytes & 1)) {
        const uint8_t pad = 0;
        ok = fwrite(&pad, 1, 1, m_file) == 1;
    }
    if (!ok) {
        CoreLog("[AVIWriter] Write error at frame %u of %s\n", m_framesWritten, m_path.c_str());
        if (!TruncateFileTo(m_file, at)) {
            m_tailBad = true;
            CoreLog("[AVIWriter] Could not cut the partial frame off: the journal is kept, "
                    "the next launch finishes the file\n");
        }
        return false;
    }

    ++m_framesWritten;
    const int64_t ticks = m_clock.TicksFor(timestampUs);
    if (m_framesWritten == 1) m_firstTicks = ticks;
    m_lastTicks = ticks;
    m_sharpnessScores.push_back(sharpness);
    if (m_journal.IsOpen() && !m_journal.Failed() && !m_journal.Add(ticks, sharpness))
        CoreLog("[AVIWriter] Journal write failed at frame %u: a crash would lose the "
                "timestamps from here\n", m_framesWritten);

    if (HeaderPatchDue(m_lastPatchUs, timestampUs, !m_patchedOnce)) {
        m_lastPatchUs = timestampUs;
        m_patchedOnce = true;
        PatchHeader();
    }
    return true;
}

// Phase 135.2: the frame counts right on disk while the run goes on. The
// indexes come only at Close (or from the journal after a crash).
void AVIWriter::PatchHeader() {
    const avi::Rate rate = avi::RateFromTicks(m_firstTicks, m_lastTicks, m_framesWritten);
    const std::vector<uint8_t> hdr = avi::BuildHeader(m_geom, m_framesWritten, rate, /*finished=*/false);
    if (_fseeki64(m_file, 0, SEEK_SET) != 0) return;
    fwrite(hdr.data(), 1, hdr.size(), m_file);
}

bool AVIWriter::Close() {
    if (!m_file) return false;
    const avi::Rate rate = avi::RateFromTicks(m_firstTicks, m_lastTicks, m_framesWritten);
    bool ok = avi::Finish(m_file, m_geom, m_framesWritten, rate);
    ok = TruncateFileTo(m_file, (int64_t)avi::FileBytes(m_geom, m_framesWritten)) && ok;
    if (m_tailBad) ok = false;
    ok = fclose(m_file) == 0 && ok;
    m_file = nullptr;

    CoreLog("[AVIWriter] Closed: %s  %u frames  %.1f MB  %.2f fps nominal%s\n",
            m_path.c_str(), m_framesWritten,
            avi::FileBytes(m_geom, m_framesWritten) / (1024.0 * 1024.0), rate.Fps(),
            ok ? "" : "  - CLOSE FAILED: the journal is kept, the next launch finishes the file");

    ok = WriteQualitySidecar(m_path, m_framesWritten, m_sharpnessScores, m_sky) && ok;
    m_journal.Close(/*keep=*/!ok || m_keepJournal);
    m_sharpnessScores.clear();
    m_sky.Reset();
    return ok;
}

} // namespace raduk::core
