// tracking_alt_lag: the real CentroidTracker against the emulated 8SE
// (NexStar semantics) whose altitude motor turns slower than it is told
// (phase 218.0, from 2026-12-20, 03:40 AM).
//
// That night the app commanded about +7.5 "/s on altitude and the mount's
// own altitude reading slowed to 3.6 "/s; the lock was abandoned 51 s
// later and its calibration discarded. Here the emulator's altitude motor
// is given a share of each rate command, so its encoder (what GetAltAz
// reports in NexStar mode) shows the shortfall as the real one did.
//
//   1. Lock on a planet at 65 deg, azimuth 155 (where Jupiter was).
//   2. The altitude motor drops to 55% of its command for 90 s: with the
//      catch-up off, the planet runs away or the lock is abandoned; with it
//      on, the lock holds.
//   3. A near stall (15%): the lock is lost, says the motor fell behind,
//      keeps its calibration, and ResumeKeptLock takes the planet back
//      with no calibration moves once the motor is well.
//   4. A jog in the middle of the setup measurement pauses it; the lock
//      still reaches LOCKED with no "calibration failed".
#include "TrackingRig.h"

class LaggyMount : public MountEmulator {
public:
    std::atomic<double> altShare{1.0};
    bool SlewVariable(int axis, int direction, double arcsecPerSec) override {
        if (axis == 1) arcsecPerSec *= altShare.load();
        return MountEmulator::SlewVariable(axis, direction, arcsecPerSec);
    }
};

struct LagRig {
    LaggyMount m;
    CentroidTracker t;
    double pRA = 0, pDec = 0;
    std::atomic<bool> feed{true};
    std::atomic<float> ex{0}, ey{0};
    std::atomic<bool> inFrame{false};
    std::thread feeder;
    std::string calMsg; bool calDone = false, calOk = false; int calFails = 0;
    std::string abortMsg;

    bool Pixel(float& x, float& y) {
        double aM = 0, zM = 0, aP = 0, zP = 0;
        if (!m.GetAltAz(aM, zM)) return false;
        RADecToAltAzNow(pRA, pDec, aP, zP);
        const double scale = RigConfig::Get().plateScaleArcsecPx;
        const double dx = ShortestTurnDeg(zM, zP) * std::cos(aM * 0.0174533) * 3600.0 / scale;
        const double dy = -(aP - aM) * 3600.0 / scale;
        x = (float)(W * 0.5 + dx); y = (float)(H * 0.5 + dy);
        return x > 0 && x < W && y > 0 && y < H;
    }
    void Start() {
        feeder = std::thread([this] {
            while (feed.load()) {
                float x, y;
                const bool ok = Pixel(x, y);
                inFrame.store(ok);
                if (ok) { t.SubmitCentroid(x, y, W, H); ex.store(x - W * 0.5f); ey.store(y - H * 0.5f); }
                else t.SubmitCentroidLost();
                std::this_thread::sleep_for(std::chrono::milliseconds(200));
            }
        });
    }
    void Stop() { feed.store(false); if (feeder.joinable()) feeder.join(); }
    float Err() const { return std::hypot(ex.load(), ey.load()); }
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
    // Ticks for secs; returns the worst error, or -1 if abandoned.
    float Hold(int secs) {
        float worst = 0;
        for (int i = 0; i < secs * 2; ++i) {
            t.Tick();
            if (!abortMsg.empty()) return -1.0f;
            worst = (std::max)(worst, inFrame.load() ? Err() : 9999.0f);
            std::this_thread::sleep_for(std::chrono::milliseconds(500));
        }
        return worst;
    }
};

static AcquisitionStage LockFresh(LagRig& r) {
    r.t.Reset();
    r.m.altShare.store(1.0);
    r.m.GoToRADec(r.pRA, r.pDec);
    for (int i = 0; i < 600 && r.m.IsSlewing(); ++i)
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    std::this_thread::sleep_for(std::chrono::seconds(2));
    r.calDone = false; r.abortMsg.clear();
    std::string why;
    if (!r.t.StartAutoAcquire(why)) { printf("     could not start: %s\n", why.c_str()); return r.t.Stage(); }
    return r.RunUntilLocked(180);
}

