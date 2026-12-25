// ============================================================
//  Phase 220.0: the checklist before REC (core/RecChecklist.h) and its
//  window's words (app/RecChecklistView.h)
//
//  A well set Jupiter has nothing to say. Each case then breaks one thing
//  and must change that line, and only that line. What is not known is
//  never a pass and never a problem.
// ============================================================

#include "app/RecChecklistView.h"

#include <cstdio>
#include <functional>
#include <string>

using namespace raduk::core::reccheck;
using raduk::core::FocusState;

static int g_fail = 0;
static void Check(bool ok, const std::string& what, const std::string& detail = "") {
    printf("  [%s] %-66s %s\n", ok ? "PASS" : "FAIL", what.c_str(), detail.c_str());
    if (!ok) g_fail++;
}

// Jupiter on this rig: about 200 px across in 640x480, 8-bit, 200 fps,
// 30,000 frames (2:30) inside a 3:05 window.
static In Good() {
    In in;
    in.frameValid = true; in.targetFound = true;
    in.w = 640; in.h = 480; in.cx = 320; in.cy = 240;
    in.targetFramePct = 10.2f;
    in.highlightDN = 180;
    in.focus = FocusState::Focused; in.focusRatio = 0.97f;
    in.mountConnected = in.mountTracking = in.lockRunning = in.lockHeld = true;
    in.byFrames = true; in.limitFrames = 30000; in.fps = 200;
    in.windowSec = 185; in.body = "Jupiter"; in.stopAtWindow = true;
    in.frameBytes = 640.0 * 480; in.freeKnown = true; in.freeBytes = 500000000000ull;
    in.diskMBs = 400; in.bufferBytes = 9.6e9; in.volume = "D:";
    return in;
}

static std::string TextOf(const List& l, const char* name) {
    const Item* i = l.Find(name);
    return i ? i->text : "(no such line)";
}

