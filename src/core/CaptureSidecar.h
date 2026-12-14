#pragma once
// ============================================================
// CaptureSidecar.h — the files written beside every capture, and how
// they reach the disk
//
// Moved out of CaptureWriter.h (roadmap item 1, 2026-12-13) so the
// recovery of a crashed run (CaptureRecovery.h) can write the same
// quality sidecar without the Windows headers. Pure: the standard
// library and CoreLog only.
//
// AtomicWriteText is the one way a record is written: to <path>.tmp,
// flushed and closed, then renamed over <path>. A crash or a close at
// any instant leaves either the old file whole or the new file whole,
// never a truncated one. The records used to be opened "w" in place, so
// a crash between the truncate and the write left an empty record.
// ============================================================

#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <string>
#include <system_error>
#include <vector>

#include "CoreLog.h"

namespace raduk::core {

// Writes `text` to `path` so that `path` is never seen half-written.
// False, with nothing at `path` changed, on any failure.
inline bool AtomicWriteText(const std::string& path, const std::string& text) {
    namespace fs = std::filesystem;
    const std::string tmp = path + ".tmp";
    FILE* f = nullptr;
#ifdef _MSC_VER
    if (fopen_s(&f, tmp.c_str(), "wb") != 0) f = nullptr;
#else
    f = std::fopen(tmp.c_str(), "wb");
#endif
    if (!f) return false;
    bool ok = text.empty() || std::fwrite(text.data(), 1, text.size(), f) == text.size();
    ok = (std::fflush(f) == 0) && ok;
    ok = (std::fclose(f) == 0) && ok;
    std::error_code ec;
    if (!ok) { fs::remove(tmp, ec); return false; }
    fs::rename(tmp, path, ec);   // replaces: MoveFileEx(REPLACE_EXISTING) on Windows
    if (ec) { fs::remove(tmp, ec); return false; }
    return true;
}

// The sky figures for the observation record (phase 48).
// valid=false when nothing was noted -- no mount, or a run too short
// for a readout tick.
struct SkySummary {
    bool   valid = false;
    double altStart = 0, altEnd = 0, altMin = 0, altMax = 0;
    double azStart = 0, azEnd = 0;
    double airmassMean = 0, airmassMax = 0;
};

// Where the scope was pointing while a run went on. The first and last
// are kept along with the extremes, which is the right granularity --
// a planet's altitude moves a quarter of a degree a minute, so
// per-frame values would be the same number thousands of times.
struct SkyAccumulator {
    bool   seen    = false;
    int    samples = 0;
    double altStart = 0, altEnd = 0, altMin = 0, altMax = 0;
    double azStart  = 0, azEnd  = 0;
    double airmassSum = 0, airmassMax = 0;
    double seeingEnd  = 1.0, dispersion = 0.0;

    void Note(double altitudeDeg, double azimuthDeg, double airmass,
              double seeingFactor, double dispersionArcsec) {
        if (!seen) {
            altStart = altitudeDeg;
            altMin = altMax = altitudeDeg;
            azStart = azimuthDeg;
            seen = true;
        }
        altEnd = altitudeDeg;
        azEnd  = azimuthDeg;
        if (altitudeDeg < altMin) altMin = altitudeDeg;
        if (altitudeDeg > altMax) altMax = altitudeDeg;
        airmassSum += airmass;
        airmassMax  = (airmass > airmassMax) ? airmass : airmassMax;
        seeingEnd   = seeingFactor;
        dispersion  = dispersionArcsec;
        samples++;
    }

    SkySummary Summary() const {
        SkySummary s;
        if (!seen) return s;
        s.valid = true;
        s.altStart = altStart; s.altEnd = altEnd;
        s.altMin   = altMin;   s.altMax = altMax;
        s.azStart  = azStart;  s.azEnd  = azEnd;
        s.airmassMean = (samples > 0) ? airmassSum / samples : 0.0;
        s.airmassMax  = airmassMax;
        return s;
    }

