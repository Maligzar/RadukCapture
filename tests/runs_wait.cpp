// runs_wait: RUNS says what it is waiting for (2026-12-06).
//
// The owner's report 20261206_015626: "Runs is not starting a Record after
// the first Run". Run 1 ended at 01:54:33; after the 15 s gap the sequence
// waited for the seeing (130.6 against tonight's best 205.1, under the 80%
// bar) for up to 3 minutes, and nothing on screen said so but a toast.
// Waiting for the disk and for a lost target said nothing at all.
//
// This drives the runner through that night and checks the readout the
// buttons and the log are given.
#include "core/AutorunRunner.h"

#include <cstdio>
#include <string>

using namespace raduk::core;
using AR = AutorunRunner;

static int g_fail = 0;
static void Check(bool ok, const char* what, const std::string& got = "") {
    std::printf("  [%s] %-66s %s\n", ok ? "PASS" : "FAIL", what, got.c_str());
    if (!ok) ++g_fail;
}

struct Night {
    AR ar;
    double now = 1000.0;
    bool recording = false, seeing = true, target = true, flushing = false;
    double until = 0.0;
    AR::Config cfg() {
        AR::Config c;
        c.runs = 5; c.runSec = 194.8; c.gapSec = 15.0; c.refocusEvery = 0;
        c.holdForSeeing = true; c.seeingHoldSec = 180.0;
        return c;
    }
    void Tick(double dt) {
        now += dt;
        if (recording && now >= until) recording = false;
        AR::Inputs in;
        in.recording = recording;
        if (ar.AboutToCheck(now)) {
            in.targetSeen = target; in.altDeg = 50.0; in.diskHasRoom = true;
            in.seeingOpen = seeing; in.flushing = flushing;
        }
        if (ar.Tick(now, in) == AR::Action::StartRun) { recording = true; until = now + cfg().runSec; }
    }
    std::string Text() { return RunsWaitText(ar.WaitInfo(now)); }
};

int main() {
    std::printf("RUNS says what it waits for (2026-12-06)\n");
    {
        Night n;
        Check(n.ar.Start(n.cfg(), n.now), "a sequence starts");
        n.Tick(0.5);
        Check(n.recording && n.Text().empty(), "run 1 records at once, nothing shown as waiting", n.Text());
        // Run 1 ends (01:54:33 in the report); the seeing has gone soft.
        n.seeing = false;
        while (n.recording) n.Tick(0.5);
        Check(n.Text() == "GAP 0:15", "after the run: the 15 s gap, counting", n.Text());
        for (int i = 0; i < 31; ++i) n.Tick(0.5);
        Check(n.Text() == "SEEING 3:00", "then the seeing wait, with its 3 minutes", n.Text());
        Check(RunsWaitLine(n.ar.WaitInfo(n.now), 2).find("waits for the seeing: 180 s at most") != std::string::npos,
              "and the log says so, with the way out (AutorunSeeingPct=0)", RunsWaitLine(n.ar.WaitInfo(n.now), 2));
        for (int i = 0; i < 196; ++i) n.Tick(0.5);
        Check(n.Text() == "SEEING 1:22", "98 s later (the report's moment): 1:22 left", n.Text());
        for (int i = 0; i < 166; ++i) n.Tick(0.5);
        Check(n.recording && n.Text().empty(), "at 3 minutes it goes anyway: run 2 records", n.Text());
    }
    {
        Night n;
        AR::Config c = n.cfg(); c.holdForSeeing = false;   // AutorunSeeingPct=0
        n.ar.Start(c, n.now);
        n.Tick(0.5);
        n.seeing = false;
        while (n.recording) n.Tick(0.5);
        for (int i = 0; i < 31; ++i) n.Tick(0.5);
        Check(n.recording, "AutorunSeeingPct=0: run 2 starts right after the gap, whatever the seeing");
    }
    {
        Night n;
        n.ar.Start(n.cfg(), n.now);
        n.Tick(0.5);
        n.flushing = true;
        while (n.recording) n.Tick(0.5);
        for (int i = 0; i < 31; ++i) n.Tick(0.5);
        Check(n.Text() == "WRITING", "the last run still going to disk: WRITING", n.Text());
        Check(RunsWaitLine(n.ar.WaitInfo(n.now), 2).find("finish writing") != std::string::npos,
              "and the log says so (it used to say nothing)");
        n.flushing = false;
        n.Tick(0.5);
        Check(n.recording, "written: run 2 records");
    }
    {
        Night n;
        n.ar.Start(n.cfg(), n.now);
        n.Tick(0.5);
        n.target = false;
        while (n.recording) n.Tick(0.5);
        for (int i = 0; i < 31; ++i) n.Tick(0.5);
        Check(n.Text() == "NO TARGET 2:00", "the planet out of the frame: NO TARGET, 2 minutes", n.Text());
        Check(RunsWaitLine(n.ar.WaitInfo(n.now), 2).find("then the sequence ends") != std::string::npos,
              "and the log says what happens at the end of it");
    }
    {
        AR::WaitState w; w.what = AR::Wait::Seeing; w.secLeft = 0.2;
        Check(RunsWaitText(w) == "SEEING 0:01", "the last part of a second shows as 0:01, never 0:00 while waiting", RunsWaitText(w));
    }

    if (g_fail) { std::printf("runs_wait: %d FAILED\n", g_fail); return 1; }
    std::printf("runs_wait: all passed\n");
    return 0;
}
