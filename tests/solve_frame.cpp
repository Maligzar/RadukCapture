// ============================================================
//  The frame a plate solve is given (phase 209.0)
//
//  Two sky reports said POINT SOLVE "seems to be timing out". The
//  second one's log showed ASTAP answering in under half a second
//  with "Not enough stars" -- about a 640x480 frame taken seven
//  minutes earlier, mid-slew, while the camera streamed 3840x2160.
//  The answer went to a closed window.
//
//  Pinned here, from src/sky/SolveFrame.h:
//
//    1. The copy ASTAP gets is one byte per pixel whatever the camera
//       sends. It used to copy width x height bytes of 16-bit and RGB
//       frames too: half, or a third, of a scrambled image.
//    2. A frame is refused while a GoTo is in flight, in the second
//       after it lands, when the camera has stopped, and when there is
//       none. Each refusal is a sentence that says what to do.
//    3. A long exposure is not refused for being one frame old.
//    4. A failure at a planet exposure says the exposure is the
//       reason, and keeps ASTAP's own words first, as the log had them.
//    5. The start line names the frame's size, so a log shows which
//       frame went to ASTAP. That is the line that would have shown
//       640x480 against a 3840x2160 stream on 2026-12-19.
// ============================================================

#include "sky/SolveFrame.h"

#include <cstdio>
#include <string>
#include <vector>

using namespace raduk::sky;

static int g_fail = 0;
static void Check(bool ok, const char* what) {
    std::printf("[%s] %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) ++g_fail;
}
static bool Has(const std::string& s, const char* part) { return s.find(part) != std::string::npos; }

int main() {
    // ── 1. One byte per pixel ──────────────────────────────────
    {
        std::vector<uint8_t> out;
        const uint8_t raw8[6] = {1, 2, 3, 4, 5, 6};
        Check(ToMono8(raw8, sizeof raw8, 3, 2, SolvePixels::Mono8, out) &&
              out == std::vector<uint8_t>({1, 2, 3, 4, 5, 6}),
              "8-bit: copied as is");

        // Little-endian words 0x1234, 0xABCD, 0x00FF, 0xFF00: high bytes.
        const uint8_t raw16[8] = {0x34, 0x12, 0xCD, 0xAB, 0xFF, 0x00, 0x00, 0xFF};
        Check(ToMono8(raw16, sizeof raw16, 2, 2, SolvePixels::Mono16, out) &&
              out == std::vector<uint8_t>({0x12, 0xAB, 0x00, 0xFF}),
              "16-bit: the high byte of each word, all four pixels");

        const uint8_t rgb[6] = {30, 60, 90, 255, 255, 255};
        Check(ToMono8(rgb, sizeof rgb, 2, 1, SolvePixels::Rgb24, out) &&
              out == std::vector<uint8_t>({60, 255}),
              "RGB24: the mean of the three channels");

        Check(!ToMono8(raw16, 6, 2, 2, SolvePixels::Mono16, out) && out.empty(),
              "a buffer shorter than its format is refused, and nothing is kept");
        Check(!ToMono8(nullptr, 0, 2, 2, SolvePixels::Mono8, out) && out.empty(),
              "no data is refused");

        // The buffer is reused frame to frame: same size, new contents.
        std::vector<uint8_t> keep;
        const uint8_t a[4] = {9, 9, 9, 9}, b[4] = {7, 6, 5, 4};
        ToMono8(a, 4, 2, 2, SolvePixels::Mono8, keep);
        const uint8_t* before = keep.data();
        ToMono8(b, 4, 2, 2, SolvePixels::Mono8, keep);
        Check(keep.data() == before && keep == std::vector<uint8_t>({7, 6, 5, 4}),
              "the next frame of the same size reuses the buffer and replaces every byte");
    }

    // ── 2. Which frame may be solved ───────────────────────────
    SolveFrameState ok;
    ok.haveFrame = true;
    ok.frameMs = 100000;
    ok.nowMs = 100200;
    ok.exposureMs = 5.45;
    Check(SolveFrameRefusal(ok).empty(), "a frame 0.2 s old at 5.45 ms is solved");

    {
        auto s = ok; s.goToInFlight = true;
        const std::string r = SolveFrameRefusal(s);
        Check(Has(r, "still slewing"), "refused while a GoTo is in flight");
    }
    {
        auto s = ok; s.haveFrame = false;
        Check(Has(SolveFrameRefusal(s), "no frame from the camera"), "refused with no frame, and says to start the camera");
    }
    {
        // 2026-12-19: the copy was about seven minutes old.
        auto s = ok; s.nowMs = s.frameMs + 7 * 60 * 1000;
        const std::string r = SolveFrameRefusal(s);
        Check(Has(r, "420 s old"), "a seven-minute-old frame is refused and its age said");
    }
    {
        auto s = ok; s.nowMs = s.frameMs + 3500;
        Check(!SolveFrameRefusal(s).empty(), "3.5 s old at a planet exposure is too old");
    }
    {
        // A star frame of 2 s: 3 x 2 + 1 = 7 s is still fresh.
        auto s = ok; s.exposureMs = 2000; s.nowMs = s.frameMs + 6500;
        Check(SolveFrameRefusal(s).empty(), "a 2 s exposure is not refused at 6.5 s old");
        s.nowMs = s.frameMs + 7500;
        Check(!SolveFrameRefusal(s).empty(), "but is at 7.5 s");
    }
    {
        // The GoTo landed at 99.5 s; the frame at 100.0 s is in the settle.
        auto s = ok; s.slewEndedMs = 99500;
        Check(Has(SolveFrameRefusal(s), "still moving"), "a frame from the second after a GoTo lands is refused");
        s.frameMs = 100600; s.nowMs = 100700;
        Check(SolveFrameRefusal(s).empty(), "the frame after the settle is solved");
    }
    Check(MaxSolveFrameAgeMs(0) == 3000 && MaxSolveFrameAgeMs(5.45) == 3000 &&
          MaxSolveFrameAgeMs(1000) == 4000, "the age limit: 3 s, or 3 exposures and a second");

    // ── 3. What a failure says ─────────────────────────────────
    {
        const std::string f = DescribeSolveFailure("Not enough stars.", 5.45);
        Check(f.rfind("POINT SOLVE failed: Not enough stars.", 0) == 0, "ASTAP's words come first");
        Check(Has(f, "5.45 ms") && Has(f, "a second"), "at a planet exposure it names the exposure and what to raise it to");
    }
    {
        const std::string f = DescribeSolveFailure("Not enough stars.", 2000);
        Check(!Has(f, "ms the camera") && Has(f, "Too few stars"), "at 2 s it does not blame the exposure");
    }
    {
        const std::string f = DescribeSolveFailure("ASTAP timed out after 30s (killed)", 2000);
        Check(Has(f, "ran out of time"), "a real timeout is called one");
    }
    Check(DescribeSolveFailure("", 0) == "POINT SOLVE failed: no solution", "an empty error still says something");

    // ── 4. The start line names the frame ──────────────────────
    {
        const std::string s = DescribeSolveStart(3840, 2160, 200, 5.45);
        Check(Has(s, "3840x2160") && Has(s, "0.2 s old") && Has(s, "5.45 ms"),
              "the start line has the frame's size, age and exposure");
    }

    std::printf("%s: %d failure(s)\n", g_fail ? "FAILED" : "ALL PASSED", g_fail);
    return g_fail ? 1 : 0;
}
