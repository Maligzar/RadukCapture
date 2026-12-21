// ============================================================
//  Phase 211: PLANET LOCK on the Moon, against the 8SE emulator
//
//  2026-12-19: five 4K Moon runs with nothing driving the mount, and on
//  the night's data the Moon walks 9' in alt in 23 minutes from its own
//  motion alone. Phase 211 puts that motion into the lock's base rates
//  (CentroidTracker::SetTargetMotion, core/SkyRates.h MovingAxisRatesAt,
//  sky/LunarGeometry.h MoonTopocentricRates) and lets a loss hold them for
//  45 s on the Moon instead of 8 (SetLostGraceMs), because a 4K run's
//  backlog or an alt slip can hide the surface for longer than 8 s.
//
//  The real CentroidTracker against MountEmulator, as tests/tracking_
//  transit.cpp drives it, with the target moving at tonight's topocentric
//  lunar rate:
//    1. LOCKED and centred, with the Moon's motion in the rates;
//    2. held two minutes within 25 px;
//    3. 30 s with no image: still holding, not handed back, and back
//       within 25 px once the image returns;
//    4. the control: the planet grace (8 s) hands a 15 s loss back.
//
//  Real time: about seven minutes.
// ============================================================

#include "TrackingRig.h"
#include "sky/LunarGeometry.h"
#include "sky/SatPass.h"

int main() {
    printf("PLANET LOCK on the Moon (phase 211)\n");
#ifdef _WIN32
    _putenv("RADUK_EMU_NEXSTAR=1");
#else
    setenv("RADUK_EMU_NEXSTAR", "1", 1);
#endif
    Rig r;
    r.m.Connect("COM9");

    const auto& rc = RigConfig::Get();
    raduk::sky::LunarObserver o;
    o.latDeg = rc.siteLatDeg; o.lonDeg = rc.siteLonDeg; o.elevM = rc.siteElevationM; o.set = true;
    double raR = 0, decR = 0;
    const bool ratesOk = raduk::sky::MoonTopocentricRates(raduk::sky::PreciseJdNow(), o, raR, decR);
    char rb[64];
    snprintf(rb, sizeof(rb), "RA %+.3f Dec %+.3f \"/s", raR, decR);
    Check(ratesOk, "tonight's lunar rates", rb);
    // A Moon in the east-south-east at 50 deg, away from the meridian and
    // the zenith, moving at that rate.
    double ra = 0, dec = 0;
    AltAzToRADecNow(50.0, 120.0, ra, dec);
    r.pRA = ra; r.pDec = dec;
    r.raRateAs = raR; r.decRateAs = decR;

    r.m.GoToRADec(r.pRA, r.pDec);
    for (int i = 0; i < 600 && r.m.IsSlewing(); ++i)
        std::this_thread::sleep_for(std::chrono::milliseconds(100));

    bool lostFired = false;
    r.t.SetMount(&r.m);
    r.t.SetFeedForward(true, rc.siteLatDeg);
    r.t.SetTargetMotion(true, raR, decR);   // what main.cpp sets on the Moon
    r.t.SetLostGraceMs(45000);              // rig.ini MoonLostGraceSec default
    r.t.SetReversalHoldSec(3.0f);
    r.t.SetZenithLockoutDeg(87.0f);
    r.t.SetLostCallback([&] { lostFired = true; printf("     lost: handed back\n"); });
    r.t.SetCalibrationCallback([&](bool ok, const std::string& msg) {
        r.calDone = true; r.calOk = ok; r.calMsg = msg;
        printf("     calibration %s: %s\n", ok ? "OK" : "FAILED", msg.c_str());
    });
    r.t.SetAbortCallback([&](const std::string& msg) {
        r.abortMsg = msg; printf("     guiding abandoned: %s\n", msg.c_str());
    });
    r.Start();
    std::this_thread::sleep_for(std::chrono::seconds(2));

    auto hold = [&](int seconds, float& worst) {
        const auto end = clk::now() + std::chrono::seconds(seconds);
        while (clk::now() < end) {
            r.t.Tick();
            if (!r.blind.load()) worst = (std::max)(worst, r.Err());
            if (!r.abortMsg.empty() || r.t.Stage() == AcquisitionStage::Off) break;
            std::this_thread::sleep_for(std::chrono::milliseconds(500));
        }
    };

    printf("  1. lock on a target moving at the Moon's rate\n");
    std::string why;
    Check(r.t.StartAutoAcquire(why), "auto-acquire starts", why);
    const auto st = r.RunUntilLocked(150);
    Check(st == AcquisitionStage::Locked, "reaches LOCKED", AcquisitionStageName(st));
    Check(r.inFrame.load() && r.Err() <= 15.0f, "centred", std::to_string((int)r.Err()) + " px");
    Check(r.t.TargetMotion(), "the Moon's motion is in the rates");

    if (st == AcquisitionStage::Locked) {
        printf("  2. held two minutes\n");
        float worst = 0;
        hold(120, worst);
        Check(r.t.Stage() == AcquisitionStage::Locked && r.abortMsg.empty(), "still LOCKED",
              AcquisitionStageName(r.t.Stage()));
        Check(worst <= 25.0f, "within 25 px throughout", "worst " + std::to_string((int)worst) + " px");

        printf("  3. thirty seconds with no image\n");
        r.blind.store(true);
        float none = 0;
        hold(30, none);
        Check(!lostFired && r.t.Stage() != AcquisitionStage::Off,
              "still holding the rates, not handed back");
        r.blind.store(false);
        float after = 0;
        hold(5, after);   // the guide loop takes the image back
        after = 0;
        hold(30, after);
        Check(r.t.Stage() == AcquisitionStage::Locked, "LOCKED again with the image back",
              AcquisitionStageName(r.t.Stage()));
        Check(r.inFrame.load() && after <= 25.0f, "and within 25 px",
              "worst " + std::to_string((int)after) + " px");

        printf("  4. the control: a planet's 8 s grace hands a 15 s loss back\n");
        r.t.SetLostGraceMs(0);
        r.blind.store(true);
        float dummy = 0;
        hold(15, dummy);
        Check(lostFired, "handed back after 8 s, as for a planet");
        r.blind.store(false);
    }
    r.t.Reset();
    r.Stop();
    r.m.Disconnect();
    printf("\n%s\n", g_fail == 0 ? "ALL CHECKS PASSED" : "SOME CHECKS FAILED");
    return g_fail == 0 ? 0 : 1;
}
