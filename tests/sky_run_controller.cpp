// ============================================================
//  Phase 156.2a: the unattended run, carried out (app/SkyRunController.h)
//
//  A simulated rig stands in for the mount, the tracker, the camera and
//  the sky, so whole nights run headless:
//    1. Pre-flight on the rig: refused with every reason, nothing moved.
//    2. It waits for the dark window, and starts when the Sun goes below it.
//    3. A good night: the tracking group passes (box change held, re-centred
//       after a jog, calibration stayed in the box and refused at an edge),
//       groups not built yet are not-available (never failed), it parks and
//       writes results.json.
//    4. Each way the tracking group can fail, said with its item.
//    5. Clouds hold the run and the group starts again when it clears; a
//       stall, the dark window's end and STOP each park at once.
//    6. The box sizes come from the camera's own size (phase 149).
// ============================================================

#include "app/SkyRunController.h"
#include "core/SelfTest.h"
#include "core/MiniJson.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

using namespace raduk::app;
namespace sr = raduk::core::skyrun;
using raduk::json::JVal;

static int g_fail = 0;
static void Check(bool ok, const std::string& what, const std::string& detail = "") {
    printf("  [%s] %-62s %s\n", ok ? "PASS" : "FAIL", what.c_str(), detail.c_str());
    if (!ok) g_fail++;
}

// The simulated rig. Time is advanced by the test; each property is a
// knob a scenario turns.
struct Rig {
    double now = 0;
    // the night
    bool   siteSet = true, horizonSet = true, slewSet = true, aligned = true, parkSet = true;
    double sunAlt = -15;            // degrees; a scenario can make it rise
    double sunriseAt = 1e9;         // the Sun crosses -10 at this time
    int    sensorW = 3840, sensorH = 2160;
    // the mount and tracker
    double slewEnds = -1, slewTakes = 30;
    bool   slewForever = false;
    double lockAt = -1, lockTakes = 40;
    bool   lockNever = false, dropLockAtBox = false;
    std::vector<std::pair<int, int>> boxes;
    double jogAt = -1, recentreTakes = 12;
    bool   neverRecentre = false, abandonAfterJog = false;
    bool   nearEdge = false, edgeCalibrates = false, smallBoxNotBack = false, smallBoxCalFails = false;
    std::string edgeRefusal = "the planet is near the edge of the frame (3100, 300 of 3840x2160) and calibration moves it a few hundred pixels - centre it roughly, then press again";
    int    calSeq = 0;           // one per calibration result
    bool   calOk = false;
    std::string calMsg;
    double calAt = -1;           // when the pending result arrives
    bool   calPendingOk = false;
    std::string calPendingMsg;
    int    boxW = 0, boxH = 0;   // the box last set
    // 156.2b: the focuser, autofocus, recording and the camera
    int    focusPos = 10000, bestFocus = 10000, afCount = 0;
    double moveEnds = -1;
    bool   focuserRefuses = false, afFails = false, afNeverEnds = false;
    double afAt = -1; bool afPendingOk = false; int afPendingPos = 0;
    int    afSeq = 0; bool afOk = false; int afPos = 0; std::string afMsg;
    double recEnds = -1, recLen = 0; bool recStopped = false, recNeverStarts = false;
    int    recSeq = 0, recCount = 0, recStops = 0;
    RecordingOutcome recOut;
    uint64_t throughputUnexplained = 0;
    double fps = 98, expectedFps = 100;
    int    exposureUs = 4000, gain = 300, saves = 0, restores = 0;
    std::vector<std::pair<int, int>> ladder;   // (exposure us, gain) each recording started at
    // 195.2: the self-test's own tests
    double stopMs = 20, loopGap = 40, flushTakes = 10, flushEnds = -1, recStartAt = -1;
    bool   aeOn = false, aeNever = false, alignRefuses = false, lockNeverAfterAlign = false, dropAfterAlign = false;
    bool   viewHeld = true, seeingStuck = false, seeingNone = false;
    double aeOnAt = -1, aeTakes = 10;
    int    alignCount = 0, eafMoves = 0, eafDropAt = -1, eafShortAt = -1;
    // phase 183: the live stack and the replay
    int    stackDepth = 0, stackSharpen = 0, stackSets = 0, stackFillsBy = 1;   // frames admitted per tick
    double stackOn = -1, liveScore = 0.10, stackScore = 0.13;
    bool   stackSaveFails = false, replayFails = false;
    std::string replayedFile;
    double replayDoneAt = -1;
    // the sky and the devices
    bool   cloudy = false;
    std::string stalled;
    bool   parkCalled = false;
    double parkedAt = -1;
    std::string results;
    std::vector<std::string> log;

