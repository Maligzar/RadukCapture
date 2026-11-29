// ============================================================
//  Tracking against the emulated mount, as the owner runs it
//
//  The owner's sequence (2026-11-12): GoTo from the map, PLANET LOCK,
//  then reset the centroid and lock again. Driven here end to end: the
//  real CentroidTracker against MountEmulator, with the planet's place
//  in the frame computed from where the mount points. Nothing faked
//  between them but the camera.
//
//  Against the measured 8SE model (RADUK_EMU_NEXSTAR=1), which the
//  app's emulator now runs by default. Two faults found this way:
//  the older RA/Dec model cannot be guided at all (pass "default" to
//  see its calibration fail), and a calibration reused after a GoTo
//  left the planet off centre with nothing correcting it (step 4).
//
//    1. First lock: calibrates, centres, reaches LOCKED.
//    2. Held: within 25 px over 20 s of guiding.
//    3. Reset, then lock again: LOCKED again and centred.
//    4. A new GoTo, then lock: LOCKED and centred, not stuck centring.
//    5. A GoTo while guiding hands the mount back first.
//   Locks 3 and 4 keep the first lock's response and re-measure only the
//   rates (phase 172 finding 11); 5b turns that off and locks in full.
//
//  Real time: about three minutes; progress is printed as it goes.
// ============================================================

#include "TrackingRig.h"   // the rig, shared with tracking_transit

