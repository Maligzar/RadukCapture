// ============================================================
//  Autofocus on Saturn (2026-11-07)
//
//  At the rig that night the sharpness score ran ~2400 against a
//  ceiling of 1000, so the percentage autofocus was fed sat at 100%
//  for every position near focus. The V-curve had a flat top, and five
//  of eight runs ended "not bracketed" and drove the focuser to the end
//  of the sweep, away from focus.
//
//  A synthetic curve shaped like that night's: true focus 169000, the
//  uncapped score ~240% at focus, falling over a few thousand steps,
//  with seeing noise on every frame. Fed the CAPPED score (as before)
//  the routine is shown to miss; fed the uncapped score, from near
//  focus and from 4000 and 8000 steps off, it must land within 400.
//
//  2026-12-13: the 22 runs below are independent (each opens its own
//  emulated focuser and routine, with its own clock, random numbers and
//  fade), and nearly all of their time is waiting on the emulated motor,
//  which on a Windows runner moves about 640 steps a second. One after
//  another they took about 18 minutes on CI. Now they all run at once and
//  the checks are read afterwards, in the same order and with the same
//  limits, so the test takes about as long as its longest run. Each run's
//  log is kept apart and printed with its case, as before.
//  RADUK_AF_SATURN_JOBS=1 runs them one at a time again.
// ============================================================

#define RADUK_EMULATOR 1
#include "core/AutofocusRoutine.h"

#include <atomic>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <mutex>
#include <string>
#include <vector>
#include <cmath>
#include <cstdio>
#include <random>
#include <thread>

using namespace raduk::core;

static int g_fail = 0;
#define CHECK(c, ...) do { if (!(c)) { ++g_fail; std::printf("  FAIL %s:%d  ", __FILE__, __LINE__); \
    std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

static constexpr int kFocus = 169000;

static float Score(int pos, std::mt19937& rng, bool capped) {
    const double d = (pos - kFocus) / 1800.0;
    double s = 6.0 + 235.0 / (1.0 + d * d);
    std::normal_distribution<double> seeing(1.0, 0.06);
    s *= seeing(rng);
    if (capped && s > 100.0) s = 100.0;
    return (float)s;
}

// Phase 145: the edge metric the fine pass reads. Narrower than the HFD
// score near focus (what tests/focus_metric_compare.cpp measured), with
// more single-frame scatter, which the fine pass's 75th percentile of 20
// frames absorbs.
static float EdgeScore(int pos, std::mt19937& rng) {
    const double d = (pos - kFocus) / 350.0;
    double s = 0.5 + 60.0 / (1.0 + d * d);
    std::normal_distribution<double> seeing(1.0, 0.15);
    s *= seeing(rng);
    return (float)(s < 0 ? 0 : s);
}

// A Jupiter-sized disc: HFD barely moves near focus, so the coarse score
// has a flat top a few thousand steps wide (quartic, not quadratic).
static float FlatScore(int pos, std::mt19937& rng) {
    const double d = (pos - kFocus) / 2600.0;
    double s = 6.0 + 235.0 / (1.0 + d * d * d * d);
    std::normal_distribution<double> seeing(1.0, 0.06);
    return (float)(s * seeing(rng));
}

struct RunOpts {
    bool fine = true;        // the fine pass (phase 145)
    bool feedEdge = true;    // false: no edge scores arrive (the fallback)
    bool flat = false;       // the Jupiter-like flat-topped coarse score
    bool fineOnly = false;   // the Moon: no coarse sweep
    int  dir = 1;            // FocuserFinalDirection
    double edgeFadePerSec = 0.0;   // a fade the edge scores alone see (the fine pass)
};

// One run's outcome. Phase 155.4b: its diagnostics are copied in the
// completion callback (the sweep's thread), as the app reads them.
struct RunResult {
    int end = 0;                 // where the mirror ended
    std::string msg;
    int measured = -1;           // MeasuredBacklash()
    AFDiagnostics diag;
    int fadeCorrected = 0;       // "scores detrended" lines (161.4a's repeat check)
    bool finished = false;
    double secs = 0.0;
    std::string log;             // this run's lines, printed with its case
};

// Every log line of a run goes to that run's own log. The routine's own
// lines come through its sink; the lines it and the emulator write through
// CoreLog are routed by the thread that wrote them, which each of a run's
// threads names the first time it logs. A line from a thread no run has
// named yet goes straight to stdout.
static std::mutex g_logMx;
static thread_local RunResult* tl_run = nullptr;
static void AppendLog(RunResult* r, const char* s) {
    std::lock_guard<std::mutex> lk(g_logMx);
    if (r) r->log += s;
    else { std::fputs(s, stdout); std::fflush(stdout); }
}