    SkyRunHooks Hooks() {
        SkyRunHooks h;
        h.preflight = [this](sr::PreFlightIn& p) {
            p.siteSet = siteSet;
            std::string w;
            if (horizonSet) sr::ParseHorizon("0:15", p.limits.horizon, w);
            if (slewSet) sr::ParseSlewBounds("85", "0..360", p.limits, w);
            if (parkSet) sr::ParsePark("0:5", p.park, w);
            p.mountConnected = true; p.mountAligned = aligned; p.cameraOk = true;
            p.freeGB = 200; p.plannedGB = 10;
        };
        h.sunAltDeg = [this] { return now >= sunriseAt ? -5.0 : sunAlt; };
        h.targets = [] {
            sr::Target t; t.name = "Saturn"; t.type = "planet"; t.altDeg = 40; t.azDeg = 180; t.setsInMin = 200;
            return std::vector<sr::Target>{t};
        };
        h.devices = [] { return (unsigned)(sr::kCamera | sr::kFocuser | sr::kMount); };
        h.sensorSize = [this](int& w, int& hh) { w = sensorW; hh = sensorH; };
        h.cloudy = [this] { return cloudy; };
        h.stalled = [this] { return stalled; };
        h.gotoTarget = [this](const sr::Target&, std::string&) { slewEnds = now + slewTakes; return true; };
        h.slewing = [this] { return slewForever || (slewEnds >= 0 && now < slewEnds); };
        // Every acquire calibrates afresh; near an edge calibration refuses
        // and the lock never comes.
        h.startLock = [this](std::string&) {
            lockAt = now + lockTakes;
            calAt = now + lockTakes / 2;
            const bool small = boxW > 0 && boxW < sensorW;
            calPendingOk = !(nearEdge && !edgeCalibrates) && !(small && smallBoxCalFails);
            calPendingMsg = calPendingOk ? "calibrated" : (nearEdge ? edgeRefusal : std::string("no stable centroid to calibrate against"));
            if (!calPendingOk) lockAt = 1e18;
            if (alignCount > 0 && lockNeverAfterAlign) lockAt = 1e18;
            return true;
        };
        h.resetTracker = [this] { lockAt = -1; };
        h.lastCalibration = [this](int& seq, bool& ok, std::string& msg) {
            if (calAt >= 0 && now >= calAt) { calSeq++; calOk = calPendingOk; calMsg = calPendingMsg; calAt = -1; }
            seq = calSeq; ok = calOk; msg = calMsg;
        };
        // Acquiring widens to the whole sensor; once locked the box set
        // before comes back (157.0c).
        h.boxNow = [this](int& w, int& hh) {
            const bool locked = lockAt >= 0 && now >= lockAt;
            if (!locked || smallBoxNotBack) { w = sensorW; hh = sensorH; return; }
            w = boxW; hh = boxH;
        };
        h.lockState = [this] {
            if (lockNever || lockAt < 0 || now < lockAt) return LockState::Acquiring;
            if (dropLockAtBox && boxes.size() >= 3) return LockState::Acquiring;
            if (abandonAfterJog && jogAt >= 0) return LockState::Acquiring;
            if (dropAfterAlign && alignCount > 0 && now - lockAt > 30) return LockState::Acquiring;
            return LockState::Locked;
        };
        h.setBox = [this](int w, int hh) { boxes.push_back({w, hh}); boxW = w; boxH = hh; return true; };
        h.jog = [this](double, double) { jogAt = now; return true; };
        h.offCentrePx = [this] {
            if (jogAt < 0) return 5.0;
            if (neverRecentre) return 180.0;
            return now - jogAt >= recentreTakes ? 8.0 : 150.0;
        };
        h.nudgeToEdge = [this](double) { nearEdge = true; return true; };
        h.park = [this] { parkCalled = true; parkedAt = now + 20; };
        h.parked = [this] { return parkedAt >= 0 && now >= parkedAt; };
        h.focuserPos = [this] { return focusPos; };
        h.moveFocuser = [this](int t, std::string& why) {
            if (focuserRefuses) { why = "outside the travel guard"; return false; }
            const int n = eafMoves++;
            if (n == eafDropAt) return true;   // accepted, never moved: the dropped GO TO
            focusPos = t + (n == eafShortAt ? 5 : 0); moveEnds = now + 10; return true;
        };
        h.focuserMoving = [this] { return moveEnds >= 0 && now < moveEnds; };
        h.startAutofocus = [this](std::string&) {
            afAt = afNeverEnds ? 1e18 : now + 120;
            afPendingOk = !afFails;
            afPendingPos = bestFocus + (afCount++ % 2 ? -6 : 6);
            return true;
        };
        h.lastAutofocus = [this](int& seq, bool& ok, int& pos, std::string& msg) {
            if (afAt >= 0 && now >= afAt) {
                afSeq++; afOk = afPendingOk; afPos = afPendingOk ? afPendingPos : focusPos;
                afMsg = afPendingOk ? "best focus" : "no peak in the sweep"; afAt = -1;
                if (afOk) focusPos = afPos;
            }
            seq = afSeq; ok = afOk; pos = afPos; msg = afMsg;
        };
        h.startRecording = [this](double sec, std::string& why) {
            if (recNeverStarts) { why = "the disk is full"; return false; }
            recEnds = now + sec; recLen = sec; recStopped = false; recCount++; recStartAt = now;
            ladder.push_back({exposureUs, gain});
            return true;
        };
        h.recording = [this] { return recEnds >= 0 && now < recEnds && !recStopped; };
        h.stopRecording = [this] { recStopped = true; recStops++; };
        h.lastRecording = [this](int& seq, RecordingOutcome& o) {
            if (recEnds >= 0 && (now >= recEnds || recStopped)) {
                recSeq++;
                recOut = RecordingOutcome{};
                recOut.ok = !recStopped;
                recOut.frames = (uint64_t)(recLen * fps);
                recOut.unexplained = recLen == 60 ? throughputUnexplained : 0;
                recOut.effectiveFps = fps; recOut.expectedFps = expectedFps;
                recOut.why = recStopped ? "stopped" : "";
                recOut.file = "D:\\captures\\run" + std::to_string(recSeq) + ".ser";
                recEnds = -1;
            }
            seq = recSeq; o = recOut;
        };
        h.saveCamera = [this] { saves++; };
        h.restoreCamera = [this] { restores++; };
        h.setExposureUs = [this](int us) { exposureUs = us; return true; };
        h.setGain = [this](int g) { gain = g; return true; };
        h.gainRange = [](int& lo, int& hi) { lo = 0; hi = 600; };
        // Brighter with exposure and gain; the gain's units are this
        // camera's (0.1 dB here), which the run must not assume.
        h.highlightFrac = [this] {
            if (aeOn && !aeNever && now - aeOnAt >= aeTakes) return 0.78;   // AE has brought it into its band
            return std::min(1.0, exposureUs / 1000.0 * std::pow(10.0, gain / 200.0) * 0.01);
        };
        h.pressStop = [this] { if (recEnds >= 0 && !recStopped) { recStopped = true; recStops++; flushEnds = now + flushTakes; } return stopMs; };
        h.flushing = [this] { return flushEnds >= 0 && now < flushEnds; };
        h.bufferFill = [this] { return recStartAt >= 0 && recEnds >= 0 && !recStopped ? std::min(1.0, (now - recStartAt) / 60.0) : 0.0; };
        h.loopGapMs = [this](bool) { return loopGap; };
        h.alignOn = [this](const sr::Target&, std::string& why) {
            if (alignRefuses) { why = "the mount refused the sync"; return false; }
            alignCount++; lockAt = -1; return true;
        };
        h.viewHeld = [this] { return viewHeld; };
        h.setAeAuto = [this](bool on) { if (on && !aeOn) aeOnAt = now; aeOn = on; };
        h.aeSettled = [this] { return aeOn && !aeNever && now - aeOnAt >= aeTakes; };
        h.aeBand = [](double& lo, double& hi) { lo = 0.73; hi = 0.84; };
        h.exposureUsNow = [this] { return exposureUs; };
        h.seeingScore = [this]() -> double {
            if (seeingNone) return NAN;
            if (seeingStuck) return 10.0;
            return 1.0 + 9.0 * (0.5 + 0.5 * std::sin(now / 7.0));
        };
        h.sharpness = [this]() -> double { return seeingNone ? NAN : 40.0 + 20.0 * std::sin(now / 7.0); };
        h.setLiveStack = [this](int depth, int sharpen) { stackDepth = depth; stackSharpen = sharpen; stackSets++; stackOn = depth ? now : -1; return true; };
        h.liveStackStats = [this](double& live, double& stack, int& filled, bool& learning) {
            const double t = stackOn >= 0 ? now - stackOn : 0;
            learning = t < 2;
            live = stackDepth ? liveScore : 0;
            filled = stackDepth ? std::min(stackDepth, (int)(t * 2) * stackFillsBy) : 0;
            stack = filled ? stackScore : 0;
        };
        h.saveLiveStack = [this](std::string& files, std::string& why) {
            if (stackSaveFails) { why = "no live stack"; return false; }
            files = "x_stack.png, x_stack.fits"; return true;
        };
        h.startStackReplay = [this](const std::string& ser, std::string&) { replayedFile = ser; replayDoneAt = now + 20; return true; };
        h.stackReplayResult = [this](bool& done, StackReplayOutcome& o) {
            done = replayDoneAt >= 0 && now >= replayDoneAt;
            o.ok = !replayFails; o.why = replayFails ? "read failed at frame 12" : "";
            o.medianSingle = 0.10; o.bestSingle = 0.15; o.livePeak = 0.14; o.global = 0.145; o.report = "stack_replay x.ser";
        };
        h.log = [this](const std::string& s) { log.push_back(s); };
        h.writeResults = [this](const std::string& j) { results = j; };
        return h;
    }
};

