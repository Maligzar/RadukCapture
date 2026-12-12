// ============================================================
//  Phase 200.0: RIG CHECK, carried out (app/RigCheckController.h)
//
//  A simulated camera, EAF and mount stand in for the gear, so every rig
//  check runs headless, the way the emulator build's dry run does:
//    1. The bench's suites, sorted: 26 rig, 23 sky, 8 fault, 3 emulator,
//       and the rest (168 with this one) logic; every sorted name is one
//       run-tests.ps1 has, and its count is kBenchSuites.
//    2. The envelope: jogs that would pass the 2 degree cap are refused,
//       EAF targets stay inside the travel, the arm runs out.
//    3. Refused unarmed, and nothing moves; a device that does not answer
//       makes its check not-available, never failed.
//    4. A good rig: all three checks pass, every device goes back to its
//       start, results are written once, the arm is cleared.
//    5. Each way the gear can fail, said with its check: a mount that
//       runs away is stopped at the cap, an axis that turns the same way
//       both ways, an axis that does not move, an EAF that lands off, one
//       that takes a move past its guard, a recording with drops.
//    6. STOP mid-jog halts in place and moves nothing again.
//    7. The window: ARM and RIG CHECK on the self-test's row, RIG CHECK
//       off until armed, only STOP while it runs, the last run after.
// ============================================================

#include "app/RigCheckController.h"
#include "app/RigCheckView.h"
#include "core/RigCheck.h"
#include "core/MiniJson.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

using namespace raduk::app;
namespace rc = raduk::core::rigcheck;
using raduk::json::JVal;

static int g_fail = 0;
static void Check(bool ok, const std::string& what, const std::string& detail = "") {
    printf("  [%s] %-62s %s\n", ok ? "PASS" : "FAIL", what.c_str(), detail.c_str());
    if (!ok) g_fail++;
}

// The simulated rig. The test advances time; each knob is a fault.
struct Rig {
    double now = 0;
    unsigned devices = rc::kCamera | rc::kFocuser | rc::kMount;
    // camera
    long expUs = 20000, gain = 120;
    int boxW = 1920, boxH = 1080, sensorW = 1920, sensorH = 1080;
    double frameAcc = 0;
    uint64_t frames = 0;
    bool recording = false; double recEnds = 0; int recSeq = 0; RigRecording lastRec;
    uint64_t recDrops = 0;
    bool gainIgnored = false;
    long savedExp = 0, savedGain = 0;
    // focuser
    int fpos = 30000, ftarget = 30000, fmax = 60000, fguard = 1000;
    bool fmoving = false;
    int landOffset = 0;           // where moves end, off the target
    bool acceptPastGuard = false;
    int fmoves = 0;
    // mount: degrees, motor frame
    double az = 100, alt = 40;
    int jogAxis = -1, jogDir = 0;
    double rate = 0.134;
    double axisSign[2] = {1, 1};
    bool wrongWay = false;        // altitude turns the same way for + and -
    bool deadAz = false;          // azimuth never moves
    bool runaway = false;         // azimuth ignores stops
    bool stopsIgnoredAlways = false;
    unsigned seq = 0; double seqAcc = 0;
    int jogs = 0, stops = 0;
    bool answering = true;
    std::vector<std::string> log;
    std::vector<std::string> results;

    void Advance(double dt) {
        now += dt;
        // frames
        if (devices & rc::kCamera) {
            const double fps = std::min(100.0, 1e6 / std::max(1L, expUs));
            frameAcc += fps * dt;
            while (frameAcc >= 1) { frames++; frameAcc -= 1; }
            if (recording && now >= recEnds) {
                recording = false; recSeq++;
                lastRec = RigRecording{};
                lastRec.ok = true; lastRec.frames = 500 - recDrops; lastRec.unexplained = recDrops; lastRec.file = "rig.ser";
            }
        }
        // focuser at 200 steps/s
        if (fmoving) {
            const int end = ftarget + landOffset;
            const int step = (int)std::lround(200 * dt);
            if (std::abs(end - fpos) <= step) { fpos = end; fmoving = false; }
            else fpos += end > fpos ? step : -step;
        }
        // mount
        if (jogAxis >= 0) {
            double d = rate * dt * jogDir * axisSign[jogAxis];
            if (jogAxis == 1 && wrongWay) d = rate * dt;          // always up
            if (jogAxis == 0 && deadAz) d = 0;
            if (jogAxis == 0) az += d; else alt += d;
        }
        seqAcc += dt;
        if (answering) while (seqAcc >= 0.25) { seq++; seqAcc -= 0.25; }
    }

