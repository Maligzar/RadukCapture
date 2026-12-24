#pragma once
// ============================================================
// SolveFrame.h -- which frame a plate solve may use, and what to
// say when it fails (phase 209.0)
//
// Two problem reports (2026-12-12 and 2026-12-19) said POINT SOLVE
// "seems to be timing out". It was not. The log of the second shows
// ASTAP answering in 0.44 s with "Not enough stars". Three things
// made it look like a hang:
//
//   1. The control panel's POINT SOLVE solved the GoTo window's copy
//      of the frame, and main.cpp refreshed that copy only while the
//      GoTo window was open. On 12-19 it solved a 640x480 frame taken
//      seven minutes earlier, in the middle of the slew to Saturn,
//      with the live frame at 3840x2160. On 12-12 there was no copy
//      at all and nothing ran.
//   2. Every answer -- the refusal, the failure, the success -- went
//      to that window's status line, which was closed.
//   3. A planet exposure (5 ms) shows almost no stars, so even the
//      right frame fails. The status line said solving "works great
//      pointed at Jupiter, Saturn".
//
// This header is the part of the fix that needs no window, so the
// bench can hold it: turning any live frame into the 8-bit mono copy
// ASTAP is given, deciding whether that copy is fit to solve, and
// wording the failure so it says what to change.
//
// No Win32 here: tests/solve_frame.cpp compiles it on any machine.
// ============================================================

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace raduk::sky {

// The frame formats the camera delivers (core::ImageType), restated so
// this header does not pull in the camera interface.
enum class SolvePixels { Mono8, Mono16, Rgb24 };

// One byte per pixel, whatever came in. Before this the snapshot copied
// width x height BYTES whatever the format, so a 16-bit frame gave ASTAP
// the top half of the image with each pixel split in two, and an RGB
// frame a third of it.
//
//  - 8-bit (RAW8 or Y8): copied as is. Bayer stays Bayer; ASTAP reads
//    the mosaic as a grey image, which is what it always did here.
//  - 16-bit: the high byte. The camera left-aligns its ADC bits in the
//    16-bit word, so the high byte is the top eight bits of the signal.
//  - RGB24: the mean of the three channels.
//
// Returns false, and leaves out empty, when the buffer is shorter than
// the format says it must be (a frame cut short is not solved).
inline bool ToMono8(const uint8_t* data, size_t dataBytes, uint32_t w, uint32_t h,
                    SolvePixels px, std::vector<uint8_t>& out) {
    if (!data || w == 0 || h == 0) { out.clear(); return false; }
    const size_t n = (size_t)w * h;
    const size_t bpp = px == SolvePixels::Mono8 ? 1 : px == SolvePixels::Mono16 ? 2 : 3;
    if (dataBytes < n * bpp) { out.clear(); return false; }
    // Called on every frame, 8 MB at full size: keep the buffer, never
    // clear-and-refill it (resize after clear zeroes all of it first).
    if (out.size() != n) out.resize(n);
    switch (px) {
    case SolvePixels::Mono8:
        std::memcpy(out.data(), data, n);
        break;
    case SolvePixels::Mono16:
        for (size_t i = 0; i < n; ++i) out[i] = data[2 * i + 1];   // little-endian high byte
        break;
    case SolvePixels::Rgb24:
        for (size_t i = 0; i < n; ++i)
            out[i] = (uint8_t)(((unsigned)data[3 * i] + data[3 * i + 1] + data[3 * i + 2]) / 3u);
        break;
    }
    return true;
}

// What the solve would be given.
struct SolveFrameState {
    bool     haveFrame = false;
    uint64_t frameMs = 0;          // when the copy was taken (a ms tick)
    uint64_t nowMs = 0;            // the same clock, now
    double   exposureMs = 0;       // the camera's exposure when it was taken
    bool     goToInFlight = false; // a GoTo has been sent and not arrived
    uint64_t slewEndedMs = 0;      // when the last GoTo arrived; 0 = none yet
};

// How old a frame may be. Three seconds at planet speeds; a long
// exposure gets three of its own lengths plus a second, so a 5 s star
// frame is not refused for being one frame old.
inline uint64_t MaxSolveFrameAgeMs(double exposureMs) {
    const double ms = 3.0 * (exposureMs > 0 ? exposureMs : 0.0) + 1000.0;
    return ms > 3000.0 ? (uint64_t)ms : 3000u;
}

// After a GoTo arrives the tube rings for a moment; a frame from that
// second is smeared.
constexpr uint64_t kSolveSettleMs = 1000;

// "" when the frame may be solved; otherwise the sentence to show.
inline std::string SolveFrameRefusal(const SolveFrameState& s) {
    if (s.goToInFlight)
        return "the mount is still slewing; press it again once the GoTo has arrived";
    if (!s.haveFrame)
        return "no frame from the camera yet; start the camera and press it again";
    if (s.nowMs >= s.frameMs && s.nowMs - s.frameMs > MaxSolveFrameAgeMs(s.exposureMs)) {
        char b[160];
        std::snprintf(b, sizeof(b),
                      "the newest frame is %.0f s old; the camera seems to have stopped",
                      (double)(s.nowMs - s.frameMs) / 1000.0);
        return b;
    }
    if (s.slewEndedMs != 0 && s.frameMs < s.slewEndedMs + kSolveSettleMs)
        return "the newest frame was taken while the mount was still moving; press it again in a second";
    return {};
}

// Below this a frame on this rig holds too few stars for ASTAP. It is a
// rule of thumb, not a measurement: an 8" f/10 sees about magnitude 9 in
// a tenth of a second at high gain, and a field 0.12 x 0.21 degrees
// rarely holds the ten such stars ASTAP wants.
constexpr double kSolveMinUsefulExposureMs = 500.0;

// The failure, in words that say what to change. ASTAP's own text
// comes first, as it said it, so the log still matches.
inline std::string DescribeSolveFailure(const std::string& astapError, double exposureMs) {
    std::string s = "POINT SOLVE failed: " + (astapError.empty() ? std::string("no solution") : astapError);
    const bool fewStars = astapError.find("Not enough stars") != std::string::npos ||
                          astapError.find("not enough stars") != std::string::npos ||
                          astapError.find("could not find a solution") != std::string::npos;
    if (fewStars && exposureMs > 0 && exposureMs < kSolveMinUsefulExposureMs) {
        char b[220];
        std::snprintf(b, sizeof(b),
                      " At %.2f ms the camera shows almost no stars. Raise the exposure to a second "
                      "or more, on the full frame, then press it again.", exposureMs);
        s += b;
    } else if (fewStars) {
        s += " Too few stars in the frame: try the full frame, a longer exposure, or a richer field.";
    } else if (astapError.find("timed out") != std::string::npos) {
        s += " The search ran out of time: a wrong focal length or a hint far from the truth does this.";
    }
    return s;
}

// The start line, so the press is answered at once and the log says
// which frame went to ASTAP.
inline std::string DescribeSolveStart(uint32_t w, uint32_t h, uint64_t ageMs, double exposureMs) {
    char b[160];
    std::snprintf(b, sizeof(b), "POINT SOLVE: solving the live %ux%u frame (%.1f s old, %.2f ms)",
                  w, h, (double)ageMs / 1000.0, exposureMs);
    return b;
}

} // namespace raduk::sky