// slack > 0: the knob's slack (phase 139). The score follows the MIRROR,
// and the result is where the mirror ends up, which is what the image
// shows; autofocus is given the same figure as its backlash.
struct RunSpec {
    int start;
    bool capped = false;
    double fadePerSec = 0.0;
    int slack = 0;
    RunOpts o = {};
};

static void Run(const RunSpec& s, RunResult& out) {
    const int start = s.start; const bool capped = s.capped;
    const double fadePerSec = s.fadePerSec; const int slack = s.slack;
    const RunOpts o = s.o;
    tl_run = &out;
    const auto tRun = std::chrono::steady_clock::now();
    EAFFocuser f;
    f.Open(0);
    f.SetSimulatedSlack(slack);
    f.MoveTo(start);
    while (f.IsMoving()) std::this_thread::sleep_for(std::chrono::milliseconds(5));

    AutofocusRoutine af;
    af.SetFocuser(&f);
    AutofocusParams p;
    p.settleMs = 50;
    if (slack > 0) p.backlash = slack;
    p.fineStage = o.fine;
    p.finalDir = o.dir;
    af.SetParams(p);
    af.SetLogger([&out](const char* s) {
        tl_run = &out;   // the sweep's thread
        if (std::strstr(s, "scores detrended")) ++out.fadeCorrected;   // 161.4a's repeat check
        // Every line, as before phase 155 sent Emit to the sink alone:
        // the V-curve and the A/B are what a CI failure is read from.
        AppendLog(&out, s);
    });
    std::atomic<bool> done{false};
    AFResult res;
    af.SetOnComplete([&](AFResult r) { tl_run = &out; res = r; out.diag = af.Diagnostics(); done.store(true); });

    std::mt19937 rng(start * 7 + (capped ? 1 : 0));
    std::mt19937 rngE(start * 13 + 5);
    std::atomic<bool> feed{true};
    const auto t0 = std::chrono::steady_clock::now();
    std::thread feeder([&] {
        tl_run = &out;
        while (feed.load()) {
            // A target fading as Saturn did on 2026-11-08 (dew or haze):
            // the score falls with time, whatever the focus.
            const double el = std::chrono::duration<double>(
                std::chrono::steady_clock::now() - t0).count();
            const float fade = (float)std::exp(-fadePerSec * el);
            const int opt = f.GetOpticalPosition();
            af.SubmitSharpness((o.flat ? FlatScore(opt, rng) : Score(opt, rng, capped)) * fade, true, 120);
            for (int k = 0; k < 3; ++k) {   // the edge metric arrives faster
                if (o.feedEdge && af.WantsFastScores())
                    af.SubmitFastScore(EdgeScore(f.GetOpticalPosition(), rngE) * fade *
                                       (float)std::exp(-o.edgeFadePerSec * el));
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
            }
        }
    });
    af.Start(start, o.fineOnly);
    // How long the harness waits for a run to finish: five minutes. It was
    // one. That is a wait, not a tolerance: on a Windows runner the
    // emulated motor is about ten times slower than under wine (Sleep(1)
    // is the 15.6 ms timer tick), a run from 8000 steps off with three
    // sweeps takes most of a minute there, and since 161.4a the fine pass
    // reverses at every point. When the wait ran out the routine was
    // destroyed mid-sweep and the position it happened to be at was
    // judged as its answer ("Aborted by user", +1000 steps).
    for (int i = 0; i < 30000 && !done.load(); ++i)
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    feed.store(false);
    feeder.join();
    out.finished = done.load();
    out.msg = res.message;
    out.measured = af.MeasuredBacklash();
    out.end = f.GetOpticalPosition();
    out.secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - tRun).count();
}

// ── The runs, all at once ────────────────────────────────────
static std::vector<RunSpec> g_specs;
static std::vector<std::unique_ptr<RunResult>> g_results;
static std::vector<bool> g_printed;

static int Add(RunSpec s) { g_specs.push_back(s); return (int)g_specs.size() - 1; }