    RigCheckHooks Hooks() {
        RigCheckHooks h;
        h.devices = [this] { return devices; };
        h.cameraIdentity = [] { return std::string("Simulated camera; firmware 1"); };
        h.framesSeen = [this] { return frames; };
        h.setExposureUs = [this](int us) { expUs = us; return true; };
        h.exposureUs = [this] { return expUs; };
        h.setGain = [this](long g) { if (!gainIgnored) gain = g; return true; };
        h.gain = [this] { return gain; };
        h.gainRange = [](long& lo, long& hi) { lo = 0; hi = 400; };
        h.saveCamera = [this] { savedExp = expUs; savedGain = gain; };
        h.restoreCamera = [this] { expUs = savedExp; gain = savedGain; };
        h.sensorSize = [this](int& w, int& hh) { w = sensorW; hh = sensorH; };
        h.boxNow = [this](int& w, int& hh) { w = boxW; hh = boxH; };
        h.setBox = [this](int w, int hh) { boxW = w; boxH = hh; return true; };
        h.startRecording = [this](double sec, std::string&) { recording = true; recEnds = now + sec; return true; };
        h.recording = [this] { return recording; };
        h.stopRecording = [this] { if (recording) { recording = false; recSeq++; lastRec = RigRecording{}; lastRec.why = "stopped"; } };
        h.lastRecording = [this](int& s, RigRecording& r) { s = recSeq; r = lastRec; };
        h.cameraTempC = [] { return 21.5; };
        h.focuserIdentity = [] { return std::string("Simulated EAF"); };
        h.focuserPos = [this] { return fpos; };
        h.focuserRangeMax = [this] { return fmax; };
        h.focuserGuard = [this] { return fguard; };
        h.moveFocuser = [this](int t, std::string& why) {
            if (t < 0 || t > fmax) { why = "outside the focuser's range"; return false; }
            if (fguard > 0 && std::abs(t - fpos) > fguard && !acceptPastGuard) { why = "further than the travel guard in one command"; return false; }
            ftarget = t; fmoving = true; fmoves++; return true;
        };
        h.focuserMoving = [this] { return fmoving; };
        h.stopFocuser = [this] { fmoving = false; ftarget = fpos; };
        h.focuserTrusted = [] { return true; };
        h.mountIdentity = [] { return std::string("Simulated mount 5.31"); };
        h.handControlWarning = [] { return std::string(); };
        h.trackingMode = [] { return std::string("off"); };
        h.axisRead = [this](double& a, double& l, unsigned& s) { if (!answering) return false; a = az; l = alt; s = seq; return true; };
        h.jog = [this](int axis, int dir, int) { jogAxis = axis; jogDir = dir; jogs++; return true; };
        h.stopAxes = [this] { stops++; if (!(runaway && jogAxis == 0) && !stopsIgnoredAlways) jogAxis = -1; };
        h.degPerSec = [this](int) { return rate; };
        h.cordWrapOver = [] { return false; };
        h.log = [this](const std::string& s) { log.push_back(s); };
        h.writeResults = [this](const std::string& j) { results.push_back(j); };
        return h;
    }
};

static const std::vector<std::string> kAll = {"rig-camera", "rig-eaf", "rig-mount"};

static void RunToEnd(RigCheckController& c, Rig& r, double limit = 2000) {
    const double end = r.now + limit;
    while (c.phase() == RigCheckController::Phase::Running && r.now < end) { r.Advance(0.1); c.Tick(r.now); }
}
static const rc::Entry* Find(const RigCheckController& c, const std::string& id) {
    for (const auto& e : c.Entries()) if (e.id == id) return &e;
    return nullptr;
}
static const rc::CheckResult* FindCheck(const rc::Entry* e, const std::string& n) {
    if (!e) return nullptr;
    for (const auto& c : e->checks) if (c.name == n) return &c;
    return nullptr;
}
static std::string St(const rc::Entry* e) { return e ? rc::StatusText(e->status) : "missing"; }