static const std::vector<std::string> kAll = {"planet", "jupiter", "moon", "solve", "tracking"};

// Runs the controller until it is done or `until` seconds pass, at 2 Hz.
static void RunNight(SkyRunController& c, Rig& r, double until, const std::function<void()>& each = {}) {
    for (; r.now < until && c.phase() != SkyRunController::Phase::Done; r.now += 0.5) {
        if (each) each();
        c.Tick(r.now);
    }
}

static const sr::Entry* Find(const SkyRunController& c, const std::string& g) {
    for (const auto& e : c.Supervisor().Plan()) if (e.group == g) return &e;
    return nullptr;
}

static bool Start(SkyRunController& c, Rig& r, const std::vector<std::string>& groups = kAll) {
    c.SetHooks(r.Hooks());
    return c.Start(groups, -10, false, "20261121", "3.3.39", r.now);
}
static const std::vector<std::string> kTracking = {"tracking"};
static const std::vector<std::string> kPlanet = {"planet"};

int main() {
    printf("sky_run_controller (phases 156.2a, 156.2b, 195.0)\n");

    printf("\n1. Pre-flight on the rig\n");
    {
        Rig r; r.horizonSet = false; r.aligned = false; r.parkSet = false;
        SkyRunController c;
        Check(!Start(c, r) && c.phase() == SkyRunController::Phase::Refused, "refused");
        Check(c.Refusals().size() == 3, "with every reason: horizon, park, alignment", std::to_string(c.Refusals().size()));
        c.Tick(1);
        Check(r.boxes.empty() && !r.parkCalled && r.slewEnds < 0, "and nothing moved");
    }

    printf("\n2. The dark window\n");
    {
        Rig r; r.sunAlt = -5;
        SkyRunController c;
        Check(Start(c, r) && c.phase() == SkyRunController::Phase::WaitingDark, "started: waiting for the dark");
        for (int i = 0; i < 20; i++) { r.now += 0.5; c.Tick(r.now); }
        Check(r.slewEnds < 0, "no slew in twilight");
        r.sunAlt = -11;
        r.now += 0.5; c.Tick(r.now);   // the group begins
        r.now += 0.5; c.Tick(r.now);   // and its GoTo goes on the next tick
        Check(c.phase() == SkyRunController::Phase::Running && r.slewEnds > 0, "below -10: the first group starts");
    }

    printf("\n3. A good night\n");
    Rig good;
    SkyRunController gc;
    Start(gc, good);
    RunNight(gc, good, 3000);
    const sr::Entry* tr = Find(gc, "tracking");
    Check(gc.phase() == SkyRunController::Phase::Done && good.parkCalled, "it parked and finished");
    Check(tr && tr->status == sr::Status::Passed, "the tracking group passed", tr ? tr->detail : "");
    Check(tr && tr->measures.size() == 4, "with its measures: the box change, the re-centre, calibration in the box, the edge refusal",
          tr ? std::to_string(tr->measures.size()) : "");
    bool recentre = false;
    if (tr) for (const auto& m : tr->measures) if (m.item == 49 && m.value >= 12 && m.value <= 13 && m.hasExpected && m.expected == 25) recentre = true;
    Check(recentre, "item 49: re-centred in about 12 s, against 25");
    const sr::Entry* ju = Find(gc, "jupiter");
    const sr::Entry* pl = Find(gc, "planet");
    Check(pl && pl->status == sr::Status::Collected, "the planet group ran too: collected (the owner's eye owed)", pl ? pl->detail : "");
    Check(!ju || (ju->status != sr::Status::Failed), "a group not built yet is never failed");
    Check(SkyRunController::Built("planet") && SkyRunController::Built("tracking") && !SkyRunController::Built("moon"),
          "built: tracking and planet; the Moon, Jupiter and the star field not yet");
    JVal root;
    raduk::json::JsonReader rd(good.results);
    Check(!good.results.empty() && rd.Parse(root) && root.Get("parked")->b && root.Get("stopped")->s == "the end of the list",
          "results.json written: parked, at the end of the list");
    bool logged = false;
    for (const auto& l : good.log) if (l.find("[SKYRUN] group tracking: passed") != std::string::npos) logged = true;
    Check(logged, "and the log says so");

    printf("\n4. How the tracking group fails\n");
    auto failWith = [](std::function<void(Rig&)> setup, const std::string& want, const char* what) {
        Rig r;
        setup(r);
        SkyRunController c;
        Start(c, r, kTracking);
        RunNight(c, r, 3000);
        const sr::Entry* e = Find(c, "tracking");
        Check(e && e->status == sr::Status::Failed && e->detail.find(want) != std::string::npos && r.parkCalled,
              what, e ? e->detail : "");
    };
    failWith([](Rig& r) { r.slewForever = true; }, "the slew did not finish", "a slew that never ends");
    failWith([](Rig& r) { r.lockNever = true; }, "lock not made in 5 minutes", "a lock never made");
    failWith([](Rig& r) { r.dropLockAtBox = true; }, "the lock dropped at box a sixth (item 48)", "the lock dropped in the box change");
    failWith([](Rig& r) { r.neverRecentre = true; }, "not re-centred in 25 s", "no re-centre after the jog");
    failWith([](Rig& r) { r.abandonAfterJog = true; }, "abandoned after the jog (item 49)", "the lock abandoned after the jog");
    failWith([](Rig& r) { r.smallBoxNotBack = true; }, "not the small box back (item 50)", "the small box not put back after the lock");
    failWith([](Rig& r) { r.smallBoxCalFails = true; }, "calibration from the small box failed", "calibration failing from the small box");
    failWith([](Rig& r) { r.edgeCalibrates = true; }, "it should refuse (item 50)", "calibration going ahead at the edge");
    failWith([](Rig& r) { r.edgeRefusal = "no"; }, "not with its message", "a refusal without its message");

    printf("\n5. Clouds, a stall, the dawn, STOP\n");
    {
        Rig r;
        SkyRunController c;
        Start(c, r, kTracking);
        RunNight(c, r, 3000, [&] {
            if (r.now == 50) r.cloudy = true;    // mid-group
            if (r.now == 700) r.cloudy = false;  // clears after a hold
        });
        int clouded = 0, passed = 0;
        for (const auto& e : c.Supervisor().Plan()) {
            if (e.group == "tracking" && e.status == sr::Status::Clouded) clouded++;
            if (e.group == "tracking" && e.status == sr::Status::Passed) passed++;
        }
        Check(clouded == 1 && passed == 1, "clouds: held, then the group ran again from its start and passed");
    }
    {
        Rig r;
        SkyRunController c;
        Start(c, r, kTracking);
        RunNight(c, r, 3000, [&] { if (r.now == 60) r.stalled = "the mount"; });
        const sr::Entry* e = Find(c, "tracking");
        Check(e && e->status == sr::Status::AbortedStall && r.parkCalled && c.Supervisor().StopReason() == "the mount stalled",
              "a stall: aborted, parked at once", c.Supervisor().StopReason());
    }
    {
        Rig r; r.sunriseAt = 80;
        SkyRunController c;
        Start(c, r, kTracking);
        RunNight(c, r, 3000);
        const sr::Entry* e = Find(c, "tracking");
        Check(e && e->status == sr::Status::NotReached && c.Supervisor().StopReason() == "the dark window closed" && r.parkCalled,
              "the dawn: not reached, parked");
    }
    {
        Rig r;
        SkyRunController c;
        Start(c, r, kTracking);
        RunNight(c, r, 3000, [&] { if (r.now == 90) c.Stop(r.now); });
        const sr::Entry* e = Find(c, "tracking");
        Check(e && e->status == sr::Status::NotReached && e->detail == "stopped: STOP pressed" && c.StoppedByOwner() && r.parkCalled,
              "STOP: not reached, parked, and said to be the owner's", e ? e->detail : "");
    }

    {
        Rig r;
        SkyRunController c;
        Start(c, r, kTracking);
        RunNight(c, r, 3000, [&] { if (r.now == 90) c.Abort("emergency stop", r.now); });
        const sr::Entry* e = Find(c, "tracking");
        Check(e && e->status == sr::Status::NotReached && !r.parkCalled && c.phase() == SkyRunController::Phase::Done,
              "emergency stop: not reached, and NOT parked (nothing moves after ESC)", e ? e->detail : "");
        Check(!r.results.empty(), "and results.json is still written");
        const std::string rows = c.PlanRows();
        Check(rows.find("tracking|") != std::string::npos && rows.find("|not-reached|") != std::string::npos,
              "the plan rows Dash shows", rows.substr(0, 60));
        Check(std::string(SkyRunController::PhaseName(c.phase())) == "done", "the phase's name");
    }

    printf("\n7. The planet group (156.2b)\n");
    auto itemOf = [](const sr::Entry* e, int item) {
        if (e) for (const auto& [n, st] : e->itemStatus) if (n == item) return st;
        return sr::Status::Pending;
    };
    auto planetRun = [&](std::function<void(Rig&)> setup, Rig& r) -> const sr::Entry* {
        setup(r);
        static SkyRunController c;
        c = SkyRunController{};
        Start(c, r, kPlanet);
        RunNight(c, r, 4000);
        return Find(c, "planet");
    };
    {
        Rig r;
        const sr::Entry* e = planetRun([](Rig&) {}, r);
        Check(e && e->status == sr::Status::Collected, "a good run: collected, never passed (items need your eye)", e ? e->detail : "");
        Check(itemOf(e, 13) == sr::Status::Passed, "item 13, throughput: passed on its numbers");
        Check(itemOf(e, 47) == sr::Status::Collected && itemOf(e, 58) == sr::Status::Collected &&
              itemOf(e, 55) == sr::Status::Collected && itemOf(e, 1) == sr::Status::Collected,
              "items 47, 58, 55 and 1: collected");
        bool rep = false, rate = false;
        if (e) for (const auto& m : e->measures) {
            if (m.item == 47 && m.what.find("repeatability") != std::string::npos && m.value == 12) rep = true;
            if (m.item == 13 && m.what == "frame rate" && m.value == 98 && m.hasExpected && m.expected == 100) rate = true;
        }
        Check(rep, "item 47: the two sweeps' difference, 12 steps");
        Check(rate, "item 13: the frame rate against the profile's");
        Check(r.afCount == 2, "two sweeps", std::to_string(r.afCount));
        Check(r.ladder.size() == 5, "five recordings: throughput, then four ladder rungs", std::to_string(r.ladder.size()));
        bool rungs = r.ladder.size() == 5 && r.ladder[1].first == 2000 && r.ladder[2].first == 5000 &&
                     r.ladder[3].first == 10000 && r.ladder[4].first == 15000;
        Check(rungs, "the ladder: 2, 5, 10 and 15 ms");
        bool near70 = rungs;
        for (size_t i = 1; rungs && i < 5; i++) {
            const double h = std::min(1.0, r.ladder[i].first / 1000.0 * std::pow(10.0, r.ladder[i].second / 200.0) * 0.01);
            if (std::fabs(h - 0.70) > 0.07) near70 = false;
        }
        Check(near70, "each rung's gain brings the highlight near 70%");
        Check(rungs && r.ladder[1].second > r.ladder[4].second, "a shorter exposure, a higher gain");
        Check(r.saves == 1 && r.restores == 1, "the camera saved once and put back once");
    }
    {
        Rig r;
        const sr::Entry* e = planetRun([](Rig& x) { x.throughputUnexplained = 3; }, r);
        Check(e && e->status == sr::Status::Failed && itemOf(e, 13) == sr::Status::Failed &&
              itemOf(e, 55) == sr::Status::Collected, "unexplained drops: item 13 fails, the ladder is still collected",
              e ? e->detail : "");
    }
    {
        Rig r;
        const sr::Entry* e = planetRun([](Rig& x) { x.fps = 70; }, r);
        Check(itemOf(e, 13) == sr::Status::Failed && e && e->detail.find("70.0 fps") != std::string::npos,
              "70 fps against 100: item 13 fails, and says so", e ? e->detail : "");
    }
    {
        Rig r;
        const sr::Entry* e = planetRun([](Rig& x) { x.afFails = true; }, r);
        Check(itemOf(e, 47) == sr::Status::Failed && itemOf(e, 58) == sr::Status::Failed && itemOf(e, 13) == sr::Status::Passed,
              "a sweep that fails: items 47 and 58 fail, throughput still runs", e ? e->detail : "");
        Check(r.focusPos == 10000, "and the focuser goes back where it started, not left 700 out", std::to_string(r.focusPos));
    }
    {
        Rig r;
        const sr::Entry* e = planetRun([](Rig& x) { x.focuserRefuses = true; }, r);
        Check(itemOf(e, 47) == sr::Status::Failed && r.afCount == 0 && e && e->detail.find("travel guard") != std::string::npos,
              "the travel guard refuses the defocus: no sweep, said why", e ? e->detail : "");
    }
    {
        Rig r;
        const sr::Entry* e = planetRun([](Rig& x) { x.afNeverEnds = true; }, r);
        Check(itemOf(e, 47) == sr::Status::Failed && e && e->detail.find("15 minutes") != std::string::npos,
              "a sweep with no result in 15 minutes: failed", e ? e->detail : "");
    }
    {
        Rig r;
        const sr::Entry* e = planetRun([](Rig& x) { x.recNeverStarts = true; }, r);
        Check(itemOf(e, 13) == sr::Status::Failed && itemOf(e, 55) == sr::Status::Failed && r.restores == 1,
              "no recording will start: 13 and 55 fail, the camera is still put back", e ? e->detail : "");
    }
    {   // clouds during a ladder recording: stopped, the camera put back, tried again
        Rig r;
        SkyRunController c;
        Start(c, r, kPlanet);
        RunNight(c, r, 6000, [&] {
            if (r.now == 600) r.cloudy = true;
            if (r.now == 1200) r.cloudy = false;
        });
        int clouded = 0, collected = 0;
        for (const auto& e : c.Supervisor().Plan()) {
            if (e.group == "planet" && e.status == sr::Status::Clouded) clouded++;
            if (e.group == "planet" && e.status == sr::Status::Collected) collected++;
        }
        Check(clouded == 1 && collected == 1, "clouds mid-group: held, then the group ran again", std::to_string(clouded) + "/" + std::to_string(collected));
        Check(r.recStops >= 1 && r.saves == 2 && r.restores == 2, "the recording stopped and the camera put back each time",
              std::to_string(r.recStops) + " stops, " + std::to_string(r.saves) + "/" + std::to_string(r.restores));
    }
    {   // the emergency stop mid-recording
        Rig r;
        SkyRunController c;
        Start(c, r, kPlanet);
        RunNight(c, r, 4000, [&] { if (r.now == 400) c.Abort("emergency stop", r.now); });
        Check(r.restores == r.saves && !r.parkCalled, "ESC mid-group: the camera put back, no park");
    }
    {   // NextGain on its own
        int lo = 0, hi = 100; bool done = false;
        int g = SkyRunController::NextGain(50, 0.30, lo, hi, done);
        Check(!done && lo == 50 && g == 75, "too dark: up, by halves");
        g = SkyRunController::NextGain(75, 0.95, lo, hi, done);
        Check(!done && hi == 75 && g == 62, "too bright: down");
        g = SkyRunController::NextGain(62, 0.72, lo, hi, done);
        Check(done && g == 62, "within 7 points of 70%: done");
        lo = 0; hi = 1;
        g = SkyRunController::NextGain(0, 0.95, lo, hi, done);
        Check(done && g == 0, "the range spent: the lowest it can go, and done");
    }

    printf("\n6. Box sizes from the camera\n");
    Check(good.boxes.size() >= 5, "the boxes were set", std::to_string(good.boxes.size()));
    if (good.boxes.size() >= 5) {
        Check(good.boxes[0] == std::make_pair(3840, 2160) && good.boxes[1] == std::make_pair(1280, 720) &&
              good.boxes[2] == std::make_pair(640, 480) && good.boxes[3] == std::make_pair(3840, 2160),
              "full, a third, a sixth, full: the owner's 3840, 1280, 640");
    }
    {
        Rig r; r.sensorW = 1920; r.sensorH = 1080;
        SkyRunController c;
        Start(c, r);
        RunNight(c, r, 3000);
        Check(r.boxes.size() >= 3 && r.boxes[1] == std::make_pair(640, 360) && r.boxes[2] == std::make_pair(320, 240),
              "another camera, its own sizes");
    }

    printf("\n8. The sky self-test's shapes (phase 195.0)\n");
    {
        namespace st = raduk::core::selftest;
        auto built = [](const std::string& id) { return SkyRunController::Built(id); };
        auto shapeFor = [&](st::Mode m, const st::Schedule& sch) {
            RunShape sh;
            sh.mode = st::ModeText(m); sh.keepOrder = true;
            sh.parkAtEnd = m != st::Mode::One; sh.loop = m == st::Mode::Night;
            for (const auto& t : st::Catalog()) { sh.budgetSec.push_back({t.id, t.budgetMin * 60.0}); sh.phases.push_back({t.id, st::PhasesOf(t)}); }
            sh.notRun = st::NotRunEntries(sch);
            return sh;
        };
        // The hour: priority order kept, caps and features on each entry, version 2.
        {
            Rig r;
            SkyRunController c;
            const st::Schedule sch = st::MakeSchedule(st::Mode::Hour, "", built);
            c.SetShape(shapeFor(st::Mode::Hour, sch));
            Start(c, r, sch.run);
            const auto& plan = c.Supervisor().Plan();
            int iPlanet = -1, iTracking = -1;
            for (int i = 0; i < (int)plan.size(); i++) {
                if (plan[(size_t)i].group == "planet") iPlanet = i;
                if (plan[(size_t)i].group == "tracking") iTracking = i;
            }
            Check(iPlanet >= 0 && iTracking > iPlanet && plan[0].group == "stop",
                  "the hour: what failed on the sky first (STOP), autofocus before tracking (unsure)",
                  std::to_string(iPlanet) + "," + std::to_string(iTracking));
            const sr::Entry* pe = Find(c, "planet");
            Check(pe && pe->budgetSec == 25 * 60 && pe->phases.size() == 4 && pe->phases[0] == "145",
                  "each test carries its cap and its features");
            const sr::Entry* se = Find(c, "runs");
            Check(se && se->status == sr::Status::NotAvailable && se->detail == "its steps are not built yet",
                  "a test whose steps are not built yet says so, never failed");
            RunNight(c, r, 4000);
            JVal root;
            raduk::json::JsonReader rd(r.results);
            Check(c.phase() == SkyRunController::Phase::Done && r.parkCalled && rd.Parse(root) &&
                  root.Get("version")->n == 2 && root.Get("mode")->s == "hour",
                  "it parks at the end and writes results.json version 2, mode hour");
            bool phases = false;
            if (const JVal* tests = root.Get("tests"))
                for (const auto& t : tests->a)
                    if (t.Get("group")->s == "planet" && t.Get("phases") && t.Get("phases")->a.size() == 4 &&
                        t.Get("budget_s")->n == 1500) phases = true;
            Check(phases, "with each test's features and cap");
        }
        // One test: run now, and no park at the end.
        {
            Rig r;
            SkyRunController c;
            const st::Schedule sch = st::MakeSchedule(st::Mode::One, "tracking", built);
            c.SetShape(shapeFor(st::Mode::One, sch));
            Start(c, r, sch.run);
            RunNight(c, r, 3000);
            const sr::Entry* e = Find(c, "tracking");
            JVal root;
            raduk::json::JsonReader rd(r.results);
            Check(c.Supervisor().Plan().size() == 1 && e && e->status == sr::Status::Passed, "ONE runs the one test", e ? e->detail : "");
            Check(c.phase() == SkyRunController::Phase::Done && !r.parkCalled && rd.Parse(root) && !root.Get("parked")->b &&
                  root.Get("mode")->s == "one", "and leaves the tube where it is: not parked, results written");
        }
        // Phase 183: the stack test. Passed when the ring fills, the stack
        // beats the typical live frame, SAVE works and the replay runs; the
        // display goes back to NORMAL however it ends.
        {
            Rig r;
            SkyRunController c;
            const st::Schedule sch = st::MakeSchedule(st::Mode::One, "stack", built);
            c.SetShape(shapeFor(st::Mode::One, sch));
            Start(c, r, sch.run);
            RunNight(c, r, 3000);
            const sr::Entry* e = Find(c, "stack");
            Check(e && e->status == sr::Status::Passed, "stack: passed on a good night", e ? e->detail : "");
            Check(r.stackSharpen == 0 && r.stackDepth == 0 && r.stackSets >= 2, "STACK 10 at MED, then back to NORMAL");
            Check(r.replayedFile == "D:\\captures\\run1.ser", "the 30 s recording was the one replayed", r.replayedFile);
            bool collected = false;
            if (e) for (const auto& [n, s] : e->itemStatus) if (n == 6 && s == sr::Status::Collected) collected = true;
            Check(collected, "item 6 is collected for the owner, never passed by the machine");
        }
        {
            Rig r; r.stackScore = 0.08;   // a stack that scores below the live frame
            SkyRunController c;
            c.SetShape(shapeFor(st::Mode::One, st::MakeSchedule(st::Mode::One, "stack", built)));
            Start(c, r, {"stack"});
            RunNight(c, r, 3000);
            const sr::Entry* e = Find(c, "stack");
            Check(e && e->status == sr::Status::Failed && e->detail.find("did not score above") != std::string::npos,
                  "stack: a stack no better than one frame fails, and says so", e ? e->detail : "");
        }
        {
            Rig r; r.stackFillsBy = 0;   // nothing admitted
            SkyRunController c;
            c.SetShape(shapeFor(st::Mode::One, st::MakeSchedule(st::Mode::One, "stack", built)));
            Start(c, r, {"stack"});
            RunNight(c, r, 3000);
            const sr::Entry* e = Find(c, "stack");
            Check(e && e->status == sr::Status::Failed && e->detail.find("0 of 10") != std::string::npos && r.stackDepth == 0,
                  "stack: an empty ring fails after a minute, display back to NORMAL", e ? e->detail : "");
        }
        {
            Rig r; r.replayFails = true;
            SkyRunController c;
            c.SetShape(shapeFor(st::Mode::One, st::MakeSchedule(st::Mode::One, "stack", built)));
            Start(c, r, {"stack"});
            RunNight(c, r, 3000);
            const sr::Entry* e = Find(c, "stack");
            Check(e && e->status == sr::Status::Failed && e->detail.find("replay failed") != std::string::npos,
                  "stack: a failed replay fails the test", e ? e->detail : "");
        }
        // A test past its cap is not reached, never failed, and the next starts.
        {
            Rig r; r.afNeverEnds = true;
            SkyRunController c;
            RunShape sh = shapeFor(st::Mode::Hour, st::Schedule{});
            for (auto& [g, b] : sh.budgetSec) if (g == "planet") b = 600;
            c.SetShape(sh);
            Start(c, r, {"planet", "tracking"});
            RunNight(c, r, 4000);
            const sr::Entry* p = Find(c, "planet");
            const sr::Entry* t = Find(c, "tracking");
            Check(p && p->status == sr::Status::NotReached && p->detail == "over its budget of 10 min",
                  "past its cap: not reached, with the cap", p ? p->detail : "");
            Check(p && p->endSec - p->startSec <= 601, "ended at the cap");
            Check(t && t->status == sr::Status::Passed, "and the next test ran", t ? t->detail : "");
        }
        // All night: passes until the dark window closes, then park.
        {
            Rig r; r.sunriseAt = 5000;
            SkyRunController c;
            const st::Schedule sch = st::MakeSchedule(st::Mode::Night, "", built);
            RunShape sh = shapeFor(st::Mode::Night, sch);
            sh.nextCycle = [&](const std::vector<std::string>& passed) {
                const std::set<std::string> done(passed.begin(), passed.end());
                return st::MakeSchedule(st::Mode::Night, "", built, st::kHourMin, done).run;
            };
            c.SetShape(sh);
            Start(c, r, sch.run);
            RunNight(c, r, 9000);
            int cycles = 0, notAvail = 0;
            for (const auto& e : c.Supervisor().Plan()) {
                cycles = std::max(cycles, e.cycle + 1);
                if (e.status == sr::Status::NotAvailable) notAvail++;
            }
            Check(cycles >= 2, "NIGHT loops the tests", std::to_string(cycles) + " passes");
            int built = 0;
            for (const auto& t : st::Catalog()) if (SkyRunController::Built(t.id)) built++;
            Check(notAvail == (int)st::Catalog().size() - built, "what cannot run is said once, not every pass", std::to_string(notAvail));
            Check(c.phase() == SkyRunController::Phase::Done && r.parkCalled && c.Supervisor().StopReason() == "the dark window closed",
                  "and parks when the dark window closes", c.Supervisor().StopReason());
        }
        // All night, where a whole pass ran nothing to a result: it ends.
        {
            Rig r;
            SkyRunController c;
            RunShape sh = shapeFor(st::Mode::Night, st::Schedule{});
            for (auto& [g, b] : sh.budgetSec) b = 5;   // every test past its cap
            c.SetShape(sh);
            Start(c, r, {"planet", "tracking"});
            RunNight(c, r, 3000);
            int cycles = 0;
            for (const auto& e : c.Supervisor().Plan()) cycles = std::max(cycles, e.cycle + 1);
            Check(c.phase() == SkyRunController::Phase::Done && cycles == 1 && r.parkCalled,
                  "a pass that ran nothing to a result ends the night, no spinning", std::to_string(cycles));
        }
        // The sky run is unchanged once the shape is cleared.
        {
            Rig r;
            SkyRunController c;
            c.SetShape(shapeFor(st::Mode::One, st::Schedule{}));
            c.ClearShape();
            Start(c, r, kTracking);
            RunNight(c, r, 3000);
            JVal root;
            raduk::json::JsonReader rd(r.results);
            Check(r.parkCalled && rd.Parse(root) && root.Get("version")->n == 1 && !root.Get("mode"),
                  "cleared: the sky run as before (version 1, parks)");
        }
    }

    printf("\n9. The self-test's own tests (phase 195.2)\n");
    {
        auto run = [](const std::string& group, std::function<void(Rig&)> setup) {
            Rig r; setup(r);
            SkyRunController c;
            Start(c, r, {group});
            RunNight(c, r, 4000);
            const sr::Entry* e = Find(c, group);
            return std::make_pair(e ? *e : sr::Entry{}, r);
        };
        auto check = [](const sr::Entry& e, const std::string& name) {
            for (const auto& [n, st] : e.checks) if (n == name) return st;
            return sr::Status::Pending;
        };
        // STOP under load
        auto [st, sr1] = run("stop", [](Rig&) {});
        Check(st.status == sr::Status::Passed && check(st, "stop") == sr::Status::Passed, "STOP under load passes on a good rig", st.detail);
        Check(sr1.slewEnds < 0, "and needs no slew");
        Check(run("stop", [](Rig& r) { r.stopMs = 2500; }).first.detail.find("STOP took 2500 ms") != std::string::npos,
              "STOP that takes 2.5 s fails, and says so");
        Check(run("stop", [](Rig& r) { r.loopGap = 4000; }).first.detail.find("the window paused 4000 ms") != std::string::npos,
              "a window that froze 4 s fails, and says so");
        Check(run("stop", [](Rig& r) { r.flushTakes = 500; }).first.detail == "FLUSHING did not end in 2 minutes",
              "FLUSHING that never ends fails");
        Check(run("stop", [](Rig& r) { r.recNeverStarts = true; }).first.status == sr::Status::Failed, "a recording that will not start fails");
        // PLANET LOCK after ALIGN, CENTROID view
        auto [al, ar] = run("align-lock", [](Rig&) {});
        Check(al.status == sr::Status::Passed && check(al, "lock-after-align") == sr::Status::Passed &&
              check(al, "centroid-view") == sr::Status::Passed && ar.alignCount == 1, "lock after ALIGN and the view: both pass", al.detail);
        const auto noLock = run("align-lock", [](Rig& r) { r.lockNeverAfterAlign = true; }).first;
        Check(noLock.status == sr::Status::Failed && check(noLock, "lock-after-align") == sr::Status::Failed &&
              check(noLock, "centroid-view") == sr::Status::Passed, "no lock after ALIGN fails the lock, the view still judged", noLock.detail);
        const auto badView = run("align-lock", [](Rig& r) { r.viewHeld = false; }).first;
        Check(badView.status == sr::Status::Failed && check(badView, "lock-after-align") == sr::Status::Passed &&
              check(badView, "centroid-view") == sr::Status::Failed, "the view losing its scale fails the view only", badView.detail);
        const auto drop = run("align-lock", [](Rig& r) { r.dropAfterAlign = true; }).first;
        Check(drop.status == sr::Status::Failed && drop.detail.find("dropped after") != std::string::npos, "a lock that drops in the 2 minutes fails", drop.detail);
        Check(check(run("align-lock", [](Rig& r) { r.alignRefuses = true; }).first, "lock-after-align") == sr::Status::Failed,
              "ALIGN refused fails the lock-after-ALIGN check");
        {
            namespace st2 = raduk::core::selftest;
            const auto c1 = st2::Confirmations({badView}, false);
            bool p172 = false, f157 = false;
            for (const auto& c : c1) { if (c.phase == "172" && c.result == "pass") p172 = true; if (c.phase == "157" && c.result == "fail") f157 = true; }
            Check(p172 && f157, "confirmations follow the checks: 172 passes, 157 fails");
        }
        // EAF GO TO
        auto [ea, er] = run("eaf-goto", [](Rig&) {});
        Check(ea.status == sr::Status::Passed && er.focusPos == 10000 && er.eafMoves == 5, "five GO TOs land and the focus ends where it began", ea.detail);
        const auto dropped = run("eaf-goto", [](Rig& r) { r.eafDropAt = 2; });
        Check(dropped.first.status == sr::Status::Failed && dropped.first.detail.find("(3 of 5) never started (dropped)") != std::string::npos,
              "a dropped GO TO is caught, with which", dropped.first.detail);
        Check(dropped.second.focusPos == 10000, "and the focus is put back");
        Check(run("eaf-goto", [](Rig& r) { r.eafShortAt = 1; }).first.detail.find("stopped 5 steps away") != std::string::npos,
              "a GO TO that lands 5 steps off fails");
        // Auto-exposure
        auto [ae, aer] = run("ae", [](Rig&) {});
        Check(ae.status == sr::Status::Passed && ae.measures.size() == 3, "AE settles from all three starts", ae.detail);
        Check(aer.restores >= 1, "and the camera is put back");
        Check(run("ae", [](Rig& r) { r.aeNever = true; }).first.status == sr::Status::Failed, "AE that never settles fails");
        // Seeing
        auto [se, ser] = run("seeing", [](Rig&) {});
        (void)ser;
        Check(se.status == sr::Status::Passed, "the seeing score: there, moving, following sharpness", se.detail);
        Check(run("seeing", [](Rig& r) { r.seeingStuck = true; }).first.detail.find("never moved") != std::string::npos, "a score stuck at 10 fails");
        Check(run("seeing", [](Rig& r) { r.seeingNone = true; }).first.detail.find("a score in only 0") != std::string::npos, "no score fails");
        Check(std::fabs(SkyRunController::Spearman({1, 2, 3, 4}, {10, 20, 30, 40}) - 1.0) < 1e-9 &&
              std::fabs(SkyRunController::Spearman({1, 2, 3, 4}, {4, 3, 2, 1}) + 1.0) < 1e-9 &&
              std::isnan(SkyRunController::Spearman({1, 1, 1}, {1, 2, 3})), "rank correlation: +1, -1, none");
        // The hour on a good rig: everything built runs, in priority order, inside 60 minutes.
        {
            namespace st2 = raduk::core::selftest;
            Rig r;
            SkyRunController c;
            const st2::Schedule sch = st2::MakeSchedule(st2::Mode::Hour, "", [](const std::string& id) { return SkyRunController::Built(id); });
            RunShape sh; sh.mode = "hour"; sh.keepOrder = true;
            for (const auto& t : st2::Catalog()) { sh.budgetSec.push_back({t.id, t.budgetMin * 60.0}); sh.phases.push_back({t.id, st2::PhasesOf(t)}); }
            sh.notRun = st2::NotRunEntries(sch);
            c.SetShape(sh);
            Start(c, r, sch.run);
            RunNight(c, r, 7200);
            int passed = 0; double end = 0;
            std::string order;
            for (const auto& e : c.Supervisor().Plan()) {
                if (e.status == sr::Status::Passed || e.status == sr::Status::Collected) { passed++; order += e.group + " "; }
                end = std::max(end, e.endSec);
            }
            std::string all;
            for (const auto& e : c.Supervisor().Plan()) all += e.group + "=" + sr::StatusText(e.status) + "(" + e.detail + ") ";
            const sr::Entry* tr = Find(c, "tracking");
            Check(passed == 6, "the hour on a good rig: the six failed-on-the-sky tests that are built come to a result", passed == 6 ? order : all);
            Check(tr && tr->status == sr::Status::NotReached && tr->detail.find("not run: it needs about 13 min") == 0,
                  "tracking does not fit the hour's caps and is said not run", tr ? tr->detail : "");
            Check(end < 3600, "inside the hour", std::to_string((int)end) + " s");
        }
    }

    printf("\n%s\n", g_fail ? "SOME CHECKS FAILED" : "ALL CHECKS PASSED");
    return g_fail ? 1 : 0;
}
