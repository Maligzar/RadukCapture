#pragma once
// ============================================================
// CaptureRecovery.h — roadmap item 1 (2026-12-13): a run the app did
// not finish, finished from its journal
//
// A journal (CaptureJournal.h) left beside a capture means the app
// stopped before that run's file and records were complete: closed
// mid-drain, crashed, killed, or a STOP whose drain never ended. This
// rebuilds the run so it reads as any other:
//
//   SER   the frames are cut to the last whole frame that has a stamp,
//         the timestamp trailer is written from the journal, and the
//         header's FrameCount is set to match.
//   FITS  the same cut, then the padding, the FRAMES table and its
//         padding, and the header rebuilt with NAXIS3 and the run's times.
//   AVI   the same cut, by AVIFormat.h's fixed layout, then every RIFF's
//         index and size and the header rebuilt, exactly as Close() writes
//         them, with the nominal rate from the journal's first and last
//         stamps (phase 147).
//   all   the quality sidecar from the journal's scores when it is
//         missing, and the observation record when it is missing: the
//         one kept at the start of the run, with the frames, the end and
//         the duration from the journal, and `ended = recovered`.
//
// Nothing is invented. A frame whose stamp never reached the journal is
// cut, because a SER's trailer must have one stamp per frame and a
// made-up time is worse than one frame fewer; the count cut is reported.
// Doing it twice gives the same file, so a crash during recovery is
// recovered by the next launch.
//
// Pure: the standard library, FITSFormat.h and the record. The app runs
// RecoverFolder over the capture folder at launch (main.cpp); the
// emulator build too, in its own folder.
// ============================================================

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <system_error>
#include <vector>

#include "CaptureJournal.h"
#include "AVIFormat.h"
#include "CaptureSidecar.h"
#include "FITSFormat.h"
#include "ObservationRecord.h"

namespace raduk::core::recovery {

inline constexpr uint64_t kSerHeaderBytes = 178;
inline constexpr uint64_t kSerFrameCountOffset = 38;
// SER ticks (100 ns since 0001-01-01) at 1970-01-01.
inline constexpr int64_t kUnixEpochTicks = 621355968000000000LL;

inline int64_t UnixFromTicks(int64_t ticks) { return (ticks - kUnixEpochTicks) / 10000000LL; }

struct Result {
    std::string capture;          // the file the journal belonged to
    bool        ok = false;       // the file is complete now
    bool        skipped = false;  // left alone: in use, or not ours to touch
    std::string why;              // when !ok or skipped
    uint32_t    frames = 0;       // frames the file holds now
    uint32_t    framesCut = 0;    // whole frames on disk that had no stamp
    bool        wroteRecord = false;   // the observation record was missing and is written now
    bool        wroteSidecar = false;
    ObservationRecord record;     // what was written, when wroteRecord
    std::string recordText;

    std::string Line() const {
        if (skipped) return "left alone " + capture + ": " + why;
        if (!ok)     return "could not recover " + capture + ": " + why;
        std::string s = "recovered " + std::to_string(frames) + " frames with their timestamps";
        if (framesCut) s += " (" + std::to_string(framesCut) + " unstamped frame(s) at the end cut)";
        if (wroteRecord) s += "; observation record written";
        return s + ": " + capture;
    }
};

namespace detail {

inline bool ReadAll(const std::string& path, std::string& out) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    std::ostringstream ss; ss << f.rdbuf();
    out = ss.str();
    return true;
}

// Cuts the file to `size` bytes and opens it for appending at the end.
inline FILE* CutAndOpen(const std::string& path, uint64_t size, std::string& why) {
    std::error_code ec;
    std::filesystem::resize_file(path, size, ec);
    if (ec) { why = "could not cut the file to its whole frames: " + ec.message(); return nullptr; }
    FILE* f = std::fopen(path.c_str(), "r+b");
    if (!f) { why = "could not open the file to finish it"; return nullptr; }
#ifdef _MSC_VER
    if (_fseeki64(f, 0, SEEK_END) != 0) { std::fclose(f); why = "seek failed"; return nullptr; }
#else
    if (fseeko(f, 0, SEEK_END) != 0) { std::fclose(f); why = "seek failed"; return nullptr; }
#endif
    return f;
}

inline bool SeekTo(FILE* f, uint64_t at) {
#ifdef _MSC_VER
    return _fseeki64(f, (long long)at, SEEK_SET) == 0;
#else
    return fseeko(f, (off_t)at, SEEK_SET) == 0;
#endif
}

inline int32_t I32(const unsigned char* p) {
    return (int32_t)((uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24));
}

} // namespace detail

