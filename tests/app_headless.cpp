// ============================================================
//  Phase 153.0: the application core, headless (src/app/AppCore.h)
//
//  Builds the same AppCore main.cpp builds, on the emulated camera and
//  focuser, with a recording UI sink, and drives it the way the render
//  loop does -- no window. In groups, so a change to one subsystem runs
//  its own group:
//
//    app_headless            every group (CI)
//    app_headless connect    the camera opens and frames reach the analyzer
//    app_headless focus      autofocus, fed through AppCore, finds focus
//    app_headless record     60 frames to SER, the record beside it, no drops
//    app_headless sink       the frame sink is swapped safely while frames flow
//    app_headless sdkerror   a camera stuck on SDK errors backs off, then re-opens
//    app_headless stop       stopping at a 5 s exposure returns within 250 ms
//    app_headless workers    the window's side jobs are joined at close
//    app_headless watchdog   a mount is stopped once the window stops beating
//
//  Real time for now (about a minute a group): the core's clock reaches
//  each subsystem as its controller is extracted (153.1 on), and the run
//  gets faster with it. Tracking (GoTo, lock) joins at 153.5.
// ============================================================

#define RADUK_EMULATOR 1
#include "app/AppCore.h"
// The pipeline's own sources, compiled here so they see the emulator
// build's definitions, as tracking_emulator does. The writers do not
// depend on it and come in through run-tests.ps1's Sources.
#include "core/CaptureThread.cpp"
#include "core/WorkerSet.h"
#include "core/HeartbeatWatchdog.h"
#include "core/FrameAnalyzer.cpp"
#include "core/CentroidTracker.cpp"

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

using namespace raduk::app;
using namespace raduk::core;
namespace fs = std::filesystem;

static int g_fail = 0;
static void Check(bool ok, const std::string& what, const std::string& detail = "") {
    printf("  [%s] %-62s %s\n", ok ? "PASS" : "FAIL", what.c_str(), detail.c_str());
    fflush(stdout);
    if (!ok) g_fail++;
}

static constexpr int kW = 640, kH = 480;
static constexpr int kTrueFocus = 168000;

// The camera and the frame pipeline, started as RunApp starts them.
static bool StartPipeline(AppCore& core) {
    if (!core.cam.Open(0)) return false;
    core.cam.SetTargetName("Jupiter");
    core.cam.SetRegion(kW, kH, 1, ImageType::Raw8);
    core.cam.SetExposure(8.0);
    core.cam.SetGain(100);
    if (!core.ring.Allocate(DEFAULT_RING_SIZE, FrameSizeBytes(kW, kH, ImageType::Raw8))) return false;
    if (!core.capture.Start(core.cam, core.ring, 8.0)) return false;
    core.analyzer.Start();
    return true;
}

static void StopPipeline(AppCore& core) {
    core.capture.SetFrameSink(nullptr);
    if (core.capturer.IsRecording()) core.capturer.StopRecording(false);
    core.analyzer.Stop();
    core.capture.Stop();
    if (core.focuser.IsOpen()) core.focuser.Close();
    core.cam.Close();
}

// One pass of the render loop's core half: the newest frame to the
// analyzer and to autofocus's fine-pass feed, a fresh analysis to the
// coarse feed. Returns whether an analysis arrived.
static bool Pump(AppCore& core, AnalysisResult& last) {
    bool fresh = false;
    if (FrameSlot* f = core.ring.GetLatestFrame()) {
        core.analyzer.Submit(f);
        core.FeedAutofocusFrame(f, last);
        core.ring.ReleaseRead(f);
    }
    if (core.analyzer.HasResult()) { last = core.analyzer.GetResult(); fresh = true; }
    core.FeedAutofocusAnalysis(last, fresh);
    core.afCtl.Deliver();   // phase 161.1: completion on the loop's thread
    return fresh;
}

