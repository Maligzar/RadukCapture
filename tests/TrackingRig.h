#pragma once
// Shared by tests/tracking_emulator.cpp and tests/tracking_transit.cpp
// (phase 175.0's owed bench test): the real CentroidTracker against
// MountEmulator, with the planet's place in the frame computed from where
// the mount points. Nothing faked between them but the camera.
#include "core/MountEmulator.h"
#include "core/CentroidTracker.h"
#include "core/CentroidTracker.cpp"

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <thread>

using namespace raduk::core;
using clk = std::chrono::steady_clock;

static int g_fail = 0;
static void Check(bool ok, const std::string& what, const std::string& detail = "") {
    printf("  [%s] %-58s %s\n", ok ? "PASS" : "FAIL", what.c_str(), detail.c_str());
    fflush(stdout);
    if (!ok) g_fail++;
}

static constexpr uint32_t W = 1280, H = 960;

struct Rig {
    MountEmulator m;
    CentroidTracker t;
    double pRA = 0, pDec = 0;            // the planet, fixed on the sky
    // Phase 211 (tests/tracking_moon.cpp): a target with its own motion,
    // "/s of RA and of Dec from when Start() was called. 0 for a planet.
    double raRateAs = 0, decRateAs = 0;
    clk::time_point t0 = clk::now();
    std::atomic<bool> blind{false};      // true: the camera sees nothing
    void Now(double& ra, double& dec) const {
        const double s = std::chrono::duration<double>(clk::now() - t0).count();
        ra  = pRA + raRateAs * s / 3600.0 / 15.0;
        dec = pDec + decRateAs * s / 3600.0;
    }
    std::atomic<bool> feed{true};
    std::atomic<float> ex{0}, ey{0};     // last error from centre, px
    std::atomic<bool> inFrame{false};
    std::thread feeder;
    std::string calMsg; bool calDone = false, calOk = false;
    std::string abortMsg;

    // Where the planet lands on the sensor, from the mount's axes.
    bool Pixel(float& x, float& y) {
        double aM = 0, zM = 0, aP = 0, zP = 0;
        if (!m.GetAltAz(aM, zM)) return false;
        double ra = 0, dec = 0;
        Now(ra, dec);
        RADecToAltAzNow(ra, dec, aP, zP);
        const double scale = RigConfig::Get().plateScaleArcsecPx;
        const double dx = ShortestTurnDeg(zM, zP) * std::cos(aM * 0.0174533) * 3600.0 / scale;
        const double dy = -(aP - aM) * 3600.0 / scale;
        x = (float)(W * 0.5 + dx); y = (float)(H * 0.5 + dy);
        return x > 0 && x < W && y > 0 && y < H;
    }
    void Start() {
        t0 = clk::now();
        feeder = std::thread([this] {
            while (feed.load()) {
                float x, y;
                const bool ok = Pixel(x, y) && !blind.load();
                inFrame.store(ok);
                if (ok) { t.SubmitCentroid(x, y, W, H); ex.store(x - W * 0.5f); ey.store(y - H * 0.5f); }
                else t.SubmitCentroidLost();
                std::this_thread::sleep_for(std::chrono::milliseconds(200));   // ~5 analyses/s
            }
        });
    }
    void Stop() { feed.store(false); if (feeder.joinable()) feeder.join(); }
    float Err() const { return std::hypot(ex.load(), ey.load()); }

    // Tick the tracker as main.cpp does until LOCKED, failure or timeout.
    AcquisitionStage RunUntilLocked(int timeoutS) {
        const auto end = clk::now() + std::chrono::seconds(timeoutS);
        while (clk::now() < end) {
            t.Tick();
            const auto s = t.Stage();
            if (s == AcquisitionStage::Locked) return s;
            if (calDone && !calOk) return s;
            if (!abortMsg.empty()) return s;
            if (s == AcquisitionStage::Off) return s;
            std::this_thread::sleep_for(std::chrono::milliseconds(500));
        }
        return t.Stage();
    }
};

