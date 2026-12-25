// tracking_az_lag: an azimuth axis that lags its motor, said on screen as
// a fault of the mount (phase 219.1, roadmap RC1, from 2026-12-17 and 19).
//
// 2026-12-17: three calibrations in a row failed on "the azimuth axis kept
// moving long after the motor stopped (it lags its motor)", and the bar
// said only "press PLANET LOCK to try again". 2026-12-19: azimuth dragged
// on calibrations that passed, and only the log said so.
//
//   1. The words (AzLagWarning.h): which failures are azimuth lag, the
//      count tonight and its reset, a firmer text on a repeat, and the
//      passing calibration's text.
//   2. The real CentroidTracker against the emulated 8SE whose azimuth
//      base drags: the motor's encoder obeys at once, as the 12-17
//      mount's did, but a change from the steady tracking rate winds the
//      drive up and the base creeps after it at most `cap` "/s. No drag
//      gives no azimuth lag in the calibration; a 4 "/s creep passes and
//      keeps a lag of a few seconds (GuideCalibration::azLagSec); a
//      1.5 "/s creep is still moving when the calibration stops waiting,
//      and fails with the reason AzLagWarning recognises.
#include "TrackingRig.h"
#include "core/AzLagWarning.h"

struct AzRig {
    MountEmulator m;
    std::atomic<double> capAs{0.0};      // the base's creep, "/s; 0 = no drag
    // Feeder thread only: the wind-up between motor and base, arcsec of
    // azimuth, and the steady rate it is measured from.
    double windAs = 0.0, lastZ = 0.0, refRate = 0.0, baseZ = 0.0;
    int    have = 0;
    clk::time_point lastT{}, baseT{};
    CentroidTracker t;
    double pRA = 0, pDec = 0;
    std::atomic<bool> feed{true};
    std::thread feeder;
    std::string calMsg; bool calDone = false, calOk = false;

    bool Pixel(float& x, float& y) {
        double aM = 0, zM = 0, aP = 0, zP = 0;
        if (!m.GetAltAz(aM, zM)) return false;
        // The base, not the encoder, is what the camera sees.
        const auto now = clk::now();
        const double cap = capAs.load();
        if (!(cap > 0.0)) { windAs = 0.0; have = 0; }
        else {
            const double dt = std::chrono::duration<double>(now - lastT).count();
            // The steady rate the app tracks at, over 2 s of encoder
            // travel: one 200 ms interval was too few on a busy CI runner,
            // and a wrong reference wound the base up during plain
            // tracking until it cancelled the calibration's step (#469's
            // CI, 2026-12-25: "an offset barely moved the planet").
            if (have == 0) { baseZ = zM; baseT = now; have = 1; }
            else if (have == 1) {
                const double span = std::chrono::duration<double>(now - baseT).count();
                if (span >= 2.0) { refRate = ShortestTurnDeg(baseZ, zM) * 3600.0 / span; have = 2; }
            } else if (dt > 0.0) {
                const double rate = ShortestTurnDeg(lastZ, zM) * 3600.0 / dt;
                windAs += (rate - refRate) * dt;
                const double creep = (std::min)(std::fabs(windAs) / 0.5, cap) * dt;
                windAs = windAs > 0.0 ? (std::max)(0.0, windAs - creep) : (std::min)(0.0, windAs + creep);
            }
            zM -= windAs / 3600.0;
        }
        lastT = now; lastZ = zM + windAs / 3600.0;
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
                if (Pixel(x, y)) t.SubmitCentroid(x, y, W, H); else t.SubmitCentroidLost();
                std::this_thread::sleep_for(std::chrono::milliseconds(200));
            }
        });
    }
    void Stop() { feed.store(false); if (feeder.joinable()) feeder.join(); }
};

// A fresh GoTo and PLANET LOCK, ticked until the calibration answers.
static bool Calibrate(AzRig& r, double cap) {
    r.t.Reset();
    r.capAs.store(0.0);
    r.m.GoToRADec(r.pRA, r.pDec);
    for (int i = 0; i < 600 && r.m.IsSlewing(); ++i)
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    std::this_thread::sleep_for(std::chrono::seconds(2));
    r.calDone = false; r.calMsg.clear();
    std::string why;
    if (!r.t.StartAutoAcquire(why)) { printf("     could not start: %s\n", why.c_str()); return false; }
    // The drag is felt from the drift windows on, so the setup's own
    // checks (the direction check, the altitude preload: about 7 s) do not
    // leave the base wound up before the step, and the steady rate is the
    // one the app tracks at.
    const auto end = clk::now() + std::chrono::seconds(240);
    clk::time_point calFrom{};
    while (clk::now() < end && !r.calDone) {
        r.t.Tick();
        if (calFrom == clk::time_point{} && r.t.Stage() == AcquisitionStage::Calibrating) calFrom = clk::now();
        if (calFrom != clk::time_point{} && r.capAs.load() == 0.0 && clk::now() - calFrom > std::chrono::seconds(8))
            r.capAs.store(cap);
        std::this_thread::sleep_for(std::chrono::milliseconds(250));
    }
    r.capAs.store(0.0);
    return r.calDone;
}