static void GroupConnect() {
    printf("connect: the camera opens and frames reach the analyzer\n");
    AppCore core; RecordingUiSink ui; core.SetUi(&ui);
    Check(StartPipeline(core), "the emulated camera opens and the capture thread starts");
    AnalysisResult last{};
    int analyses = 0;
    const auto t0 = std::chrono::steady_clock::now();
    while (std::chrono::steady_clock::now() - t0 < std::chrono::seconds(15) && analyses < 5) {
        if (Pump(core, last)) ++analyses;
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    Check(analyses >= 5, "frames flow through the ring to the analyzer", std::to_string(analyses) + " analyses");
    Check(last.valid && last.centroidValid, "and the analyzer finds the planet",
          last.valid ? "centroid " + std::to_string((int)last.centroidX) + "," + std::to_string((int)last.centroidY) : "no result");
    StopPipeline(core);
}

static void GroupFocus() {
    printf("focus: autofocus, fed through AppCore, finds focus\n");
    AppCore core; RecordingUiSink ui; core.SetUi(&ui);
    Check(StartPipeline(core), "the pipeline starts");
    // The emulator's closed loop, as RunApp wires it: the image blurs with
    // the distance of the mirror from true focus.
    core.cam.SetTrueFocusPosition(kTrueFocus);
    core.cam.SetBlurPxPerStep(ASICamera::DefaultBlurPxPerStep());
    core.cam.SetFocusPositionProvider([&core](int& pos) { pos = core.focuser.GetOpticalPosition(); return true; });
    Check(core.focuser.Open(0), "the emulated focuser opens");

    AutofocusParams p;
    p.settleMs = 50;
    core.autofocus.SetParams(p);
    core.autofocus.SetFocuser(&core.focuser);
    core.autofocus.SetLogger([&ui](const char* s) { ui.Line(s); });
    // Phase 153.1: started, and finished, through the controller main.cpp uses.
    std::atomic<bool> done{false};
    std::string lastStatus;
    std::mutex statusMu;
    AutofocusHooks h;
    h.status = [&](const std::string& s) { std::lock_guard<std::mutex> lk(statusMu); lastStatus = s; };
    core.afCtl.SetHooks(h);
    core.autofocus.SetOnComplete([&](AFResult r) { core.afCtl.OnComplete(r); done.store(true); });

    const int start = kTrueFocus + 700;
    core.focuser.MoveTo(start);
    while (core.focuser.IsMoving()) std::this_thread::sleep_for(std::chrono::milliseconds(5));
    core.afCtl.Start();
    Check(core.afCtl.WaitingForAE(), "the controller starts 700 steps from focus, waiting for AE");

    AnalysisResult last{};
    const auto t0 = std::chrono::steady_clock::now();
    while (!done.load() && std::chrono::steady_clock::now() - t0 < std::chrono::minutes(8)) {
        Pump(core, last);
        // The readout's part: AE is not fed here, so the sweep starts at
        // the settle limit, as on a rig whose AE cannot reach its target.
        core.afCtl.Tick(false, last.valid && last.surfaceTracked, true);
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    core.afCtl.Deliver();   // 161.1: the last result, if the loop ended on it
    const int end = core.focuser.GetOpticalPosition();
    Check(done.load(), "the sweep finishes",
          std::to_string((int)std::chrono::duration_cast<std::chrono::seconds>(
              std::chrono::steady_clock::now() - t0).count()) + " s");
    Check(std::abs(end - kTrueFocus) <= 200, "the mirror ends near true focus",
          std::to_string(end - kTrueFocus) + " steps");
    Check(ui.Saw("[AF]"), "its lines reach the core's UI sink");
    {
        std::lock_guard<std::mutex> lk(statusMu);
        Check(lastStatus.rfind("AF done:", 0) == 0, "and the panel would say it is done", lastStatus);
    }
    StopPipeline(core);
}

static void GroupRecord() {
    printf("record: 60 frames to SER, the record beside it, no drops\n");
    AppCore core; RecordingUiSink ui; core.SetUi(&ui);
    Check(StartPipeline(core), "the pipeline starts");

    const fs::path dir = fs::temp_directory_path() / "raduk_app_headless";
    std::error_code ec; fs::remove_all(dir, ec); fs::create_directories(dir, ec);
    CaptureConfig cfg;
    cfg.outputDir   = dir.string();
    cfg.filePrefix  = "Jupiter";
    cfg.limitType   = LimitType::Frames;
    cfg.limitFrames = 60;
    cfg.format      = CaptureFormat::SER;
    core.capturer.SetConfig(cfg);
    core.capturer.SetLogCallback([&ui](const std::string& s) { ui.Line(s); });
    std::atomic<bool> complete{false};
    std::string path;
    // Phase 153.2: started, serviced and finished through the controller.
    bool stack = false;
    core.capturer.SetOnComplete([&](const std::string& p, bool normal) {
        stack = core.recCtl.Complete(p, normal, true, false, false).stack;
        path = p; complete.store(true);
    });
    core.capture.SetFrameSink([&core](const FrameSlot* s) { core.capturer.SubmitFromCaptureThread(s); });

    Check(core.recCtl.Begin(kW, kH, 8, false), "a recording starts");
    AnalysisResult last{};
    const auto t0 = std::chrono::steady_clock::now();
    while (!complete.load() && std::chrono::steady_clock::now() - t0 < std::chrono::seconds(60)) {
        Pump(core, last);   // the loop keeps running beside a recording
        core.capturer.ServiceStop();   // 3.3.80: the main loop finishes a stop once RAM has drained
        // The render loop's part: the controller publishes the gate and
        // stops the run at the limit the capture thread raised.
        if (core.capturer.IsRecording()) {
            RecordingFrameView rv;
            rv.valid = last.valid; rv.centroidValid = last.centroidValid;
            rv.centroidX = (uint32_t)last.centroidX; rv.centroidY = (uint32_t)last.centroidY;
            rv.sharpnessPct = last.sharpnessPct; rv.seeingScore = last.seeingScore;
            const double fps = core.capture.Stats().fps.load();
            core.recCtl.Service(false, 0.0f, rv, core.capture.Stats().lastFrameTimestamp.load(),
                                fps > 0.01 ? 1.0 / fps : 0.0);
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    Check(complete.load(), "it stops at its frame limit");
    Check(core.capturer.FramesRecorded() == 60, "60 frames recorded",
          std::to_string(core.capturer.FramesRecorded()));
    std::error_code e2;
    const bool ser = !path.empty() && fs::exists(path, e2) && fs::file_size(path, e2) > 178u + 60u * kW * kH;
    Check(ser, "the SER is on disk with every frame", path);
    const std::string obs = path.empty() ? "" : ObservationPathFor(path);
    Check(!obs.empty() && fs::exists(obs, e2), "the observation record is beside it", obs);
    Check(stack && ui.Saw("[REC] stopped (frame/time limit reached)"),
          "the controller stopped it at the limit and would auto-stack it");
    const DropReport d = core.capturer.LastDropReport();
    Check(d.unexplained == 0, "no frame unexplained by the drop ledger",
          std::to_string(d.unexplained) + " unexplained of " + std::to_string(d.framesWritten));
    StopPipeline(core);
    fs::remove_all(dir, ec);
}

// Debt C3 (2026-12-15): the frame sink may be swapped while frames flow,
// and once SetFrameSink returns the old sink is not running and is never
// called again, so what it captured by reference may go. A sink that
// takes 40 ms makes the overlap certain: before the fix, clearing it
// returned while the call was still inside.
static void GroupSink() {
    printf("sink: the frame sink can be cleared while the camera runs\n");
    AppCore core; RecordingUiSink ui; core.SetUi(&ui);
    Check(StartPipeline(core), "the pipeline starts");
    std::atomic<int>  calls{0};
    std::atomic<bool> inside{false};
    core.capture.SetFrameSink([&](const FrameSlot*) {
        inside.store(true);
        std::this_thread::sleep_for(std::chrono::milliseconds(40));
        calls.fetch_add(1);
        inside.store(false);
    });
    const auto t0 = std::chrono::steady_clock::now();
    while (!(calls.load() >= 2 && inside.load()) &&
           std::chrono::steady_clock::now() - t0 < std::chrono::seconds(15))
        std::this_thread::yield();
    const bool wasInside = inside.load();
    Check(calls.load() >= 2 && wasInside, "frames reach a sink installed after Start",
          std::to_string(calls.load()) + " calls");
    core.capture.SetFrameSink(nullptr);
    Check(!inside.load(), "clearing it waits for the call already inside");
    const int after = calls.load();
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
    Check(calls.load() == after, "and the old sink is never called again",
          std::to_string(calls.load() - after) + " late calls");
    Check(core.capture.IsRunning(), "while the camera keeps running");
    StopPipeline(core);
}

// Debt C6: a camera whose SDK keeps returning an error that is neither a
// timeout nor a removal. Such calls return at once; the loop used to spin
// on them flat out and, when the wedge restart "succeeded" without frames,
// never re-opened the camera. A fake camera stands in for the SDK: every
// GetFrame fails at once until Reconnect is called, then frames flow.
namespace {
struct StuckCamera : ICamera {
    std::atomic<int>  calls{0}, restarts{0}, reconnects{0};
    std::atomic<bool> healthy{false};
    bool Open(int) override { return true; }
    void Close() override {}
    bool IsOpen() const override { return true; }
    bool SetRegion(int, int, int, ImageType) override { return true; }
    bool GetRegion(int& w, int& h, int& b, ImageType& t) const override {
        w = 8; h = 4; b = 1; t = ImageType::Raw8; return true; }
    bool SetStartPos(int, int) override { return true; }
    bool GetStartPos(int&, int&) const override { return true; }
    bool SetControlValue(ControlId, long, bool) override { return true; }
    long GetControlValue(ControlId) const override { return 0; }
    bool GetControlRange(ControlId, ControlRange&) const override { return false; }
    void SetGain(int) override {}
    void SetExposure(double) override {}
    bool StartVideoCapture() override { return true; }
    void StopVideoCapture() override {}
    bool RestartCapture() override { restarts++; return true; }   // says yes, errors go on
    bool IsCapturing() const override { return true; }
    bool Reconnect() override { reconnects++; healthy = true; return true; }
    bool GetFrame(uint8_t*, int, int, CaptureError& e) override {
        calls++;
        if (healthy) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            e = CaptureError::Success; return true;
        }
        e = CaptureError::Other; return false;
    }
    CameraInfo Describe() const override { return {}; }
    int   GetDroppedFrames() const override { return 0; }
    float GetTemperatureC() const override { return 0.0f; }
    int   CameraId() const override { return 0; }
};
} // namespace

static void GroupSdkError() {
    printf("sdkerror: a camera stuck on SDK errors backs off, then is re-opened\n");
    StuckCamera cam;
    RingBuffer ring;
    Check(ring.Allocate(4, 32), "a small ring");
    CaptureThread ct;
    Check(ct.Start(cam, ring, 5.0), "the capture loop starts");
    std::this_thread::sleep_for(std::chrono::seconds(1));
    const int firstSecond = cam.calls.load();
    // Before the fix: millions of calls a second. Now a growing pause,
    // capped at 200 ms; Windows rounds the short ones up to its tick.
    Check(firstSecond > 0 && firstSecond <= 60, "the loop pauses instead of spinning",
          std::to_string(firstSecond) + " SDK calls in the first second");
    const auto t0 = std::chrono::steady_clock::now();
    while ((cam.reconnects.load() == 0 || ct.Stats().framesCaptured.load() == 0) &&
           std::chrono::steady_clock::now() - t0 < std::chrono::seconds(12))
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    Check(cam.restarts.load() >= kReconnectAfterRestarts,
          "restarts come first, on the wedge clock",
          std::to_string(cam.restarts.load()) + " restarts");
    Check(cam.reconnects.load() == 1 && ct.Stats().reconnects.load() == 1,
          "then the camera is re-opened, once",
          std::to_string(cam.reconnects.load()) + " re-opens");
    Check(ct.Stats().framesCaptured.load() > 0, "and frames flow again",
          std::to_string(ct.Stats().framesCaptured.load()) + " frames");
    Check(ct.Stats().errors.load() > 0, "the errors are counted as errors, not timeouts");
    ct.Stop();
}

// Debt C8: Stop() used to wait out the SDK call in progress -- the whole
// per-call timeout, 10.5 s at a 5 s exposure -- on the UI thread, at every
// record start and format change. A fake camera stands in for a 5 s
// exposure: a frame every 5 s, each GetFrame waiting as long as it is told.
namespace {
struct SlowCamera : StuckCamera {
    std::atomic<int> longestAskMs{0};
    std::chrono::steady_clock::time_point next = std::chrono::steady_clock::now()
                                               + std::chrono::milliseconds(5000);
    bool GetFrame(uint8_t*, int, int timeoutMs, CaptureError& e) override {
        calls++;
        if (timeoutMs > longestAskMs.load()) longestAskMs = timeoutMs;
        const auto deadline = std::chrono::steady_clock::now()
                            + std::chrono::milliseconds(timeoutMs);
        if (next <= deadline) {
            std::this_thread::sleep_until(next);
            next += std::chrono::milliseconds(5000);
            e = CaptureError::Success; return true;
        }
        std::this_thread::sleep_until(deadline);
        e = CaptureError::Timeout; return false;
    }
};
} // namespace

static void GroupStop() {
    printf("stop: stopping the capture loop at a 5 s exposure does not wait out the frame\n");
    SlowCamera cam;
    RingBuffer ring;
    Check(ring.Allocate(4, 32), "a small ring");
    CaptureThread ct;
    Check(ct.Start(cam, ring, 5000.0), "the capture loop starts at a 5 s exposure");
    const auto t0 = std::chrono::steady_clock::now();
    while (ct.Stats().framesCaptured.load() == 0 &&
           std::chrono::steady_clock::now() - t0 < std::chrono::seconds(8))
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    Check(ct.Stats().framesCaptured.load() == 1, "the 5 s frame still arrives, in slices",
          std::to_string(ct.Stats().framesCaptured.load()) + " frames");
    Check(ct.Stats().timeouts.load() == 0, "a slice that times out is not a frame timeout",
          std::to_string(ct.Stats().timeouts.load()) + " timeouts");
    Check(cam.longestAskMs.load() <= kStopCheckMs, "no SDK wait longer than the stop check",
          std::to_string(cam.longestAskMs.load()) + " ms");
    std::this_thread::sleep_for(std::chrono::milliseconds(1500));   // mid-wait for the next frame
    const auto s0 = std::chrono::steady_clock::now();
    ct.Stop();
    const double stopMs = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - s0).count();
    char b[64]; snprintf(b, sizeof(b), "%.0f ms", stopMs);
    Check(stopMs < kStopCheckMs + 150, "Stop returns within the stop check", b);

    // The write buffer's page walk reaches every page and the last byte.
    std::vector<uint8_t> buf(3 * WriteBuffer::kPageBytes + 17, 0xAB);
    WriteBuffer::TouchPages(buf.data(), buf.size());
    bool pagesZero = true;
    for (size_t off = 0; off < buf.size(); off += WriteBuffer::kPageBytes)
        pagesZero = pagesZero && buf[off] == 0;
    Check(pagesZero && buf.back() == 0 && buf[1] == 0xAB,
          "the write buffer touches one byte a page and the last byte");
}

// Debt C4: the window's side jobs (core/WorkerSet.h) are joined at close,
// and a job asleep before posting a message wakes and leaves at once.
static void GroupWorkers() {
    printf("workers: the window's side jobs are joined at close, sleepers wake\n");
    std::atomic<int> posted{0}, finished{0};
    auto t0 = std::chrono::steady_clock::now();
    double joinMs = 0;
    size_t waited = 0;
    {
        WorkerSet w;
        // Two "wait, then post" jobs, as after a GoTo (3 s) or a framing shot (5 s).
        Check(w.Spawn([&] { if (w.SleepFor(3000)) posted++; }), "a 3 s wait-then-post job starts");
        Check(w.Spawn([&] { if (w.SleepFor(5000)) posted++; }), "a 5 s wait-then-post job starts");
        // A job doing real work, as the retro save does: it must finish whole.
        Check(w.Spawn([&] {
            std::this_thread::sleep_for(std::chrono::milliseconds(400));
            finished++;
        }), "a 400 ms job that must finish starts");
        // Finished jobs are reaped as new ones start, not kept forever.
        for (int i = 0; i < 50; ++i) w.Spawn([&] { finished++; });
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        w.Spawn([] {});
        Check(w.Running() <= 4, "finished jobs do not pile up",
              std::to_string(w.Running()) + " still running");
        t0 = std::chrono::steady_clock::now();
        waited = w.StopAndJoin();
        joinMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        Check(!w.Spawn([&] { posted++; }), "nothing new starts once closing");
        Check(w.StopAndJoin() == 0, "closing twice is harmless");
    }
    char b[64]; snprintf(b, sizeof(b), "%.0f ms, %zu waited for", joinMs, waited);
    Check(joinMs < 1000, "close waits for the working job, not the sleepers", b);
    Check(posted.load() == 0, "the sleepers left without posting");
    Check(finished.load() == 51, "every working job ran to the end",
          std::to_string(finished.load()) + " of 51");
}

// Debt S2: the ASCOM path's heartbeat watchdog (core/HeartbeatWatchdog.h).
// The rule first, then the thread with short times: no fire before the
// first beat, one fire when beats stop, none while paused, and a second
// fire only after beats came back and stopped again.
static void GroupWatchdog() {
    printf("watchdog: a mount is stopped once the window stops beating\n");
    using V = HeartbeatWatchdog::Verdict;
    Check(HeartbeatWatchdog::Decide(0, 99999, 8000, false, false) == V::Quiet, "not armed before the first beat");
    Check(HeartbeatWatchdog::Decide(1000, 9000, 8000, false, false) == V::Quiet, "8 s exactly is not stale");
    Check(HeartbeatWatchdog::Decide(1000, 9001, 8000, false, false) == V::Fire, "past 8 s fires");
    Check(HeartbeatWatchdog::Decide(1000, 20000, 8000, false, true) == V::Quiet, "fires once, not every look");
    Check(HeartbeatWatchdog::Decide(1000, 20000, 8000, true, false) == V::Quiet, "a pause holds it");
    Check(HeartbeatWatchdog::Decide(19000, 20000, 8000, false, true) == V::Restored, "beats back resets it");

    std::atomic<int> fires{0};
    std::atomic<long long> stale{0};
    HeartbeatWatchdog wd;
    wd.Start([&](long long ms) { stale.store(ms); fires++; }, 200, 20);
    std::this_thread::sleep_for(std::chrono::milliseconds(400));
    Check(fires.load() == 0, "no fire while never beaten");
    for (int i = 0; i < 20; ++i) { wd.Beat(); std::this_thread::sleep_for(std::chrono::milliseconds(20)); }
    Check(fires.load() == 0 && !wd.Fired(), "no fire while beating");
    std::this_thread::sleep_for(std::chrono::milliseconds(600));
    Check(fires.load() == 1 && wd.Fired(), "one fire once the beats stop",
          std::to_string(fires.load()) + " fires");
    Check(stale.load() > 200 && stale.load() < 600, "it says how long the beats were missing",
          std::to_string(stale.load()) + " ms");
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
    Check(fires.load() == 1, "still one fire while stale");
    wd.Beat();
    std::this_thread::sleep_for(std::chrono::milliseconds(150));
    Check(!wd.Fired(), "beats back reset it");
    wd.Pause();
    std::this_thread::sleep_for(std::chrono::milliseconds(400));
    Check(fires.load() == 1, "no fire while paused");
    wd.Resume();
    std::this_thread::sleep_for(std::chrono::milliseconds(600));
    Check(fires.load() == 2, "a second stall fires again", std::to_string(fires.load()) + " fires");
    const auto t0 = std::chrono::steady_clock::now();
    wd.Stop();
    const double stopMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    Check(!wd.Running() && stopMs < 100, "it stops at once", std::to_string((int)stopMs) + " ms");
}

int main(int argc, char** argv) {
    _putenv("RADUK_EMU_NEXSTAR=1");
    const std::string g = argc > 1 ? argv[1] : "all";
    printf("Application core, headless (phase 153.0): %s\n", g.c_str());
    bool ran = false;
    if (g == "all" || g == "connect") { GroupConnect(); ran = true; }
    if (g == "all" || g == "focus")   { GroupFocus();   ran = true; }
    if (g == "all" || g == "record")  { GroupRecord();  ran = true; }
    if (g == "all" || g == "sink")    { GroupSink();    ran = true; }
    if (g == "all" || g == "sdkerror") { GroupSdkError(); ran = true; }
    if (g == "all" || g == "stop")    { GroupStop();    ran = true; }
    if (g == "all" || g == "workers") { GroupWorkers(); ran = true; }
    if (g == "all" || g == "watchdog") { GroupWatchdog(); ran = true; }
    if (!ran) { printf("unknown group '%s': connect, focus, record, sink, sdkerror, stop, workers, watchdog or all\n", g.c_str()); return 2; }
    if (g_fail) { printf("app_headless: %d FAILED\n", g_fail); return 1; }
    printf("app_headless: all passed\n");
    return 0;
}