static void RunModel(bool nexstar) {
    printf("\n== %s ==\n", nexstar ? "RADUK_EMU_NEXSTAR=1 (the measured 8SE)" : "default emulator");
#ifdef _WIN32
    _putenv(nexstar ? "RADUK_EMU_NEXSTAR=1" : "RADUK_EMU_NEXSTAR=0");
#else
    setenv("RADUK_EMU_NEXSTAR", nexstar ? "1" : "0", 1);
#endif
    Rig r;
    r.m.Connect("COM9");
    // A planet at altitude 45, due south, now.
    AltAzToRADecNow(45.0, 180.0, r.pRA, r.pDec);
    r.m.GoToRADec(r.pRA, r.pDec);
    for (int i = 0; i < 600 && r.m.IsSlewing(); ++i)
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    r.t.SetMount(&r.m);
    r.t.SetCalibrationCallback([&](bool ok, const std::string& msg) {
        r.calDone = true; r.calOk = ok; r.calMsg = msg;
        printf("     calibration %s: %s\n", ok ? "OK" : "FAILED", msg.c_str());
    });
    r.t.SetAbortCallback([&](const std::string& msg) {
        r.abortMsg = msg; printf("     guiding abandoned: %s\n", msg.c_str());
    });
    r.Start();
    std::this_thread::sleep_for(std::chrono::seconds(2));
    {
        float x, y;
        const bool in = r.Pixel(x, y);
        printf("     after the GoTo: planet at (%.0f, %.0f)%s\n", x, y, in ? "" : " - OUT OF FRAME");
    }

    printf("  1. first lock\n");
    std::string why;
    const bool started = r.t.StartAutoAcquire(why);
    Check(started, "auto-acquire starts", why);
    auto st = r.RunUntilLocked(150);
    Check(st == AcquisitionStage::Locked, "reaches LOCKED", AcquisitionStageName(st));
    Check(r.inFrame.load() && r.Err() <= 15.0f, "centred", std::to_string((int)r.Err()) + " px");

    if (st == AcquisitionStage::Locked) {
        printf("  2. held for 20 s\n");
        float worst = 0;
        for (int i = 0; i < 40; ++i) {
            r.t.Tick();
            worst = (std::max)(worst, r.Err());
            std::this_thread::sleep_for(std::chrono::milliseconds(500));
        }
        Check(r.inFrame.load() && worst <= 25.0f, "stays within 25 px", "worst " + std::to_string((int)worst) + " px");
    }

    printf("  3. reset the centroid, then lock again\n");
    r.t.Reset();
    r.calDone = false; r.abortMsg.clear();
    std::this_thread::sleep_for(std::chrono::seconds(2));
    const bool again = r.t.StartAutoAcquire(why);
    Check(again, "auto-acquire starts again", why);
    st = r.RunUntilLocked(150);
    Check(st == AcquisitionStage::Locked, "reaches LOCKED again", AcquisitionStageName(st));
    Check(r.inFrame.load() && r.Err() <= 15.0f, "centred again", std::to_string((int)r.Err()) + " px");
    // Finding 11: the second lock keeps the first one's response.
    Check(r.calOk && r.calMsg.rfind("quick:", 0) == 0, "the second lock is a quick calibration", r.calMsg);

    printf("  4. a new GoTo from the map, then lock (calibration under 15 min old)\n");
    r.t.Reset();                          // what main.cpp's GoTo-complete does
    r.m.GoToRADec(r.pRA, r.pDec);         // lands with the emulator's 45"/25" error
    for (int i = 0; i < 600 && r.m.IsSlewing(); ++i)
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    std::this_thread::sleep_for(std::chrono::seconds(3));
    printf("     after the GoTo: %d px from centre\n", (int)r.Err());
    r.calDone = false; r.abortMsg.clear();
    const bool third = r.t.StartAutoAcquire(why);
    Check(third, "auto-acquire starts after the GoTo", why);
    st = r.RunUntilLocked(150);
    Check(st == AcquisitionStage::Locked, "reaches LOCKED after the GoTo", AcquisitionStageName(st));
    Check(r.inFrame.load() && r.Err() <= 15.0f, "centred after the GoTo", std::to_string((int)r.Err()) + " px");
    // A GoTo changes the rates, not the geometry: still quick, still centred.
    Check(r.calOk && r.calMsg.rfind("quick:", 0) == 0, "the lock after the GoTo is a quick calibration", r.calMsg);

    if (st == AcquisitionStage::Locked) {
        printf("  5. a GoTo while guiding: the mount is handed back first\n");
        bool lost = false;
        r.t.SetLostCallback([&] { lost = true; });
        r.t.YieldMount("a GoTo started");       // what MountProxy does before every GoTo
        Check(r.m.GetTrackingMode() != IMount::OFF, "the hand control is tracking again",
              IMount::TrackingModeName(r.m.GetTrackingMode()));
        r.t.Tick();
        Check(lost, "the main thread is told to reset");
        r.t.Reset();
    }

    printf("  5b. QuickRecalibrate off: the full calibration, and LOCKED\n");
    {
        r.t.Reset();
        r.t.SetQuickRecalibrate(false);
        r.calDone = false; r.abortMsg.clear();
        std::this_thread::sleep_for(std::chrono::seconds(2));
        const bool full = r.t.StartAutoAcquire(why);
        Check(full, "auto-acquire starts", why);
        const auto fs = r.RunUntilLocked(150);
        Check(fs == AcquisitionStage::Locked, "reaches LOCKED with a full calibration", AcquisitionStageName(fs));
        Check(r.calOk && r.calMsg.rfind("app-driven:", 0) == 0, "the calibration was the full one", r.calMsg);
        r.t.SetQuickRecalibrate(true);
        r.t.Reset();
    }

    printf("  6. a RESET part way through ends the sequence\n");
    {
        // 157.0c: main.cpp calls Tick only while the stage is not Off, so
        // Reset itself must end it; a stale flag kept the wide acquire
        // frame on after Dash's RESET.
        const bool fourth = r.t.StartAutoAcquire(why);
        Check(fourth && r.t.AutoAdvancing(), "auto-acquire starts", why);
        r.t.Reset();
        Check(!r.t.AutoAdvancing(), "Reset ends the auto-acquire sequence");
    }
    r.t.Reset();
    r.Stop();
    r.m.Disconnect();
}

int main(int argc, char** argv) {
    printf("Tracking against the emulated mount\n");
    // The app's emulator runs the measured 8SE (main.cpp, unless
    // RADUK_EMU_NEXSTAR=0), so that is the gate. "default" runs the older
    // RA/Dec model instead, to show why it cannot guide: its first
    // calibration fails, because rate commands move RA and Dec there,
    // not the azimuth and altitude motors guiding drives.
    const std::string only = argc > 1 ? argv[1] : "";
    RunModel(only != "default");
    printf("\n%s\n", g_fail == 0 ? "ALL CHECKS PASSED" : "SOME CHECKS FAILED");
    return g_fail == 0 ? 0 : 1;
}
