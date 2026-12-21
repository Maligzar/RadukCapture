#pragma once
// SolveShotController.h - phase 209.1: POINT SOLVE takes its own frame.
//
// The owner, 2026-12-20, asked "Should POINT SOLVE take its own long-
// exposure frame to solve?": "Build it now". A planet exposure (5 ms) shows
// almost no stars, and stars are what a plate solve matches, so the press
// now:
//   puts the camera on the full sensor, 8-bit, at the solve exposure and
//   gain (rig.ini SolveExposureMs, SolveGain), AE off, guiding held (the
//   mount keeps its last rates; a seconds-long, overexposed planet must not
//   steer it);
//   waits out the frames already in flight (two exposures, plus a second
//   after a format change);
//   takes the first full-sensor frame after that;
//   puts every setting back at once -- frame, bit depth, exposure, gain,
//   AE, guiding -- before ASTAP even starts, so the run loses seconds, not
//   the solve's half minute;
//   hands that frame to the solve.
// Everything is put back on every way out: a solve frame taken, no frame
// in time, the emergency stop, a refusal half way, a camera that refused
// the full sensor.
//
// SolveExposureMs=0 turns it off: POINT SOLVE then solves the live frame
// as it is (phase 209.0).
//
// Pure: the camera, the guider and the solver are hooks, tested on Linux
// (tests/solve_shot.cpp). The camera state is RUN DARKS' own struct, so
// one restore covers both.

#include <cstdint>
#include <cstdio>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "DarkRunController.h"   // DarkCameraState

namespace raduk::app {

struct SolveShotSettings {
    double exposureMs = 2000.0;   // rig.ini SolveExposureMs; 0 = off
    double gain = 350.0;          // rig.ini SolveGain
    int    fullWidth = 0;         // the sensor; 0 = keep the frame size
    int    fullHeight = 0;
};

struct SolveShotHooks {
    std::function<DarkCameraState()> capture;                  // what the camera is set to now
    std::function<bool(int w, int h, int bits)> applyFormat;   // false: the camera refused
    std::function<void(double ms)> setExposure;
    std::function<void(double gain)> setGain;
    std::function<void(bool on)> setAeAuto;
    std::function<void(const DarkCameraState&)> restore;
    std::function<void(bool hold)> holdGuiding;                // true: no corrections, rates kept
    // The solve frame, one byte per pixel, after the camera is put back.
    std::function<void(std::vector<uint8_t>&& mono8, uint32_t w, uint32_t h, double exposureMs)> solve;
    std::function<void(bool warn, const std::string&)> say;    // notification bar and [SOLVE] log
};

class SolveShotController {
public:
    explicit SolveShotController(SolveShotHooks h) : m_h(std::move(h)) {}

    bool Running() const { return m_running; }

    // The press. "" when the shot has started; otherwise the refusal, which
    // has also been said. Nothing is changed on a refusal.
    std::string Start(const SolveShotSettings& s, double now,
                      bool recording, bool autofocusRunning, bool goToInFlight,
                      bool solveRunning) {
        std::string why;
        if (m_running)            why = "a solve frame is already being taken";
        else if (solveRunning)    why = "a solve is already running";
        else if (goToInFlight)    why = "the mount is still slewing; press it again once the GoTo has arrived";
        else if (recording)       why = "a recording is running; the solve frame would change its exposure";
        else if (autofocusRunning) why = "AUTO FOCUS is running";
        else if (!(s.exposureMs > 0)) why = "SolveExposureMs is 0 (off)";
        if (!why.empty()) {
            Say(true, "POINT SOLVE refused: " + why);
            return why;
        }

        m_s = s;
        m_saved = m_h.capture ? m_h.capture() : DarkCameraState{};
        m_running = true;
        if (m_h.holdGuiding) m_h.holdGuiding(true);
        if (m_h.setAeAuto) m_h.setAeAuto(false);

        bool formatChanged = false;
        if (s.fullWidth > 0 && s.fullHeight > 0 &&
            (m_saved.width != s.fullWidth || m_saved.height != s.fullHeight || m_saved.bitDepth != 8)) {
            if (!m_h.applyFormat || !m_h.applyFormat(s.fullWidth, s.fullHeight, 8)) {
                Finish();
                const std::string w = "the camera refused the full sensor";
                Say(true, "POINT SOLVE stopped: " + w + "; your settings are back");
                return w;
            }
            formatChanged = true;
        }
        if (m_h.setGain) m_h.setGain(s.gain);
        if (m_h.setExposure) m_h.setExposure(s.exposureMs);

        const double expS = s.exposureMs / 1000.0;
        m_startedAt = now;
        m_takeAfter = now + 2.0 * expS + 0.3 + (formatChanged ? 1.0 : 0.0);
        m_deadline  = m_takeAfter + 2.0 * expS + 8.0;

        char b[220];
        std::snprintf(b, sizeof(b),
                      "POINT SOLVE: taking a %.1f s frame at gain %.0f on the %s; "
                      "your %dx%d, %.2f ms, gain %.0f come back right after it",
                      expS, s.gain, formatChanged ? "full sensor" : "current frame",
                      m_saved.width, m_saved.height, m_saved.exposureMs, m_saved.gain);
        Say(false, b);
        return {};
    }

    // Every new frame, as the one-byte-per-pixel snapshot. True when this
    // one was taken as the solve frame.
    bool OnFrame(double now, uint32_t w, uint32_t h, const std::vector<uint8_t>& mono8) {
        if (!m_running || now < m_takeAfter) return false;
        if (m_s.fullWidth > 0 && m_s.fullHeight > 0 &&
            ((int)w != m_s.fullWidth || (int)h != m_s.fullHeight))
            return false;                          // a frame from before the format change
        if (mono8.size() != (size_t)w * h || w == 0 || h == 0) return false;
        std::vector<uint8_t> copy = mono8;
        const double expMs = m_s.exposureMs;
        Finish();                                  // the camera goes back before the solve starts
        Say(false, RestoredLine());
        if (m_h.solve) m_h.solve(std::move(copy), w, h, expMs);
        return true;
    }

    // No frame in time.
    void Tick(double now) {
        if (!m_running || now <= m_deadline) return;
        char b[120];
        std::snprintf(b, sizeof(b), "no frame came at %.1f s exposure within %.0f s",
                      m_s.exposureMs / 1000.0, m_deadline - m_startedAt);
        Stop(b);
    }

    // The emergency stop, the camera closing, anything that ends it early.
    void Stop(const std::string& why) {
        if (!m_running) return;
        Finish();
        Say(true, "POINT SOLVE stopped: " + why + "; your settings are back");
    }

private:
    void Finish() {
        m_running = false;
        if (m_h.restore) m_h.restore(m_saved);
        if (m_h.holdGuiding) m_h.holdGuiding(false);
    }
    std::string RestoredLine() const {
        char b[160];
        std::snprintf(b, sizeof(b), "POINT SOLVE: solve frame taken; settings back to %dx%d %d-bit, %.2f ms, gain %.0f",
                      m_saved.width, m_saved.height, m_saved.bitDepth, m_saved.exposureMs, m_saved.gain);
        return b;
    }
    void Say(bool warn, const std::string& s) { if (m_h.say) m_h.say(warn, s); }

    SolveShotHooks    m_h;
    SolveShotSettings m_s;
    DarkCameraState   m_saved;
    bool   m_running = false;
    double m_startedAt = 0.0, m_takeAfter = 0.0, m_deadline = 0.0;
};

} // namespace raduk::app