// The record the run started with, else a bare one from the journal.
inline ObservationRecord StartRecord(const std::string& capture, const journal::Header& h) {
    ObservationRecord r;
    std::string text;
    // The finished record when the run got that far, else the opening one.
    if (detail::ReadAll(ObservationPathFor(capture), text) && ParseObservation(text, r)) return r;
    if (detail::ReadAll(journal::RecordPathFor(capture), text) && ParseObservation(text, r)) return r;
    r = ObservationRecord{};
    const size_t slash = capture.find_last_of("\\/");
    r.file = slash == std::string::npos ? capture : capture.substr(slash + 1);
    r.width = h.width; r.height = h.height; r.bitDepth = h.bitDepth;
    r.colour = h.bayer ? "RGGB" : "MONO";
    return r;
}

// Rebuilds one capture from its journal. `extras` fills the FITS header
// cards the record does not hold (instrument, telescope); null leaves
// them out.
inline Result RecoverCapture(const std::string& capture, const fits::HeaderExtras* extras = nullptr) {
    namespace fs = std::filesystem;
    Result res;
    res.capture = capture;
    const std::string jpath = journal::PathFor(capture);
    std::error_code ec;

    if (journal::InUse(jpath)) {
        res.skipped = true;
        res.why = "its journal is open: a recording is still being written";
        return res;
    }
    const journal::Contents jc = journal::Read(jpath);
    if (!jc.ok) { res.skipped = true; res.why = jc.why; return res; }
    if (!fs::exists(capture, ec)) {
        res.skipped = true;
        res.why = "the capture file is not there (moved or deleted); its journal is kept";
        return res;
    }
    const uint64_t size = (uint64_t)fs::file_size(capture, ec);
    if (ec) { res.why = "cannot read the file's size"; return res; }
    uint64_t n = 0;
    ObservationRecord rec = StartRecord(capture, jc.header);
    if (jc.header.format == (uint32_t)journal::Format::AVI) {
        // Phase 147: an AVI's frames sit at places its frame size fixes.
        const avi::Geometry g = avi::MakeGeometry(jc.header.width, jc.header.height);
        if (!g.ok || jc.header.bitDepth != 8 || g.frameBytes != jc.header.frameBytes) {
            res.why = "the AVI's journal does not describe an 8-bit frame this app writes";
            return res;
        }
        {
            unsigned char h[12] = {};
            FILE* f = std::fopen(capture.c_str(), "rb");
            const bool got = f && std::fread(h, 1, sizeof(h), f) == sizeof(h);
            if (f) std::fclose(f);
            if (!got || std::memcmp(h, "RIFF", 4) != 0 || std::memcmp(h + 8, "AVI ", 4) != 0) {
                res.why = "not an AVI file"; return res;
            }
        }
        const uint64_t onDisk = avi::FramesOnDisk(g, size);
        n = std::min<uint64_t>(onDisk, jc.entries.size());
        res.framesCut = (uint32_t)(onDisk > n ? onDisk - n : 0);
        avi::Rate rate;
        if (n) rate = avi::RateFromTicks(jc.entries[0].ticks, jc.entries[n - 1].ticks, n);
        // Cut to the last stamped frame first, so nothing past it is read
        // as a frame; Finish() then writes the indexes after it.
        std::string why;
        FILE* f = detail::CutAndOpen(capture, avi::FramesEnd(g, n), why);
        if (!f) { res.why = why; return res; }
        bool ok = avi::Finish(f, g, n, rate);
        ok = std::fclose(f) == 0 && ok;
        if (ok) {
            std::filesystem::resize_file(capture, avi::FileBytes(g, n), ec);
            ok = !ec;
        }
        if (!ok) { res.why = "writing the finished file failed (disk full?); the journal is kept"; return res; }
    } else {
    const uint64_t fb = jc.header.frameBytes;
    const bool isFits = jc.header.format == (uint32_t)journal::Format::FITS;
    const uint64_t headerBytes = isFits ? (uint64_t)fits::kHeaderBytes : kSerHeaderBytes;
    if (size < headerBytes) { res.why = "the file is shorter than its header"; return res; }

    // SER: the header must be one, of the size the journal says.
    if (!isFits) {
        unsigned char h[kSerHeaderBytes] = {};
        FILE* f = std::fopen(capture.c_str(), "rb");
        const bool got = f && std::fread(h, 1, sizeof(h), f) == sizeof(h);
        if (f) std::fclose(f);
        if (!got || std::memcmp(h, "LUCAM-RECORDER", 14) != 0) { res.why = "not a SER file"; return res; }
        const int32_t w = detail::I32(h + 26), hh = detail::I32(h + 30), d = detail::I32(h + 34);
        if ((uint64_t)w * (uint64_t)hh * (d > 8 ? 2u : 1u) != fb) {
            res.why = "the SER's header and its journal disagree on the frame size";
            return res;
        }
    }

    const uint64_t onDisk = (size - headerBytes) / fb;
    n = std::min<uint64_t>(onDisk, jc.entries.size());
    res.framesCut = (uint32_t)(onDisk > n ? onDisk - n : 0);
    // A run that was closed but not tidied up (a crash after Close and
    // before its records) is exactly its frames plus the trailer or the
    // table: what lies past the frames is that, not frames, so none is cut.
    {
        const uint64_t rowsBytes = n * fits::kTableRowBytes;
        const uint64_t closed = isFits
            ? headerBytes + n * fb + fits::PaddingFor(n * fb) + fits::BuildTableHeader((int64_t)n).size() +
                  rowsBytes + fits::PaddingFor(rowsBytes)
            : headerBytes + n * fb + 8 * n;
        if (n == jc.entries.size() && size == closed) res.framesCut = 0;
    }

    std::string why;
    FILE* f = detail::CutAndOpen(capture, headerBytes + n * fb, why);
    if (!f) { res.why = why; return res; }
    bool ok = true;
    if (!isFits) {
        std::vector<int64_t> stamps(n);
        for (uint64_t i = 0; i < n; ++i) stamps[i] = jc.entries[i].ticks;
        if (n) ok = std::fwrite(stamps.data(), sizeof(int64_t), n, f) == n && ok;
        const int32_t fc = (int32_t)n;
        ok = detail::SeekTo(f, kSerFrameCountOffset) && ok;
        ok = std::fwrite(&fc, sizeof(fc), 1, f) == 1 && ok;
    } else {
        static const uint8_t zeros[fits::kBlockBytes] = {};
        auto pad = [&](size_t k) { ok = (k == 0 || std::fwrite(zeros, 1, k, f) == k) && ok; };
        pad(fits::PaddingFor(n * fb));
        const std::string th = fits::BuildTableHeader((int64_t)n);
        ok = std::fwrite(th.data(), 1, th.size(), f) == th.size() && ok;
        std::vector<uint8_t> rows((size_t)n * fits::kTableRowBytes);
        for (uint64_t i = 0; i < n; ++i)
            fits::PutTableRow(rows.data() + i * fits::kTableRowBytes,
                              fits::MjdFromTicks(jc.entries[i].ticks), jc.entries[i].sharpness);
        if (!rows.empty()) ok = std::fwrite(rows.data(), 1, rows.size(), f) == rows.size() && ok;
        pad(fits::PaddingFor(rows.size()));
        fits::RunTimes t;
        if (n) { t.hasFrames = true; t.firstMidTicks = jc.entries[0].ticks; t.lastMidTicks = jc.entries[n - 1].ticks; }
        ObservationRecord hr = rec;
        hr.width = jc.header.width; hr.height = jc.header.height; hr.bitDepth = jc.header.bitDepth;
        if (hr.colour.empty()) hr.colour = jc.header.bayer ? "RGGB" : "MONO";
        fits::HeaderExtras x = extras ? *extras : fits::HeaderExtras{};
        if (x.software.empty()) x.software = "RadukCapture" + (rec.appVersion.empty() ? std::string() : " " + rec.appVersion);
        const std::string header = fits::BuildHeader(hr, x, t, (int64_t)n);
        ok = !header.empty() && detail::SeekTo(f, 0) &&
             std::fwrite(header.data(), 1, header.size(), f) == header.size() && ok;
    }
    ok = std::fflush(f) == 0 && ok;
    ok = std::fclose(f) == 0 && ok;
    if (!ok) { res.why = "writing the finished file failed (disk full?); the journal is kept"; return res; }
    }   // SER and FITS
    res.frames = (uint32_t)n;

    // The quality sidecar, unless the run got as far as writing its own.
    const std::string qual = QualitySidecarPathFor(capture);
    if (!fs::exists(qual, ec) && n) {
        std::vector<float> scores(n);
        for (uint64_t i = 0; i < n; ++i) scores[i] = jc.entries[i].sharpness;
        res.wroteSidecar = WriteQualitySidecar(capture, (uint32_t)n, scores, SkyAccumulator{},
            "Recovered from the run's journal after the app stopped mid-run; the sky position was not kept");
    }

    // The observation record, unless the run got as far as writing its own
    // for a whole file. One marked "incomplete" (the file did not close
    // whole) is rewritten from itself with the frames now in the file.
    const std::string obsPath = ObservationPathFor(capture);
    if (!fs::exists(obsPath, ec) || rec.ended == "incomplete") {
        const bool hadEnd = rec.ended == "incomplete";   // the run's own end figures stand
        rec.frames = (int)n;
        if (!hadEnd) rec.framesDropped = -1;   // the run's count died with it
        if (n && !hadEnd) {
            const int64_t first = jc.entries[0].ticks, last = jc.entries[n - 1].ticks;
            if (rec.startUnix <= 0) rec.startUnix = UnixFromTicks(first);
            rec.endUnix = UnixFromTicks(last);
            rec.durationSec = (double)(last - first) / 1.0e7;
        }
        rec.ended = "recovered";
        res.recordText = SerializeObservation(rec);
        if (!AtomicWriteText(obsPath, res.recordText)) {
            res.why = "the file is complete, but its observation record could not be written; the journal is kept";
            return res;
        }
        res.wroteRecord = true;
        res.record = rec;
    }

    journal::Remove(capture);
    res.ok = true;
    return res;
}

// Every journal under `folder` (and its subfolders), each run rebuilt.
inline std::vector<Result> RecoverFolder(const std::string& folder,
                                         const fits::HeaderExtras* extras = nullptr) {
    namespace fs = std::filesystem;
    std::vector<Result> out;
    std::error_code ec;
    if (folder.empty() || !fs::is_directory(folder, ec)) return out;
    std::vector<std::string> captures;
    const std::string suffix = journal::kSuffix;
    for (auto it = fs::recursive_directory_iterator(folder, fs::directory_options::skip_permission_denied, ec);
         !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
        if (!it->is_regular_file(ec)) continue;
        const std::string p = it->path().string();
        if (p.size() > suffix.size() && p.compare(p.size() - suffix.size(), suffix.size(), suffix) == 0)
            captures.push_back(p.substr(0, p.size() - suffix.size()));
    }
    for (const auto& c : captures) out.push_back(RecoverCapture(c, extras));
    return out;
}

} // namespace raduk::core::recovery
