// ============================================================
//  Phase 175.0's owed bench test: PLANET LOCK through a transit
//
//  What lost Saturn on 2026-11-24 at 20:32 was the meridian: the
//  altitude rate falls through zero and changes sign while the azimuth
//  rate peaks. With the lock's base rates from the sky model
//  (LockFeedForward, core/SkyRates.h) the crossing should be a non-event:
//  the base goes through zero on schedule and the loop corrects only what
//  the model gets wrong.
//
//  The real CentroidTracker against MountEmulator (the measured 8SE
//  model), as tests/tracking_emulator.cpp drives it, with a planet placed
//  six sidereal minutes before it transits. Lock, then hold through the
//  crossing and a minute past it:
//    - LOCKED, centred;
//    - the planet crosses the meridian while locked;
//    - no "guiding abandoned", still LOCKED at the end;
//    - within 25 px throughout (the held-lock bound in tracking_emulator).
//  The worst error is also reported in arcseconds against the plan's 2"
//  goal, which is not gated yet: the emulator's seeing and the 8SE
//  model's own error set the floor, and only the sky settles it.
//
//  Real time: about nine minutes.
// ============================================================

#include "TrackingRig.h"

int main() {
    printf("PLANET LOCK through a transit (phase 175.0)\n");
#ifdef _WIN32
    _putenv("RADUK_EMU_NEXSTAR=1");
#else
    setenv("RADUK_EMU_NEXSTAR", "1", 1);
#endif
    Rig r;
    r.m.Connect("COM9");

    // On the meridian now at altitude 45 gives this site's RA for the
    // meridian; six minutes east of it transits six minutes from now.
    double raMer = 0, dec = 0;
    AltAzToRADecNow(45.0, 180.0, raMer, dec);
    r.pRA = raMer + 0.1;
    if (r.pRA >= 24.0) r.pRA -= 24.0;
    r.pDec = dec;

    r.m.GoToRADec(r.pRA, r.pDec);
    for (int i = 0; i < 600 && r.m.IsSlewing(); ++i)
        std::this_thread::sleep_for(std::chrono::milliseconds(100));

    const double lat = RigConfig::Get().siteLatDeg;
    r.t.SetMount(&r.m);
    r.t.SetFeedForward(true, lat);     // what main.cpp sets (LockFeedForward=1)
    r.t.SetReversalHoldSec(3.0f);      // LockReversalHoldSec default
    r.t.SetZenithLockoutDeg(87.0f);    // LockZenithLockoutDeg default
    r.t.SetCalibrationCallback([&](bool ok, const std::string& msg) {
        r.calDone = true; r.calOk = ok; r.calMsg = msg;
        printf("     calibration %s: %s\n", ok ? "OK" : "FAILED", msg.c_str());
    });
    r.t.SetAbortCallback([&](const std::string& msg) {
        r.abortMsg = msg; printf("     guiding abandoned: %s\n", msg.c_str());
    });
    r.Start();
    std::this_thread::sleep_for(std::chrono::seconds(2));

    printf("  1. lock, six minutes before the transit (site latitude %.1f)\n", lat);
    std::string why;
    Check(r.t.StartAutoAcquire(why), "auto-acquire starts", why);
    const auto st = r.RunUntilLocked(150);
    Check(st == AcquisitionStage::Locked, "reaches LOCKED", AcquisitionStageName(st));
    Check(r.inFrame.load() && r.Err() <= 15.0f, "centred", std::to_string((int)r.Err()) + " px");
    Check(r.t.FeedForward(), "base rates from the sky model");

    if (st == AcquisitionStage::Locked) {
        printf("  2. held through the transit and a minute past it\n");
        bool crossed = false;
        float worst = 0;
        int afterS = -1;                       // half-seconds since the crossing
        const auto end = clk::now() + std::chrono::minutes(9);
        double lastAz = -1;
        while (clk::now() < end && afterS < 120) {
            r.t.Tick();
            worst = (std::max)(worst, r.Err());
            double alt = 0, az = 0;
            RADecToAltAzNow(r.pRA, r.pDec, alt, az);
            if (!crossed && lastAz >= 0 && lastAz < 180.0 && az >= 180.0) {
                crossed = true;
                afterS = 0;
                printf("     crossed the meridian at altitude %.2f, error %.1f px\n", alt, r.Err());
            } else if (crossed) {
                ++afterS;
            }
            lastAz = az;
            if (!r.abortMsg.empty() || r.t.Stage() != AcquisitionStage::Locked) break;
            std::this_thread::sleep_for(std::chrono::milliseconds(500));
        }
        const double scale = RigConfig::Get().plateScaleArcsecPx;
        Check(crossed, "the planet crossed the meridian while locked");
        Check(r.abortMsg.empty(), "no guiding abandoned", r.abortMsg);
        Check(r.t.Stage() == AcquisitionStage::Locked, "still LOCKED after the crossing",
              AcquisitionStageName(r.t.Stage()));
        Check(r.inFrame.load() && worst <= 25.0f, "within 25 px throughout",
              "worst " + std::to_string((int)worst) + " px");
        printf("     worst %.1f px = %.1f\" (the plan's goal is under 2\"; not gated, see the header)\n",
               worst, worst * scale);
    }
    r.t.Reset();
    r.Stop();
    r.m.Disconnect();
    printf("\n%s\n", g_fail == 0 ? "ALL CHECKS PASSED" : "SOME CHECKS FAILED");
    return g_fail == 0 ? 0 : 1;
}