int main() {
    printf("The checklist before REC (phase 220.0)\n\n");
    const List good = Build(Good());
    Check(good.items.size() == 6 && good.Count(State::Good) == 6, "a well set Jupiter: six lines, all OK", LogLine(good));
    Check(Notice(good).empty(), "and RECORD says nothing");

    struct Case { const char* what; std::function<void(In&)> f; const char* line; State state; const char* expect; };
    const Case cases[] = {
        {"no target in the frame", [](In& i) { i.targetFound = false; }, "Frame", State::Bad, "no target"},
        {"the limb near the left edge", [](In& i) { i.cx = 112; }, "Frame", State::Warn, "from the edge"},
        {"the disc cut by the bottom edge", [](In& i) { i.cy = 430; }, "Frame", State::Warn, "is cut by the edge"},
        {"a big box round a small planet", [](In& i) { i.w = 1920; i.h = 1080; i.cx = 960; i.cy = 540; i.targetFramePct = 0.1f; }, "Frame", State::Note, "smaller frame"},
        {"soft focus", [](In& i) { i.focus = FocusState::Soft; i.focusRatio = 0.7f; }, "Focus", State::Warn, "SOFT: 70%"},
        {"out of focus", [](In& i) { i.focus = FocusState::Out; i.focusRatio = 0.4f; }, "Focus", State::Warn, "OUT: 40%"},
        {"the focuser moving", [](In& i) { i.focuserMoving = true; }, "Focus", State::Warn, "moving"},
        {"no autofocus reference", [](In& i) { i.focus = FocusState::NoReference; }, "Focus", State::Unknown, "not known"},
        {"a clipped planet", [](In& i) { i.clipPct = 3.1f; i.highlightDN = 255; }, "Exposure", State::Warn, "3.1% of the target is clipped"},
        {"a very faint planet", [](In& i) { i.highlightDN = 25; }, "Exposure", State::Warn, "near the noise"},
        {"a thin exposure", [](In& i) { i.highlightDN = 80; }, "Exposure", State::Note, "room for more"},
        {"tracking without PLANET LOCK", [](In& i) { i.lockRunning = i.lockHeld = false; }, "Tracking", State::Note, "PLANET LOCK is off"},
        {"PLANET LOCK still calibrating", [](In& i) { i.lockHeld = false; }, "Tracking", State::Warn, "wait for LOCKED"},
        {"the mount not tracking", [](In& i) { i.lockRunning = i.lockHeld = i.mountTracking = false; }, "Tracking", State::Warn, "not tracking"},
        {"no mount", [](In& i) { i.lockRunning = i.lockHeld = i.mountTracking = i.mountConnected = false; }, "Tracking", State::Unknown, "no mount"},
        {"past the window, only a warning set", [](In& i) { i.stopAtWindow = false; i.limitFrames = 60000; }, "Run length", State::Warn, "5:00 is past Jupiter's rotation window of 3:05"},
        {"no limit, only a warning set", [](In& i) { i.stopAtWindow = false; i.limitFrames = 0; }, "Run length", State::Warn, "no limit"},
        {"a frame limit without a frame rate", [](In& i) { i.fps = 0; }, "Run length", State::Unknown, "no frame rate yet"},
        {"a nearly full disk", [](In& i) { i.freeBytes = 5000000000ull; }, "Disk", State::Warn, "stop early"},
        {"a full disk", [](In& i) { i.freeBytes = 100000000ull; }, "Disk", State::Bad, "is full"},
        {"free space unreadable", [](In& i) { i.freeKnown = false; }, "Disk", State::Unknown, "could not be read"},
        {"a disk too slow for the run", [](In& i) { i.diskMBs = 20; i.bufferBytes = 1e9; }, "Disk", State::Warn, "frames drop after about"},
        {"the last run still being written", [](In& i) { i.flushing = true; }, "Disk", State::Bad, "FLUSHING"},
        {"a format that cannot hold these frames", [](In& i) { i.formatRefusal = "AVI holds 8-bit frames only"; }, "Disk", State::Bad, "AVI"},
    };
    for (const auto& c : cases) {
        In in = Good();
        c.f(in);
        const List l = Build(in);
        const Item* it = l.Find(c.line);
        Check(it && it->state == c.state && it->text.find(c.expect) != std::string::npos, c.what, TextOf(l, c.line));
        for (const auto& o : l.items)
            if (o.name != c.line && o.state != State::Good &&
                !(o.name == "Exposure" && !in.targetFound))   // no target leaves nothing to meter
                Check(false, std::string(c.what) + ": changed another line too", o.name + ": " + o.text);
    }

    printf("\nThe run's end\n");
    {
        In in = Good(); in.limitFrames = 60000;
        Check(TextOf(Build(in), "Run length") == "stops at 3:05, Jupiter's rotation window", "the stop on: it ends at the window", TextOf(Build(in), "Run length"));
        in.byFrames = false; in.limitSec = 0;
        Check(LengthOf(in).atWindow && LengthOf(in).sec == 185, "no limit but the stop on: the window ends it");
        in.windowSec = 0;
        Check(Build(in).Find("Run length")->state == State::Note, "a star with no limit: a note, not a problem", TextOf(Build(in), "Run length"));
        in = Good(); in.fps = 0;
        Check(!LengthOf(in).known, "a frame limit with no rate is not called the window's length");
        in = Good(); in.stopAtWindow = false; in.byFrames = false; in.limitSec = 185;
        Check(Build(in).Find("Run length")->state == State::Good, "exactly the window is inside it");
        Check(Clock(3727) == "1:02:07" && Clock(59.6) == "1:00" && Clock(0) == "0:00", "the clock's words");
    }

    printf("\nThe disk's buffer\n");
    {
        In in = Good(); in.diskMBs = 50; in.bufferBytes = 9.6e9;   // 61 MB/s into 50: 840 s of buffer for a 150 s run
        Check(Build(in).Find("Disk")->state == State::Good, "a slower disk whose buffer outlasts the run is fine", TextOf(Build(in), "Disk"));
    }

    printf("\nThe Moon, fading, darks\n");
    {
        In in = Good();
        in.filled = true; in.targetFound = false; in.windowSec = 0; in.body.clear();
        Check(Build(in).Problems() == 0, "a Moon filling the frame is not 'no target'", LogLine(Build(in)));
        in = Good(); in.fading = true;
        Check(Build(in).Find("Sky") && Build(in).Problems() == 1, "a fading target adds a line", TextOf(Build(in), "Sky"));
        in = Good(); in.light = false; in.targetFound = false; in.focus = FocusState::Out; in.windowSec = 0;
        const List d = Build(in);
        Check(d.items.size() == 2 && d.Problems() == 0, "darks ask only for the length and the disk", LogLine(d));
        in = Good(); in.faint = true; in.targetFound = false; in.windowSec = 0; in.body.clear();
        Check(Build(in).Problems() == 0, "a nebula too faint for the finder is not a problem", LogLine(Build(in)));
        in = In{};
        const List none = Build(in);
        Check(none.Problems() == 0 && none.Count(State::Good) == 0, "nothing measured: no pass and no problem claimed", LogLine(none));
    }

    printf("\nThe notice as RECORD is pressed\n");
    {
        In in = Good(); in.focus = FocusState::Soft; in.focusRatio = 0.7f;
        Check(Notice(Build(in)).rfind("Recording, but check Focus: SOFT", 0) == 0, "one problem: it is named", Notice(Build(in)));
        in.targetFound = false;
        const std::string n = Notice(Build(in));
        Check(n.find("check Frame") != std::string::npos && n.find("1 more") != std::string::npos, "two: the worse one, and how many more", n);
        in = Good(); in.diskMBs = 20; in.bufferBytes = 1e9;
        Check(Notice(Build(in)).empty(), "the disk's own notice is not repeated");
        in = Good(); in.focus = FocusState::NoReference; in.highlightDN = 80;
        Check(Notice(Build(in)).empty(), "a note and a not-known say nothing");
    }

    printf("\nThe window\n");
    {
        using raduk::app::BuildRecChecklistView;
        auto v = BuildRecChecklistView(good, false, true);
        Check(v.headline == "READY TO RECORD" && v.Button("RECORD") && v.Button("RECORD")->enabled, "all OK: ready, RECORD on");
        In in = Good(); in.focus = FocusState::Out; in.targetFound = false;
        v = BuildRecChecklistView(Build(in), false, true);
        Check(v.headline == "2 TO CHECK BEFORE REC" && v.Button("RECORD")->enabled, "problems never turn RECORD off", v.headline);
        Check(v.Has("FIX  Frame") && v.Has("CHECK  Focus"), "every line says its state in words, for night vision");
        in = Good(); in.focus = FocusState::NoReference;
        v = BuildRecChecklistView(Build(in), false, true);
        Check(v.headline.find("READY") == std::string::npos, "something not known is not called ready", v.headline);
        v = BuildRecChecklistView(good, true, true);
        Check(!v.Button("RECORD")->enabled && v.headline.find("RECORDING") == 0, "during a run RECORD is off: this window never stops one");
        Check(!BuildRecChecklistView(good, false, false).Button("RECORD")->enabled, "with no camera RECORD is off");
    }

    printf("\n%s\n", g_fail == 0 ? "ALL CHECKS PASSED" : "SOME CHECKS FAILED");
    return g_fail == 0 ? 0 : 1;
}