int main() {
    printf("PLANET LOCK with an altitude motor that falls behind (emulated 8SE)\n");
#ifdef _WIN32
    _putenv("RADUK_EMU_NEXSTAR=1");
#else
    setenv("RADUK_EMU_NEXSTAR", "1", 1);
#endif
    LagRig r;
    r.m.Connect("COM9");
    AltAzToRADecNow(65.0, 155.0, r.pRA, r.pDec);
    r.t.SetMount(&r.m);
    r.t.SetCalibrationCallback([&](bool ok, const std::string& msg) {
        r.calDone = true; r.calOk = ok; r.calMsg = msg; if (!ok) ++r.calFails;
        printf("     calibration %s: %s\n", ok ? "OK" : "FAILED", msg.c_str());
    });
    r.t.SetAbortCallback([&](const std::string& msg) {
        r.abortMsg = msg; printf("     guiding abandoned: %s\n", msg.c_str());
    });
    r.Start();

    printf("  1. lock at altitude 65, azimuth 155\n");
    auto st = LockFresh(r);
    Check(st == AcquisitionStage::Locked, "reaches LOCKED", AcquisitionStageName(st));

    printf("  2. the altitude motor at 55%% of its command for 75 s\n");
    for (int on = 0; on <= 1; ++on) {
        r.t.SetAltCatchup(on != 0);
        if (r.t.Stage() != AcquisitionStage::Locked) st = LockFresh(r);
        if (st != AcquisitionStage::Locked) { Check(false, "locked before the shortfall", AcquisitionStageName(st)); continue; }
        r.Hold(15);
        r.abortMsg.clear();
        r.m.altShare.store(0.55);
        const float worst = r.Hold(75);
        r.m.altShare.store(1.0);
        char b[120];
        std::snprintf(b, sizeof b, "%s, worst %.0f px", worst < 0 ? "abandoned" : "held", worst < 0 ? 0.0f : worst);
        if (!on) Check(worst < 0 || worst > 60.0f, "catch-up off: lost or far off centre (the law before)", b);
        else     Check(worst >= 0 && worst <= 60.0f, "catch-up on: held within 60 px", b);
    }
    r.t.SetAltCatchup(true);

    printf("  3. a near stall (15%%): lost, calibration kept, resumed\n");
    {
        if (r.t.Stage() != AcquisitionStage::Locked) st = LockFresh(r);
        Check(st == AcquisitionStage::Locked, "locked before the stall", AcquisitionStageName(st));
        r.Hold(10);
        r.abortMsg.clear();
        r.m.altShare.store(0.15);
        const float w = r.Hold(150);
        Check(w < 0, "the lock is given up", r.abortMsg);
        Check(r.abortMsg.find("altitude motor fell behind") != std::string::npos && r.t.LastAbortKeptCalibration(),
              "it says the motor fell behind, and keeps the calibration", "");
        r.m.altShare.store(1.0);
        r.t.Tick();
        std::this_thread::sleep_for(std::chrono::seconds(3));
        if (!r.inFrame.load()) {
            // Put the planet back in view, as a widened frame or LOCATE would.
            r.m.GoToRADec(r.pRA, r.pDec);
            for (int i = 0; i < 600 && r.m.IsSlewing(); ++i)
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
            std::this_thread::sleep_for(std::chrono::seconds(2));
        }
        std::string why;
        const int fails = r.calFails;
        r.calDone = false; r.abortMsg.clear();
        const bool resumed = r.t.ResumeKeptLock(why);
        Check(resumed, "ResumeKeptLock takes the axes again", why);
        const auto rs = r.RunUntilLocked(90);
        Check(rs == AcquisitionStage::Locked && !r.calDone && r.calFails == fails,
              "LOCKED again with no calibration", AcquisitionStageName(rs));
    }

    printf("  4. a jog during the setup measurement\n");
    {
        r.t.Reset();
        std::this_thread::sleep_for(std::chrono::seconds(2));
        r.t.SetQuickRecalibrate(false);
        r.calDone = false; r.abortMsg.clear();
        const int fails = r.calFails;
        std::string why;
        const bool go = r.t.StartAutoAcquire(why);
        Check(go, "auto-acquire starts", why);
        for (int i = 0; i < 60 && r.t.Stage() != AcquisitionStage::Calibrating; ++i) {
            r.t.Tick();
            std::this_thread::sleep_for(std::chrono::milliseconds(250));
        }
        std::this_thread::sleep_for(std::chrono::seconds(4));
        r.t.SuspendCorrections();
        r.m.SlewFixed(0, 0, 2);   // 15 "/s for a second: about 74 px, still well inside the frame
        std::this_thread::sleep_for(std::chrono::milliseconds(1000));
        r.m.StopSlew(0);
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
        r.t.ResumeCorrections();
        const auto js = r.RunUntilLocked(240);
        Check(r.t.CalibrationPauses() >= 1, "the jog paused the measurement", std::to_string(r.t.CalibrationPauses()));
        Check(r.calFails == fails, "no calibration failure from the jog", r.calMsg);
        Check(js == AcquisitionStage::Locked, "reaches LOCKED after the paused measurement", AcquisitionStageName(js));
        r.t.SetQuickRecalibrate(true);
    }

    r.t.Reset();
    r.Stop();
    r.m.Disconnect();
    printf("\n%s\n", g_fail == 0 ? "ALL CHECKS PASSED" : "SOME CHECKS FAILED");
    return g_fail == 0 ? 0 : 1;
}