int main() {
    printf("An azimuth axis that lags its motor, said on screen (phase 219.1)\n");

    printf("  1. the words\n");
    {
        const std::string azWhy = "the azimuth axis kept moving long after the motor stopped (it lags its motor)";
        const std::string altWhy = "the altitude axis kept moving long after the motor stopped (it lags its motor)";
        Check(IsAzLagFailure(azWhy), "the tracker's azimuth-lag reason is recognised");
        Check(!IsAzLagFailure(altWhy) && !IsAzLagFailure("no stable centroid to calibrate against"),
              "an altitude lag or any other failure is not");
        AzLagTally tally;
        const int a = tally.OnFailure(1000.0), b = tally.OnFailure(1300.0), c = tally.OnFailure(1600.0);
        Check(a == 1 && b == 2 && c == 3, "three in a row, as on 12-17, count 1, 2, 3",
              std::to_string(a) + " " + std::to_string(b) + " " + std::to_string(c));
        const int d = tally.OnFailure(1600.0 + kAzLagStreakGapSec + 1.0);
        Check(d == 1, "one more than 30 minutes later starts again", std::to_string(d));
        const std::string first = AzLagFailText(1), again = AzLagFailText(3);
        Check(first.find("clutch") != std::string::npos && first.find("dew strap") != std::string::npos &&
              first.find("balanced") != std::string::npos,
              "the first names the clutch, a dew strap or cable, and balance");
        Check(first.find("PLANET LOCK") != std::string::npos && first.find("will not fix") == std::string::npos,
              "the first still offers a retry");
        Check(again.find("3 times tonight") != std::string::npos && again.find("will not fix") != std::string::npos,
              "a repeat says how many, and that a retry will not fix it");
        Check(!AzLagWorthWarning(0.0f) && !AzLagWorthWarning(1.9f) && AzLagWorthWarning(kCalLagMinSec),
              "a passing calibration is warned from the move-and-wait threshold (2 s)");
        Check(AzLagPassText(3.1f).find("3.1 s") != std::string::npos, "the passing text gives the seconds");
    }

#ifdef _WIN32
    _putenv("RADUK_EMU_NEXSTAR=1");
#else
    setenv("RADUK_EMU_NEXSTAR", "1", 1);
#endif
    AzRig r;
    r.m.Connect("COM9");
    AltAzToRADecNow(30.0, 155.0, r.pRA, r.pDec);
    r.t.SetMount(&r.m);
    r.t.SetQuickRecalibrate(false);   // every lock measures afresh
    r.t.SetCalibrationCallback([&](bool ok, const std::string& msg) {
        r.calDone = true; r.calOk = ok; r.calMsg = msg;
        printf("     calibration %s: %s\n", ok ? "OK" : "FAILED", msg.c_str());
    });
    r.Start();

    printf("  2. the real calibration, emulated 8SE, altitude 30 azimuth 155\n");
    {
        const bool done = Calibrate(r, 0.0);
        const float lag = r.t.Calibration().azLagSec;
        Check(done && r.calOk, "no lag: the calibration passes", r.calMsg.substr(0, 40));
        Check(done && r.calOk && !AzLagWorthWarning(lag), "no lag: nothing to warn about",
              std::to_string(lag) + " s");
    }
    {
        const bool done = Calibrate(r, 4.0);
        const float lag = r.t.Calibration().azLagSec;
        Check(done && r.calOk, "4 \"/s creep: the calibration still passes", r.calMsg.substr(0, 40));
        Check(done && r.calOk && AzLagWorthWarning(lag), "4 \"/s creep: the lag is kept, and warned",
              std::to_string(lag) + " s");
    }
    {
        const bool done = Calibrate(r, 1.5);
        Check(done && !r.calOk, "1.5 \"/s creep: the calibration fails", r.calMsg.substr(0, 40));
        Check(done && IsAzLagFailure(r.calMsg), "1.5 \"/s creep: the reason is the one AzLagWarning knows", r.calMsg);
    }

    r.t.Reset();
    r.Stop();
    printf("\n%s (%d failed)\n", g_fail ? "FAIL" : "PASS", g_fail);
    return g_fail ? 1 : 0;
}
