// ============================================================
//  POINT SOLVE's own frame (phase 209.1)
//
//  The owner chose "Build it now" (2026-12-20): a press takes one long
//  exposure on the full sensor, solves it, and puts his exposure, gain
//  and frame size back, on failure or a stop too. A planet exposure
//  shows almost no stars; this is how a solve gets some.
//
//  Pinned here, from src/app/SolveShotController.h, against a fake
//  camera that remembers every setting it is given:
//
//    1. The shot: full sensor, 8-bit, solve exposure and gain, AE off,
//       guiding held; frames in flight are skipped; the first full-size
//       frame after the settle is taken.
//    2. The camera is put back BEFORE the solve is handed the frame, so
//       a run loses seconds, not the solve's half minute.
//    3. Every way out puts it all back and releases guiding: a frame
//       taken, no frame in time, a stop, a camera refusing the format.
//    4. Refusals change nothing: recording, autofocus, a slew, a solve
//       already running, a shot already running, SolveExposureMs=0.
// ============================================================

#include "app/SolveShotController.h"

#include <cstdio>
#include <string>
#include <vector>

using namespace raduk::app;

static int g_fail = 0;
static void Check(bool ok, const char* what) {
    std::printf("[%s] %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) ++g_fail;
}
static bool Has(const std::string& s, const char* p) { return s.find(p) != std::string::npos; }

struct FakeRig {
    DarkCameraState cam{640, 480, 8, 5.45, 263, true, true};
    bool guidingHeld = false;
    bool refuseFormat = false;
    int formatCalls = 0, restores = 0;
    std::vector<std::string> said;
    bool solved = false, cameraBackWhenSolved = false;
    uint32_t solvedW = 0, solvedH = 0;
    double solvedExp = 0;
    std::vector<uint8_t> solvedPixels;

    SolveShotHooks Hooks() {
        SolveShotHooks h;
        h.capture = [this] { return cam; };
        h.applyFormat = [this](int w, int ht, int bits) {
            ++formatCalls;
            if (refuseFormat) return false;
            cam.width = w; cam.height = ht; cam.bitDepth = bits; return true;
        };
        h.setExposure = [this](double ms) { cam.exposureMs = ms; };
        h.setGain = [this](double g) { cam.gain = g; };
        h.setAeAuto = [this](bool on) { cam.aeEnabled = on; cam.aeAuto = on; };
        h.restore = [this](const DarkCameraState& s) { cam = s; ++restores; };
        h.holdGuiding = [this](bool hold) { guidingHeld = hold; };
        h.solve = [this](std::vector<uint8_t>&& px, uint32_t w, uint32_t ht, double exp) {
            solved = true; solvedW = w; solvedH = ht; solvedExp = exp; solvedPixels = px;
            cameraBackWhenSolved = cam.width == 640 && cam.height == 480 &&
                                   cam.exposureMs == 5.45 && cam.gain == 263 && cam.aeAuto && !guidingHeld;
        };
        h.say = [this](bool, const std::string& s) { said.push_back(s); };
        return h;
    }
    bool Back() const {
        return cam.width == 640 && cam.height == 480 && cam.bitDepth == 8 &&
               cam.exposureMs == 5.45 && cam.gain == 263 && cam.aeEnabled && cam.aeAuto && !guidingHeld;
    }
};

static SolveShotSettings Full() {
    SolveShotSettings s;
    s.exposureMs = 2000; s.gain = 350; s.fullWidth = 3840; s.fullHeight = 2160;
    return s;
}

int main() {
    // ── 1 and 2. The shot, then the camera back, then the solve ─
    {
        FakeRig r;
        SolveShotController c(r.Hooks());
        const std::string why = c.Start(Full(), 100.0, false, false, false, false);
        Check(why.empty() && c.Running(), "the press starts the shot");
        Check(r.cam.width == 3840 && r.cam.height == 2160 && r.cam.bitDepth == 8,
              "the camera is on the full sensor, 8-bit");
        Check(r.cam.exposureMs == 2000 && r.cam.gain == 350 && !r.cam.aeAuto,
              "at the solve exposure and gain, AE off");
        Check(r.guidingHeld, "guiding is held for the shot");
        Check(!r.said.empty() && Has(r.said.back(), "2.0 s frame") && Has(r.said.back(), "640x480"),
              "the start line names the shot and the settings that come back");

        std::vector<uint8_t> big(3840u * 2160u, 7), small(640u * 480u, 1);
        // Settle: 2 x 2 s + 0.3 + 1 (format change) = 5.3 s.
        Check(!c.OnFrame(103.0, 3840, 2160, big), "a frame in the settle is skipped");
        Check(!c.OnFrame(106.0, 640, 480, small), "a frame of the old size is skipped");
        Check(c.Running(), "still waiting");
        Check(c.OnFrame(106.0, 3840, 2160, big), "the first full frame after the settle is taken");
        Check(!c.Running(), "the shot is over");
        Check(r.Back(), "every setting is back: 640x480 8-bit, 5.45 ms, gain 263, AE auto, guiding released");
        Check(r.solved && r.solvedW == 3840 && r.solvedH == 2160 && r.solvedExp == 2000 &&
              r.solvedPixels.size() == big.size() && r.solvedPixels[0] == 7,
              "the solve gets the full frame at its exposure");
        Check(r.cameraBackWhenSolved, "the camera was put back before the solve was handed the frame");
        Check(Has(r.said.back(), "settings back to 640x480"), "it says the settings are back");
    }

    // Already on the full sensor at 8 bits: no format change, a shorter settle.
    {
        FakeRig r;
        r.cam.width = 3840; r.cam.height = 2160;
        SolveShotController c(r.Hooks());
        c.Start(Full(), 0.0, false, false, false, false);
        Check(r.formatCalls == 0, "no format change when already on the full sensor");
        std::vector<uint8_t> big(3840u * 2160u, 9);
        Check(!c.OnFrame(4.2, 3840, 2160, big) && c.OnFrame(4.4, 3840, 2160, big),
              "the settle is two exposures and 0.3 s without a format change");
    }

    // ── 3. Every way out puts it back ──────────────────────────
    {
        FakeRig r;
        SolveShotController c(r.Hooks());
        c.Start(Full(), 0.0, false, false, false, false);
        c.Tick(10.0);
        Check(c.Running(), "no timeout inside the wait");
        c.Tick(17.4);   // 5.3 + 4 + 8 = 17.3
        Check(!c.Running() && r.Back() && !r.solved, "no frame in time: stopped, settings back, nothing solved");
        Check(Has(r.said.back(), "no frame came") && Has(r.said.back(), "settings are back"),
              "the timeout is said, with the settings back");
    }
    {
        FakeRig r;
        SolveShotController c(r.Hooks());
        c.Start(Full(), 0.0, false, false, false, false);
        c.Stop("emergency stop");
        Check(!c.Running() && r.Back() && Has(r.said.back(), "emergency stop"), "a stop puts it all back");
        c.Stop("again");
        Check(r.restores == 1, "a second stop does nothing");
    }
    {
        FakeRig r;
        r.refuseFormat = true;
        SolveShotController c(r.Hooks());
        const std::string why = c.Start(Full(), 0.0, false, false, false, false);
        Check(!why.empty() && !c.Running() && r.Back(), "a camera refusing the full sensor: stopped, settings back");
    }

    // ── 4. Refusals change nothing ─────────────────────────────
    {
        struct Case { bool rec, af, slew, solving; const char* word; const char* name; };
        const Case cases[] = {
            {true,  false, false, false, "recording", "refused while recording"},
            {false, true,  false, false, "AUTO FOCUS", "refused while autofocus runs"},
            {false, false, true,  false, "slewing", "refused while a GoTo is in flight"},
            {false, false, false, true,  "already running", "refused while a solve runs"},
        };
        for (const auto& k : cases) {
            FakeRig r;
            SolveShotController c(r.Hooks());
            const std::string why = c.Start(Full(), 0.0, k.rec, k.af, k.slew, k.solving);
            Check(Has(why, k.word) && !c.Running() && r.Back() && r.restores == 0 && !r.guidingHeld, k.name);
        }
        FakeRig r;
        SolveShotController c(r.Hooks());
        auto s = Full(); s.exposureMs = 0;
        Check(!c.Start(s, 0.0, false, false, false, false).empty() && r.Back(), "SolveExposureMs=0 is refused here");
        c.Start(Full(), 0.0, false, false, false, false);
        Check(Has(c.Start(Full(), 1.0, false, false, false, false), "already being taken"),
              "a second press during the shot is refused");
        Check(c.Running(), "and the first shot carries on");
    }

    std::printf("%s: %d failure(s)\n", g_fail ? "FAILED" : "ALL PASSED", g_fail);
    return g_fail ? 1 : 0;
}