static void RunAll() {
    const int n = (int)g_specs.size();
    g_results.clear();
    for (int i = 0; i < n; ++i) g_results.push_back(std::make_unique<RunResult>());
    g_printed.assign(n, false);
    int jobs = n;
    if (const char* e = std::getenv("RADUK_AF_SATURN_JOBS")) { const int j = std::atoi(e); if (j > 0) jobs = j; }
    if (jobs > n) jobs = n;
    std::printf("running %d autofocus runs, %d at a time\n", n, jobs);
    std::fflush(stdout);
    std::atomic<int> next{0}, finished{0};
    const auto t0 = std::chrono::steady_clock::now();
    std::vector<std::thread> workers;
    for (int w = 0; w < jobs; ++w) workers.emplace_back([&] {
        for (int i; (i = next.fetch_add(1)) < n; ) {
            Run(g_specs[i], *g_results[i]);
            tl_run = nullptr;
            // A line as each run ends, so a run watched from outside
            // does not look hung (phase 157's note on this test).
            std::lock_guard<std::mutex> lk(g_logMx);
            std::printf("  run %2d finished (%d of %d) in %.0f s, from %d\n", i + 1,
                        finished.fetch_add(1) + 1, n, g_results[i]->secs, g_specs[i].start);
            std::fflush(stdout);
        }
    });
    for (auto& t : workers) t.join();
    std::printf("all %d runs took %.0f s\n\n", n,
                std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
}

// Run i's outcome, its log printed first (once), where its case reads it.
static const RunResult& R(int i) {
    const RunResult& r = *g_results[i];
    if (!g_printed[i]) {
        g_printed[i] = true;
        std::printf("%s", r.log.c_str());
        if (!r.finished) { ++g_fail; std::printf("  FAIL the run from %d did not finish in five minutes\n", g_specs[i].start); }
    }
    return r;
}

int main() {
    raduk::core::CoreLogHook() = [](const char* line) { AppendLog(tl_run, line); };

    struct Case { const char* name; int start; };
    const Case cases[] = { { "near focus", kFocus + 700 },
                           { "4000 steps off", kFocus - 4000 },
                           { "8000 steps off", kFocus + 8000 } };

    // Every run first, in the order the cases read them.
    const int r1 = Add({ kFocus + 700, true });
    int r2[3], r4[3], r8[3];
    for (int k = 0; k < 3; ++k) r2[k] = Add({ cases[k].start });
    const int r3 = Add({ kFocus - 1500, false, 0.15 });
    for (int k = 0; k < 3; ++k) r4[k] = Add({ cases[k].start, false, 0.0, 400 });
    const int starts5[2] = { kFocus + 900, kFocus - 2500 };
    int r5c[2], r5b[2], r9[2], r9b[2];
    {
        RunOpts coarse; coarse.flat = true; coarse.fine = false;
        RunOpts both;   both.flat = true;
        for (int k = 0; k < 2; ++k) {
            r5c[k] = Add({ starts5[k], false, 0.0, 0, coarse });
            r5b[k] = Add({ starts5[k], false, 0.0, 0, both });
        }
    }
    RunOpts noEdge; noEdge.feedEdge = false;
    const int r6 = Add({ kFocus + 700, false, 0.0, 0, noEdge });
    RunOpts moon; moon.fineOnly = true;
    const int r7 = Add({ kFocus + 800, false, 0.0, 0, moon });
    RunOpts inward; inward.dir = -1;
    for (int k = 0; k < 3; ++k) r8[k] = Add({ cases[k].start, false, 0.0, 400, inward });
    RunOpts flat; flat.flat = true;
    RunOpts edgeFade; edgeFade.flat = true; edgeFade.edgeFadePerSec = 0.06;
    for (int k = 0; k < 2; ++k) r9[k]  = Add({ starts5[k], false, 0.02, 0, flat });
    for (int k = 0; k < 2; ++k) r9b[k] = Add({ starts5[k], false, 0.0, 0, edgeFade });
    const int r10 = Add({ kFocus + 3000, false, 0.0, 0, moon });

    RunAll();

    std::printf("1. the capped score, as fed until now\n");
    {
        const RunResult& r = R(r1);
        const int end = r.end;
        std::printf("   from %d ended at %d (%+d from focus) %s\n",
                    kFocus + 700, end, end - kFocus, r.msg.c_str());
        CHECK(std::abs(end - kFocus) > 400 || !r.msg.empty(),
              "the capped score was expected to struggle (ended %+d)", end - kFocus);
    }

    std::printf("2. the uncapped score\n");
    for (int k = 0; k < 3; ++k) {
        const Case& c = cases[k];
        const RunResult& r = R(r2[k]);
        const int end = r.end;
        std::printf("   %-15s from %d ended at %d (%+d from focus) %s\n",
                    c.name, c.start, end, end - kFocus, r.msg.c_str());
        CHECK(std::abs(end - kFocus) <= 400, "%s: ended %+d steps from focus",
              c.name, end - kFocus);
    }

    std::printf("3. the target fades through the sweep\n");
    {
        const RunResult& r = R(r3);
        const int end = r.end;
        std::printf("   from %d ended at %d (%+d from focus) %s\n",
                    kFocus - 1500, end, end - kFocus, r.msg.c_str());
        CHECK(std::abs(end - kFocus) <= 500, "fading: ended %+d steps from focus",
              end - kFocus);
    }

    std::printf("4. the knob's slack (phase 139): 400 steps\n");
    int measSum = 0, measN = 0;
    for (int k = 0; k < 3; ++k) {
        const Case& c = cases[k];
        const RunResult& r = R(r4[k]);
        const int end = r.end, meas = r.measured;
        std::printf("   %-15s from %d: mirror ended at %d (%+d from focus), backlash measured %d %s\n",
                    c.name, c.start, end, end - kFocus, meas, r.msg.c_str());
        CHECK(std::abs(end - kFocus) <= 400, "%s with slack: mirror ended %+d from focus",
              c.name, end - kFocus);
        // A diagnostic, not the position: one sweep at 600-step spacing
        // read this 400-step slack anywhere from 230 to 740 over repeated
        // runs (the near-focus start reads high), which is why the log
        // asks for several sweeps that agree before FocuserBacklashSteps
        // is set. This catches a missing or wrong-signed reading.
        // 2026-11-13, CI on #152: one sweep read 9 with focus landing
        // exactly, because a single reading depends on where the noisy
        // out and back vertices fall; the range per sweep was flaky.
        // What the code promises is that several sweeps agree, so: each
        // reading is present and not wrong-signed, and their mean reads
        // the slack.
        // 2026-12-12, CI on master 52e0e99: one sweep read -4 with focus
        // landing 4 steps off, and the per-sweep check failed. A single
        // reading's noise is hundreds of steps either way (with no slack
        // at all, the same run reads anything from -917 to +41), so a
        // reading near zero is noise, not a wrong sign; a wrong sign is
        // the mean coming out near -400, which the check below catches.
        // So each sweep: a reading is present (-1 is "none") and inside
        // the sweep's own span; every reading counts toward the mean.
        CHECK(meas != -1 && meas > -1200 && meas < 1200, "%s: the sweep reported a slack (%d)", c.name, meas);
        CHECK(r.diag.backlashThisSweep == meas, "%s: 155.4b's per-sweep backlash agrees (%d against %d)",
              c.name, r.diag.backlashThisSweep, meas);
        if (meas != -1) { measSum += meas; ++measN; }
    }
    {
        const int mean = measN ? measSum / measN : -1;
        std::printf("   mean of the sweeps' backlash readings: %d (slack 400)\n", mean);
        CHECK(mean > 100 && mean < 900, "the sweeps' mean reads the slack (%d)", mean);
    }

    // ── Phase 145: the fine pass ──────────────────────────────
    std::printf("5. a Jupiter-sized disc: the coarse curve has a flat top\n");
    {
        int worstC = 0, worstF = 0;
        for (int k = 0; k < 2; ++k) {
            const int st = starts5[k];
            const int c = R(r5c[k]).end;
            const RunResult& rb = R(r5b[k]);
            const int b = rb.end;
            const AFDiagnostics& d = rb.diag;
            // 155.4b: the fine pass's figures, as the validation log reads them.
            CHECK(d.coarsePeak >= 0 && d.finePasses >= 1, "from %d: the coarse peak and a fine pass are recorded", st);
            if (d.fineUsed) {
                CHECK(d.finePeak >= 0 && d.finePos.size() >= 3 &&
                      d.finePos.size() == d.fineScore.size() &&
                      d.fineScore.size() == d.fineSpread.size(),
                      "from %d: the fine curve recorded whole (%zu points)", st, d.finePos.size());
                CHECK(!d.fadeAction.empty() && d.fadeRatio > 0.0f,
                      "from %d: the fade check recorded ('%s', x%.2f)", st, d.fadeAction.c_str(), d.fadeRatio);
                bool spreadOk = true;
                for (float sp : d.fineSpread) spreadOk = spreadOk && sp >= 0.0f && sp < 1.0f;
                CHECK(spreadOk, "from %d: each point's spread is a sane fraction", st);
            }
            std::printf("   from %d: coarse alone %+d, with the fine pass %+d %s\n",
                        st, c - kFocus, b - kFocus, rb.msg.c_str());
            worstC = (std::max)(worstC, std::abs(c - kFocus));
            worstF = (std::max)(worstF, std::abs(b - kFocus));
        }
        CHECK(worstF <= 150, "with the fine pass, worst %d steps from focus", worstF);
        CHECK(worstF < worstC || worstC <= 150, "the fine pass did not improve on the coarse (%d against %d)",
              worstF, worstC);
    }

    std::printf("6. no edge scores arrive: the coarse result stands\n");
    {
        const RunResult& r = R(r6);
        const int end = r.end;
        std::printf("   ended %+d from focus %s\n", end - kFocus, r.msg.c_str());
        CHECK(std::abs(end - kFocus) <= 400, "fallback: ended %+d steps from focus", end - kFocus);
        CHECK(!r.diag.fineUsed && r.diag.finePeak == -1 && r.diag.coarsePeak >= 0,
              "fallback: recorded as the coarse result, no fine peak");
    }

    std::printf("7. the Moon: the fine pass alone\n");
    {
        const RunResult& r = R(r7);
        const int end = r.end;
        std::printf("   from %d ended %+d from focus %s\n", kFocus + 800, end - kFocus, r.msg.c_str());
        CHECK(std::abs(end - kFocus) <= 150, "fine only: ended %+d steps from focus", end - kFocus);
        CHECK(r.diag.coarsePeak == -1 && r.diag.fineUsed && r.diag.finePeak >= 0,
              "fine only: no coarse peak recorded, the fine one is");
    }

    std::printf("8. finishing inward (FocuserFinalDirection=in), 400 steps of slack\n");
    for (int k = 0; k < 3; ++k) {
        const Case& c = cases[k];
        const RunResult& r = R(r8[k]);
        const int end = r.end;
        std::printf("   %-15s from %d: mirror ended %+d from focus %s\n", c.name, c.start, end - kFocus, r.msg.c_str());
        CHECK(std::abs(end - kFocus) <= 200, "%s inward: mirror ended %+d from focus", c.name, end - kFocus);
    }

    // ── Phase 145.5 ──────────────────────────────────────────
    std::printf("9. the target fades through both stages (2%% a second)\n");
    {
        int worst = 0;
        for (int k = 0; k < 2; ++k) {
            const RunResult& r = R(r9[k]);
            const int end = r.end;
            std::printf("   from %d ended %+d from focus %s\n", starts5[k], end - kFocus, r.msg.c_str());
            worst = (std::max)(worst, std::abs(end - kFocus));
        }
        CHECK(worst <= 150, "fading through the fine pass: worst %d steps from focus", worst);
    }
    std::printf("9b. a fade the fine pass itself sees: 6%% a second on the edge scores\n");
    {
        int worst = 0;
        int logged = 0, diagCorrected = 0;
        for (int k = 0; k < 2; ++k) {
            const RunResult& r = R(r9b[k]);
            const int end = r.end;
            diagCorrected += r.diag.fadesCorrected;
            logged += r.fadeCorrected;
            std::printf("   from %d ended %+d from focus %s\n", starts5[k], end - kFocus, r.msg.c_str());
            worst = (std::max)(worst, std::abs(end - kFocus));
        }
        // Phase 161.4: the fine pass visits its points centre-out and
        // detrends a steady change in the logarithm. Whether it had to
        // depends on how long the pass ran on this machine; what is
        // asserted is the result.
        std::printf("   fine passes detrended for a steady change: %d\n", logged);
        CHECK(diagCorrected == logged,
              "155.4b: every detrended pass is recorded (%d recorded, %d logged)", diagCorrected, logged);
        CHECK(worst <= 150, "a fade inside the fine pass: worst %d steps from focus", worst);
    }

    std::printf("10. the Moon from 3000 steps off, beyond the fine span\n");
    {
        const RunResult& r = R(r10);
        const int st = kFocus + 3000;
        const int end = r.end;
        std::printf("   from %d ended %+d from focus %s\n", st, end - kFocus, r.msg.c_str());
        CHECK(std::abs(end - kFocus) <= std::abs(st - kFocus),
              "it never ends further from focus than it began (%+d)", end - kFocus);
        CHECK(std::abs(end - kFocus) <= 150 || !r.msg.empty(),
              "either it focused, or it said why not (%+d, '%s')", end - kFocus, r.msg.c_str());
    }

    raduk::core::CoreLogHook() = nullptr;
    if (g_fail) { std::printf("autofocus_saturn: %d FAILED\n", g_fail); return 1; }
    std::printf("autofocus_saturn: all passed\n");
    return 0;
}