    void Reset() { *this = SkyAccumulator{}; }
};

// <base>.ser -> <base>_quality.txt
inline std::string QualitySidecarPathFor(const std::string& capturePath) {
    std::string q = capturePath;
    const size_t dot = q.rfind('.');
    const size_t slash = q.find_last_of("\\/");
    if (dot != std::string::npos && (slash == std::string::npos || dot > slash)) q.resize(dot);
    return q + "_quality.txt";
}

// The sidecar's text. `recoveredNote`, when not empty, is one comment
// line saying the run was rebuilt after the app stopped mid-write.
inline std::string QualitySidecarText(uint32_t frames, const std::vector<float>& scores,
                                      const SkyAccumulator& sky,
                                      const std::string& recoveredNote = std::string()) {
    // ── Per-frame quality sidecar ─────────────────────────
    // One sharpness score per line, frame order.
    //
    // AutoStakkert does NOT read this. The claim that it did stood
    // here since Phase 11 and is false: AS!4 was tested directly
    // against a recording with this sidecar beside it, and it ran
    // its own BufferAndAnalyze and never opened the file. No
    // external-quality import exists anywhere in the binary, and
    // its accepted inputs are avi/ser/as3/dat and image formats -
    // no .txt input path at all. A single global score could not
    // drive its selection regardless, because AS grades quality
    // per alignment point and each AP stacks a different subset.
    //
    // The file is kept because it is useful HERE: it is a record of
    // how the seeing ran across a capture, and it is what a
    // morning-after review reads to decide which runs are worth
    // stacking. Scores are produced per frame on the writer thread
    // (Phase 76) - before that they were whatever the ~2Hz analyser
    // last happened to emit, repeated across long runs of frames,
    // which could not rank anything.
    //
    // ASCII ONLY: this file is read by text editors and spreadsheets
    // that assume the system codepage, and the UTF-8 em-dash that used
    // to be here showed up as mojibake in every one of them.
    std::string o;
    char b[256];
    o += "# RadukCapture quality scores - sharpness, one per frame\n";
    std::snprintf(b, sizeof(b), "# Frames: %u\n", frames); o += b;
    o += "# Format: one score per line, frame order\n";
    if (!recoveredNote.empty()) o += "# " + recoveredNote + "\n";
    // ── Where the scope was pointing ──────────────────
    //
    // Altitude decides how much atmosphere every frame in this file was
    // shot through, which is the biggest thing separating one run from
    // another on the same night. In the header rather than per frame,
    // because a planet's altitude moves about a quarter of a degree a
    // minute. Comment lines, so the body stays exactly one score per
    // line and anything already reading this file keeps working.
    if (sky.seen) {
        const double meanAir = (sky.samples > 0) ? sky.airmassSum / sky.samples : 0.0;
        o += "#\n# Scope position\n";
        std::snprintf(b, sizeof(b), "#   Altitude:    %.1f deg at start, %.1f at end (range %.1f to %.1f)\n",
                      sky.altStart, sky.altEnd, sky.altMin, sky.altMax); o += b;
        std::snprintf(b, sizeof(b), "#   Azimuth:     %.1f deg at start, %.1f at end\n",
                      sky.azStart, sky.azEnd); o += b;
        std::snprintf(b, sizeof(b), "#   Airmass:     %.3f mean, %.3f worst (1.000 = overhead)\n",
                      meanAir, sky.airmassMax); o += b;
        std::snprintf(b, sizeof(b), "#   Seeing cost: x%.2f vs the zenith (airmass^0.6)\n",
                      sky.seeingEnd); o += b;
        std::snprintf(b, sizeof(b), "#   Dispersion:  %.2f arcsec red-to-blue, uncorrected\n",
                      sky.dispersion); o += b;
        std::snprintf(b, sizeof(b), "#   Window:      %s\n",
                      sky.altMax >= 60.0 ? "PRIME (60 deg or above)"
                    : sky.altMax >= 45.0 ? "GOOD (45-60 deg)"
                    : sky.altMax >= 30.0 ? "MARGINAL (30-45 deg)"
                                          : "POOR (below 30 deg)"); o += b;
        o += "#\n";
    }
    float sum = 0, peak = 0;
    for (float s : scores) {
        std::snprintf(b, sizeof(b), "%.2f\n", s); o += b;
        sum += s;
        if (s > peak) peak = s;
    }
    const float mean = frames > 0 ? sum / frames : 0;
    std::snprintf(b, sizeof(b), "# Mean: %.2f  Peak: %.2f\n", mean, peak); o += b;
    return o;
}

// <base>_quality.txt beside any capture. Written by every format, and
// atomically: a crash mid-write leaves no half a sidecar. False when
// there were scores and the file could not be written.
inline bool WriteQualitySidecar(const std::string& capturePath,
                                uint32_t frames,
                                const std::vector<float>& scores,
                                const SkyAccumulator& sky,
                                const std::string& recoveredNote = std::string()) {
    if (scores.empty()) return true;
    const std::string qualPath = QualitySidecarPathFor(capturePath);
    if (!AtomicWriteText(qualPath, QualitySidecarText(frames, scores, sky, recoveredNote))) {
        raduk::core::CoreLog("[Capture] Could not write the quality file: %s\n", qualPath.c_str());
        return false;
    }
    float sum = 0, peak = 0;
    for (float s : scores) { sum += s; if (s > peak) peak = s; }
    raduk::core::CoreLog("[Capture] Quality file: %s  mean=%.1f peak=%.1f\n",
                         qualPath.c_str(), frames > 0 ? sum / frames : 0.0f, peak);
    return true;
}

} // namespace raduk::core