// The suite names tests/run-tests.ps1 lists, when it can be found from
// here (the gate runs this from the repository; a build elsewhere skips).
static bool GateSuites(std::vector<std::string>& names) {
    std::string here = __FILE__;
    const size_t slash = here.find_last_of("/\\");
    const std::string dir = slash == std::string::npos ? std::string(".") : here.substr(0, slash);
    for (const std::string& p : {dir + "/run-tests.ps1", std::string("tests/run-tests.ps1"), std::string("run-tests.ps1")}) {
        FILE* f = fopen(p.c_str(), "rb");
        if (!f) continue;
        std::string t;
        char buf[4096];
        size_t n;
        while ((n = fread(buf, 1, sizeof buf, f)) > 0) t.append(buf, n);
        fclose(f);
        size_t at = 0;
        while ((at = t.find("Name = \"", at)) != std::string::npos) {
            at += 8;
            const size_t end = t.find('"', at);
            if (end == std::string::npos) break;
            names.push_back(t.substr(at, end - at));
        }
        return !names.empty();
    }
    return false;
}

int main() {
    printf("1. The bench, sorted\n");
    {
        const rc::Counts c = rc::BenchSort();
        std::vector<std::string> gate;
        if (GateSuites(gate)) {
            Check((int)gate.size() == rc::kBenchSuites, "the gate lists as many suites as kBenchSuites says",
                  std::to_string(gate.size()) + " in run-tests.ps1, kBenchSuites " + std::to_string(rc::kBenchSuites));
            bool all = true;
            std::string missing;
            for (const auto& s : rc::Classified())
                if (std::find(gate.begin(), gate.end(), s.name) == gate.end()) { all = false; missing += std::string(" ") + s.name; }
            Check(all, "every sorted suite is one the gate runs", missing);
            const rc::Counts g = rc::Count(gate);
            Check(g.rig == c.rig && g.sky == c.sky && g.fault == c.fault && g.emulator == c.emulator && g.logic == c.logic,
                  "the sort of the gate's own list matches");
        } else {
            Check(true, "run-tests.ps1 not found from here: the gate's list not compared");
        }
        Check(c.rig == 26 && c.sky == 23 && c.fault == 8 && c.emulator == 3,
              "26 rig, 23 sky, 8 fault, 3 emulator",
              std::to_string(c.rig) + "/" + std::to_string(c.sky) + "/" + std::to_string(c.fault) + "/" + std::to_string(c.emulator));
        Check(c.logic == 168 && c.Total() == 228, "with 168 logic suites (rig_check is one), all 228", std::to_string(c.Total()));
        Check(c.live == 19, "19 of them stand behind a live check", std::to_string(c.live));
        Check(rc::KindOf("slew_variable") == rc::Kind::Rig && rc::KindOf("af_controller") == rc::Kind::Sky &&
              rc::KindOf("phase_history_parse_no_such") == rc::Kind::Logic, "a name is sorted, an unknown one is logic");
        Check(rc::SuitesFor("rig-eaf").size() == 6, "rig-eaf stands for six suites", std::to_string(rc::SuitesFor("rig-eaf").size()));
        std::vector<std::string> seen;
        bool dup = false;
        for (const auto& s : rc::Classified()) { if (std::find(seen.begin(), seen.end(), s.name) != seen.end()) dup = true; seen.push_back(s.name); }
        Check(!dup, "no suite sorted twice");
    }

    printf("2. The envelope\n");
    {
        rc::Envelope e;
        std::string why;
        Check(rc::JogFits(e, {0, 0}, 0, +1, 0.134, &why), "a 1.5 s jog at preset 6 fits from the start");
        Check(!rc::JogFits(e, {1.9, 0}, 0, +1, 0.134, &why), "one that would pass the 2 degree cap is refused", why);
        Check(rc::JogFits(e, {1.9, 0}, 0, -1, 0.134, &why), "toward the start is allowed");
        Check(!rc::JogFits(e, {0, 0}, 0, +1, 2.0, &why), "a rate too fast for the cap is refused", why);
        auto t = rc::EafTargets(30000, 60000, 200);
        Check(t.size() == 5 && t[0] == 30200 && t[1] == 29800 && t.back() == 30000, "five EAF targets around the start, ending there");
        t = rc::EafTargets(50, 60000, 200);
        Check(!t.empty() && *std::min_element(t.begin(), t.end()) >= 0, "near the low end the span shrinks to stay inside");
        Check(rc::EafTargets(5, 60000, 200).empty(), "at the very end there is nothing safe to move");
        rc::Arm a;
        Check(!a.Armed(0, 600), "not armed until ARM");
        a.Set(10);
        Check(a.Armed(500, 600) && !a.Armed(611, 600), "armed for ten minutes, then not");
        Check(std::fabs(rc::AzDelta(359, 1) - 2) < 1e-9, "azimuth across north is 2 degrees, not 358");
    }

    printf("3. Refusals\n");
    {
        Rig r; RigCheckController c; c.SetHooks(r.Hooks());
        Check(!c.Start(kAll, true, "s", "n", "v", {}, r.now), "unarmed: refused");
        Check(!c.Refusals().empty() && c.Refusals()[0].find("ARM") != std::string::npos, "and says to press ARM", c.Refusals().empty() ? "" : c.Refusals()[0]);
        RunToEnd(c, r, 5);
        Check(r.jogs == 0 && r.fmoves == 0, "nothing moved");
        Check(r.results.empty(), "no results written for a refusal");
        r.devices = 0;
        c.Arm(r.now);
        Check(!c.Start(kAll, true, "s", "n", "v", {}, r.now), "nothing answers: refused");
        r.devices = rc::kCamera | rc::kFocuser;   // no mount
        Check(c.Start(kAll, true, "s", "n", "v", {}, r.now), "mount missing: the others run");
        Check(St(Find(c, "rig-mount")) == "not-available", "the mount check is not-available, not failed", St(Find(c, "rig-mount")));
        RunToEnd(c, r);
        Check(St(Find(c, "rig-camera")) == "passed" && St(Find(c, "rig-eaf")) == "passed", "camera and EAF pass",
              St(Find(c, "rig-camera")) + " " + St(Find(c, "rig-eaf")));
        Check(r.jogs == 0, "no jog was sent to a mount that does not answer");
        Check(!c.Armed(r.now), "the arm is cleared when the run ends");
    }

    printf("4. A good rig\n");
    {
        Rig r; RigCheckController c; c.SetHooks(r.Hooks());
        const long exp0 = r.expUs, gain0 = r.gain; const int box0 = r.boxW, f0 = r.fpos;
        const double az0 = r.az, alt0 = r.alt;
        c.Arm(r.now);
        Check(c.Start(kAll, true, "20261212-0300", "2026-12-11", "1.200.0", rc::BenchSort(), r.now), "armed: starts");
        RunToEnd(c, r);
        Check(c.phase() == RigCheckController::Phase::Done, "the run ends");
        for (const auto& id : kAll) Check(St(Find(c, id)) == "passed", id + " passed", Find(c, id) ? Find(c, id)->detail : "");
        Check(r.expUs == exp0 && r.gain == gain0 && r.boxW == box0, "the camera's exposure, gain and box are put back");
        Check(r.fpos == f0 && !r.fmoving, "the EAF is back at its start", std::to_string(r.fpos));
        const rc::Offset off = rc::OffsetFrom(az0, alt0, r.az, r.alt);
        Check(off.Worst() <= 0.15, "the mount is back within 0.15 degrees of its start", std::to_string(off.Worst()));
        Check(r.jogAxis < 0, "and is not moving");
        Check(Find(c, "rig-mount")->returned == "start" && Find(c, "rig-eaf")->returned == "start", "results say each went back to its start");
        Check(FindCheck(Find(c, "rig-eaf"), "guard") && FindCheck(Find(c, "rig-eaf"), "guard")->status == rc::Status::Passed,
              "the move past the guard was refused");
        Check(FindCheck(Find(c, "rig-eaf"), "replace") && FindCheck(Find(c, "rig-eaf"), "replace")->status == rc::Status::Passed,
              "a move replaced in flight landed on the newest target");
        Check(FindCheck(Find(c, "rig-mount"), "stop") && FindCheck(Find(c, "rig-mount"), "stop")->status == rc::Status::Passed,
              "the stop held");
        Check(r.results.size() == 1, "results written once");
        JVal j;
        const bool parsed = !r.results.empty() && raduk::json::JsonReader(r.results[0]).Parse(j);
        Check(parsed, "the results parse as JSON");
        if (parsed) {
            const JVal* kind = j.Get("kind"); const JVal* ev = j.Get("evidence"); const JVal* tests = j.Get("tests");
            const JVal* bench = j.Get("bench_suites");
            Check(kind && kind->s == "rig-check" && ev && ev->kind == JVal::Bool && !ev->b, "kind rig-check, and never evidence");
            Check(tests && tests->a.size() == 3, "three tests in the results");
            Check(bench && bench->Get("rig") && bench->Get("rig")->n == 26, "the bench's sort travels with them");
        }
        Check(!c.Armed(r.now), "the arm is cleared");
        Check(!c.Start(kAll, true, "s", "n", "v", {}, r.now), "a second run needs ARM again");
    }

    printf("5. Each way the gear can fail\n");
    {
        Rig r; r.runaway = true; RigCheckController c; c.SetHooks(r.Hooks());
        c.Arm(r.now); c.Start({"rig-mount"}, true, "s", "n", "v", {}, r.now);
        double worst = 0; const double az0 = r.az;
        const double end = r.now + 300;
        while (c.phase() == RigCheckController::Phase::Running && r.now < end) {
            r.Advance(0.1); c.Tick(r.now); worst = std::max(worst, std::fabs(r.az - az0));
            if (c.phase() != RigCheckController::Phase::Running) break;
        }
        Check(St(Find(c, "rig-mount")) == "failed", "a mount that ignores stops: failed", Find(c, "rig-mount")->detail);
        Check(Find(c, "rig-mount")->detail.find("kept moving") != std::string::npos, "said as an axis that kept moving after its stop");
        Check(worst < 2.2, "caught well inside the 2 degree cap", std::to_string(worst));
        Check(Find(c, "rig-mount")->returned == "where it stopped", "a runaway is not driven back");
    }
    {
        // A mount whose every stop is ignored and whose jogs never change
        // direction: only the cap is left to catch it.
        Rig r; r.stopsIgnoredAlways = true; r.wrongWay = false; RigCheckController c(rc::Envelope{});
        auto h = r.Hooks();
        h.jog = [&r](int axis, int, int) { if (r.jogAxis < 0) { r.jogAxis = axis; r.jogDir = 1; } r.jogs++; return true; };
        c.SetHooks(h);
        rc::Envelope e = c.Env(); (void)e;
        c.Arm(r.now); c.Start({"rig-mount"}, true, "s", "n", "v", {}, r.now);
        const double az0 = r.az; double worst = 0;
        while (c.phase() == RigCheckController::Phase::Running && r.now < 300) { r.Advance(0.1); c.Tick(r.now); worst = std::max(worst, std::fabs(r.az - az0)); }
        Check(St(Find(c, "rig-mount")) == "failed", "a mount that never stops: failed", Find(c, "rig-mount")->detail);
        Check(worst < 2.2, "stopped before it got far past the cap", std::to_string(worst));
    }
    {
        // A mount that runs at 3 degrees a second when asked for 0.134:
        // the cap watch stops it mid-jog.
        Rig r; r.rate = 3.0; RigCheckController c;
        auto h = r.Hooks(); h.degPerSec = [](int) { return 0.134; }; c.SetHooks(h);
        c.Arm(r.now); c.Start({"rig-mount"}, true, "s", "n", "v", {}, r.now);
        const double az0 = r.az; double worst = 0;
        while (c.phase() == RigCheckController::Phase::Running && r.now < 300) { r.Advance(0.1); c.Tick(r.now); worst = std::max(worst, std::fabs(r.az - az0)); }
        Check(St(Find(c, "rig-mount")) == "failed" && Find(c, "rig-mount")->detail.find("cap") != std::string::npos,
              "a mount far faster than asked: stopped at the cap", Find(c, "rig-mount")->detail);
        Check(worst < 2.0 + 3.0 * 0.25 + 0.01, "within one reading of the cap", std::to_string(worst));
        Check(r.jogAxis < 0 && Find(c, "rig-mount")->returned == "where it stopped", "stopped, and not driven back");
    }
    {
        Rig r; r.wrongWay = true; RigCheckController c; c.SetHooks(r.Hooks());
        c.Arm(r.now); c.Start({"rig-mount"}, true, "s", "n", "v", {}, r.now); RunToEnd(c, r);
        Check(St(Find(c, "rig-mount")) == "failed" && Find(c, "rig-mount")->detail.find("same way") != std::string::npos,
              "an axis that turns the same way both ways", Find(c, "rig-mount")->detail);
        Check(r.jogAxis < 0, "it is left stopped");
    }
    {
        Rig r; r.deadAz = true; RigCheckController c; c.SetHooks(r.Hooks());
        c.Arm(r.now); c.Start({"rig-mount"}, true, "s", "n", "v", {}, r.now); RunToEnd(c, r);
        Check(St(Find(c, "rig-mount")) == "failed" && Find(c, "rig-mount")->detail.find("did not move") != std::string::npos,
              "an axis that does not move", Find(c, "rig-mount")->detail);
        Check(r.jogs == 1, "nothing more is sent after it", std::to_string(r.jogs));
    }
    {
        Rig r; r.answering = false; RigCheckController c; c.SetHooks(r.Hooks());
        c.Arm(r.now); c.Start({"rig-mount"}, true, "s", "n", "v", {}, r.now); RunToEnd(c, r);
        Check(St(Find(c, "rig-mount")) == "failed" && r.jogs == 0, "a mount that gives no position: failed, never jogged", Find(c, "rig-mount")->detail);
    }
    {
        Rig r; r.landOffset = 15; RigCheckController c; c.SetHooks(r.Hooks());
        c.Arm(r.now); c.Start({"rig-eaf"}, true, "s", "n", "v", {}, r.now); RunToEnd(c, r);
        Check(St(Find(c, "rig-eaf")) == "failed" && Find(c, "rig-eaf")->detail.find("steps away") != std::string::npos,
              "an EAF that lands 15 steps off", Find(c, "rig-eaf")->detail);
    }
    {
        Rig r; r.acceptPastGuard = true; RigCheckController c; c.SetHooks(r.Hooks());
        const int f0 = r.fpos;
        c.Arm(r.now); c.Start({"rig-eaf"}, true, "s", "n", "v", {}, r.now); RunToEnd(c, r);
        Check(St(Find(c, "rig-eaf")) == "failed" && Find(c, "rig-eaf")->detail.find("guard") != std::string::npos,
              "an EAF that takes a move past its guard", Find(c, "rig-eaf")->detail);
        Check(r.fpos == f0, "it was stopped at once and returned to its start", std::to_string(r.fpos));
    }
    {
        Rig r; r.fguard = 0; RigCheckController c; c.SetHooks(r.Hooks());
        c.Arm(r.now); c.Start({"rig-eaf"}, true, "s", "n", "v", {}, r.now); RunToEnd(c, r);
        Check(St(Find(c, "rig-eaf")) == "passed" && FindCheck(Find(c, "rig-eaf"), "guard")->status == rc::Status::NotAvailable,
              "the guard off: its check not-available, the rest passes");
    }
    {
        Rig r; r.fpos = r.ftarget = 59500; RigCheckController c; c.SetHooks(r.Hooks());
        c.Arm(r.now); c.Start({"rig-eaf"}, true, "s", "n", "v", {}, r.now); RunToEnd(c, r);
        const rc::CheckResult* g = FindCheck(Find(c, "rig-eaf"), "guard");
        Check(St(Find(c, "rig-eaf")) == "passed" && g && g->status == rc::Status::Passed && g->detail.find("travel guard") != std::string::npos,
              "near the top of the range it aims inward, and the guard refuses", g ? g->detail : "");
        Check(r.fpos == 59500, "back at its start", std::to_string(r.fpos));
    }
    {
        Rig r; r.recDrops = 4; r.gainIgnored = true; RigCheckController c; c.SetHooks(r.Hooks());
        c.Arm(r.now); c.Start({"rig-camera"}, true, "s", "n", "v", {}, r.now); RunToEnd(c, r);
        const rc::Entry* e = Find(c, "rig-camera");
        Check(St(e) == "failed", "a camera with drops and a gain that does not stick: failed");
        Check(FindCheck(e, "recording") && FindCheck(e, "recording")->status == rc::Status::Failed, "the recording check names the drops",
              FindCheck(e, "recording") ? FindCheck(e, "recording")->detail : "");
        Check(FindCheck(e, "gain") && FindCheck(e, "gain")->status == rc::Status::Failed, "the gain check fails on its own");
        Check(FindCheck(e, "exposure") && FindCheck(e, "exposure")->status == rc::Status::Passed, "while the exposure check still passes");
    }

    printf("6. STOP\n");
    {
        Rig r; RigCheckController c; c.SetHooks(r.Hooks());
        c.Arm(r.now); c.Start({"rig-mount"}, true, "s", "n", "v", {}, r.now);
        while (r.jogAxis < 0 && r.now < 30) { r.Advance(0.1); c.Tick(r.now); }
        r.Advance(0.5); c.Tick(r.now);
        Check(r.jogAxis >= 0, "mid-jog");
        c.Stop("STOP pressed", r.now);
        Check(r.jogAxis < 0, "STOP halts the mount at once");
        const int jogs = r.jogs; const double az = r.az;
        for (int i = 0; i < 200; i++) { r.Advance(0.1); c.Tick(r.now); }
        Check(r.jogs == jogs && std::fabs(r.az - az) < 1e-9, "and nothing moves again");
        Check(St(Find(c, "rig-mount")) == "stopped" && Find(c, "rig-mount")->returned == "where it stopped", "results say stopped, where it stopped");
        Check(r.results.size() == 1 && !c.Armed(r.now), "results written, arm cleared");
    }


    printf("7. The window\n");
    {
        Rig r; RigCheckController c; c.SetHooks(r.Hooks());
        LinesView base;
        base.headline = "SKY SELF-TEST: not started";
        for (const char* id : {"PREV", "NEXT", "ONE", "HOUR", "NIGHT", "STOP"}) base.buttons.push_back({id, id, std::string(id) != "STOP"});
        LinesView w = WithRigCheck(base, c, r.now, false);
        Check(w.buttons.size() == 8 && w.buttons[6].id == "RIG" && w.buttons[5].id == "ARM" && w.buttons[7].id == "STOP",
              "ARM and RIG CHECK go in before STOP");
        Check(w.Button("ARM")->enabled && !w.Button("RIG")->enabled, "RIG CHECK is off until ARM");
        Check(w.Has("Press ARM"), "and the window says so");
        Check(!WithRigCheck(base, c, r.now, true).Button("ARM")->enabled, "neither while a sky run is under way");
        c.Arm(r.now);
        w = WithRigCheck(base, c, r.now, false);
        Check(w.Button("RIG")->enabled && w.Button("ARM")->label == "DISARM", "armed: RIG CHECK on, ARM reads DISARM");
        Check(w.Has("ARMED: 10 min left"), "with the time left", w.lines.back().text);
        c.Start(kAll, true, "s", "n", "v", {}, r.now);
        for (int i = 0; i < 50; i++) { r.Advance(0.1); c.Tick(r.now); }
        w = WithRigCheck(base, c, r.now, false);
        bool onlyStop = true;
        for (const auto& b : w.buttons) if (b.enabled != (b.id == "STOP")) onlyStop = false;
        Check(onlyStop && w.buttons.size() == 8, "running: STOP is the only button on, the row still eight wide");
        Check(w.headline.find("RIG CHECK running on the emulator") != std::string::npos, "the headline says a dry run", w.headline);
        Check(w.Has("now: camera"), "and the step under way");
        RunToEnd(c, r);
        w = WithRigCheck(base, c, r.now, false);
        Check(w.Has("LAST RIG CHECK") && w.Has("Mount: passed") , "after: the last run, each check's status");
        Check(!w.Button("RIG")->enabled && w.Button("ARM")->label == "ARM", "and ARM is needed again");
    }
    printf("\n%s\n", g_fail ? "SOME CHECKS FAILED" : "ALL CHECKS PASSED");
    return g_fail ? 1 : 0;
}
