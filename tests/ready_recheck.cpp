// ============================================================
//  READY's "Re-check now" (core/ReadyRecheck.h, gui/ReadinessDialog.h)
//
//  Phase 199.4. The owner: "whenever I have tried to use the recheck
//  button it never works". The button repainted cached values with
//  nothing to show it ran, and the dialog's own loop starved the mount's
//  watchdog. Now:
//    1. a press waits for a new answer from the hand control, and ends
//       ALIGNED or NOT aligned from that answer;
//    2. no answer in 5 s ends as "did not answer", not as a guess;
//    3. a backend with nothing to count gives its own view at once;
//    4. no mount connected says so;
//    5. the end line names the result and, when not aligned, what to do;
//    6. the glow breathes only while the re-check runs;
//    7. the dialog feeds the heartbeat and main.cpp wires it to the mount.
// ============================================================

#include "core/ReadyRecheck.h"
#include "core/BusyGlow.h"

#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

using namespace raduk::core::recheck;

static int g_fail = 0;
static void Check(bool ok, const char* what, const std::string& why = "") {
    printf("  %s %s%s%s\n", ok ? "ok  " : "FAIL", what, why.empty() ? "" : ": ", why.c_str());
    if (!ok) ++g_fail;
}
static bool Has(const std::string& s, const char* t) { return s.find(t) != std::string::npos; }

static std::string ReadSrc(const char* rel) {
    const char* pre[] = { "", "../", "../../", "../../../", "../../../../" };
    for (const char* p : pre) {
        std::ifstream f(std::string(p) + rel, std::ios::binary);
        if (f) { std::stringstream ss; ss << f.rdbuf(); return ss.str(); }
    }
    return "";
}

static Probe P(bool conn, bool aligned, long long answers, bool last) {
    Probe p; p.connected = conn; p.aligned = aligned; p.answers = answers; p.lastAnswerAligned = last;
    return p;
}

int main() {
    printf("ready re-check\n");

    {   // 1. waits for a fresh answer, then believes that answer
        Run r;
        r.Start(1000, P(true, true, 40, true));
        Check(r.Running(), "1. a press starts running, not done at once");
        r.Step(1300, P(true, true, 40, true));
        Check(r.Running(), "1. no new answer yet: still running");
        r.Step(1500, P(true, true, 41, false));
        Check(r.state() == State::NotAligned,
              "1. the new answer itself decides, not the app's filtered view");
        Check(r.ElapsedMs() == 500, "1. time to the answer", std::to_string(r.ElapsedMs()));
        Run a;
        a.Start(0, P(true, false, 7, false));
        a.Step(450, P(true, false, 8, true));
        Check(a.state() == State::Aligned, "1. answered aligned: ALIGNED even if the app had not caught up");
        Check(Has(Words(a), "ALIGNED") && Has(Words(a), "0.5 s"), "5. aligned words", Words(a));
        a.Step(9000, P(false, false, 8, false));
        Check(a.state() == State::Aligned, "1. ended stays ended");
    }
    {   // 2. timeout
        Run r;
        r.Start(0, P(true, true, 3, true));
        r.Step(Run::kTimeoutMs - 1, P(true, true, 3, true));
        Check(r.Running(), "2. still waiting just before 5 s");
        r.Step(Run::kTimeoutMs, P(true, true, 3, true));
        Check(r.state() == State::NoAnswer, "2. no answer in 5 s");
        Check(Has(Words(r), "did not answer"), "5. no-answer words", Words(r));
    }
    {   // 3. nothing to count
        Run r;
        r.Start(0, P(true, true, -1, false));
        Check(r.state() == State::Aligned && !r.Counted(), "3. uncounted backend: its view, at once");
        Check(Has(Words(r), "mount driver"), "5. says where the answer came from", Words(r));
        Run n;
        n.Start(0, P(true, false, -1, false));
        Check(n.state() == State::NotAligned, "3. uncounted, not aligned");
        Check(Has(Words(n), "Quick Align"), "5. not aligned says what to do", Words(n));
    }
    {   // 4. no mount
        Run r;
        r.Start(0, P(false, false, -1, false));
        Check(r.state() == State::NoMount, "4. no mount connected");
        Check(Has(Words(r), "no mount"), "5. no-mount words", Words(r));
        Run lost;
        lost.Start(0, P(true, true, 5, true));
        lost.Step(200, P(false, false, 5, true));
        Check(lost.state() == State::NoMount, "4. mount lost mid-check");
        Run idle;
        Check(Words(idle).empty() && idle.state() == State::Idle, "5. idle says nothing");
    }
    {   // 6. the glow follows the run
        Run r;
        raduk::core::BusyGlow g;
        double t = 0, lvRun = 0, lvAfter = 1;
        r.Start(0, P(true, true, 1, true));
        for (int i = 0; i < 40; ++i, t += 0.05) { r.Step((long long)(t * 1000), P(true, true, 1, true)); lvRun = g.Level(r.Running(), t); }
        Check(lvRun > 0.3, "6. glows while asking", std::to_string(lvRun));
        r.Step((long long)(t * 1000), P(true, true, 2, true));
        for (int i = 0; i < 40; ++i, t += 0.05) lvAfter = g.Level(r.Running(), t);
        Check(lvAfter == 0.0, "6. dark once answered", std::to_string(lvAfter));
    }
    {   // 7. wiring
        const std::string dlg = ReadSrc("src/gui/ReadinessDialog.h");
        const std::string app = ReadSrc("src/main.cpp");
        Check(!dlg.empty() && !app.empty(), "7. sources found");
        Check(Has(dlg, "hooks.keepAlive()") && Has(dlg, "SetTimer(dlg, PULSE_ID"),
              "7. the dialog feeds the heartbeat on its own timer");
        Check(Has(dlg, "run.Start(") && Has(dlg, "recheck::Words(run)"),
              "7. Re-check now runs the re-check and shows its words");
        Check(Has(dlg, "glow.Level(run.Running()"), "7. the line breathes while running");
        Check(Has(app, "mount->Heartbeat(); }") && Has(app, "readinessHooks()"),
              "7. main.cpp passes the mount's heartbeat and probe");
        Check(Has(app, "AlignmentAnswers(&p.lastAnswerAligned)"), "7. the probe counts answers");
    }

    printf(g_fail ? "FAILED: %d\n" : "all passed\n", g_fail);
    return g_fail ? 1 : 0;
}
