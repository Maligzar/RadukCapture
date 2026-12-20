// ============================================================
//  slew_frame -- phase 217.0
//
//  The frame after a slew to a planet (core/SlewFrame.h): Full by default,
//  Profile ROI as the preference; the profile's frame comes back on the
//  planet when PLANET LOCK locks or a recording starts with the planet in
//  view, and a frame changed by hand is left alone.
// ============================================================

#include "core/SlewFrame.h"

#include <cstdio>

using namespace raduk::core;

static int g_fail = 0;
static void Check(bool ok, const char* what) {
    if (ok) printf("  ok    %s\n", what);
    else  { printf("  FAIL  %s\n", what); ++g_fail; }
}

// The 2026-12-19 night: the Jupiter profile at 480x360 on a 3840x2160 sensor.
static SlewFrameHold::In FullFrame() {
    SlewFrameHold::In in;
    in.roiW = 3840; in.roiH = 2160;
    return in;
}

int main() {
    printf("The frame after a slew to a planet\n");

    printf("\n1. The preference\n");
    {
        Check(ParseSlewFrame("") == SlewFrameMode::Full, "nothing in rig.ini: Full (the default)");
        Check(ParseSlewFrame("Full") == SlewFrameMode::Full, "Full");
        Check(ParseSlewFrame("ProfileROI") == SlewFrameMode::ProfileRoi, "ProfileROI");
        Check(ParseSlewFrame("profile roi") == SlewFrameMode::ProfileRoi, "profile roi, typed by hand");
        Check(ParseSlewFrame("Profile_ROI") == SlewFrameMode::ProfileRoi, "Profile_ROI");
        Check(ParseSlewFrame("nonsense") == SlewFrameMode::Full, "anything else: Full");
        Check(ParseSlewFrame(SlewFrameKey(SlewFrameMode::ProfileRoi)) == SlewFrameMode::ProfileRoi &&
              ParseSlewFrame(SlewFrameKey(SlewFrameMode::Full)) == SlewFrameMode::Full,
              "what is written reads back the same");
    }

    printf("\n2. Which slews open full\n");
    {
        Check(SlewOpensFull(SlewFrameMode::Full, "Jupiter", false), "Jupiter, Full: full");
        Check(SlewOpensFull(SlewFrameMode::Full, "saturn", false), "saturn in any case: full");
        Check(SlewOpensFull(SlewFrameMode::Full, "Neptune", false), "Neptune: full");
        Check(!SlewOpensFull(SlewFrameMode::ProfileRoi, "Jupiter", false), "Profile ROI: the profile's frame");
        Check(!SlewOpensFull(SlewFrameMode::Full, "Moon", false), "the Moon keeps its profile's frame");
        Check(!SlewOpensFull(SlewFrameMode::Full, "Vega", false), "a star keeps its profile's frame");
        Check(!SlewOpensFull(SlewFrameMode::Full, "M42", false), "a deep-sky object keeps its profile's frame");
        Check(!SlewOpensFull(SlewFrameMode::Full, "Jupiter", true), "never while recording");
        Check(!SlewOpensFull(SlewFrameMode::Full, "Jupiter moons", false), "only the planet's own name");
    }

    printf("\n3. Arming\n");
    {
        SlewFrameHold h;
        Check(!h.Pending(), "nothing pending at first");
        Check(h.Arm("Jupiter", 480, 360, 3840, 2160) && h.Pending(), "Jupiter's 480x360 is kept");
        Check(h.ProfileW() == 480 && h.ProfileH() == 360 && h.FullW() == 3840 && h.FullH() == 2160,
              "with the full frame it opened");
        SlewFrameHold full;
        Check(!full.Arm("Moon", 0, 0, 3840, 2160) && !full.Pending(), "a profile on the whole sensor: nothing to keep");
        Check(!full.Arm("Jupiter", 3840, 2160, 3840, 2160), "a profile as large as the sensor: nothing to keep");
        SlewFrameHold big;
        Check(big.Arm("Saturn", 5000, 360, 3840, 2160) && big.ProfileW() == 3840, "a profile wider than the sensor is clamped");
        SlewFrameHold granted;
        granted.Arm("Jupiter", 480, 360, 3840, 2160);
        granted.NoteApplied(3840, 2152);
        Check(granted.FullH() == 2152, "the size the camera granted is the full frame");
        SlewFrameHold again;
        again.Arm("Jupiter", 480, 360, 3840, 2160);
        again.Disarm();
        Check(!again.Pending(), "LOAD disarms it");
    }

    printf("\n4. Back to the profile's frame when PLANET LOCK locks\n");
    {
        SlewFrameHold h;
        h.Arm("Jupiter", 480, 360, 3840, 2160);
        SlewFrameHold::In in = FullFrame();
        Check(h.Step(in).act == SlewFrameHold::Act::None && h.Pending(), "the full frame holds after the slew");
        in.centroidValid = true; in.centroidX = 2300; in.centroidY = 900;
        Check(h.Step(in).act == SlewFrameHold::Act::None && h.Pending(),
              "a planet in view is not enough: it waits for the lock");
        in.locked = true;
        in.focusing = true;
        Check(h.Step(in).act == SlewFrameHold::Act::None && h.Pending(), "not under an autofocus sweep");
        in.focusing = false;
        in.locateBusy = true;
        Check(h.Step(in).act == SlewFrameHold::Act::None && h.Pending(), "not while LOCATE owns the frame");
        in.locateBusy = false;
        const auto o = h.Step(in);
        Check(o.act == SlewFrameHold::Act::Narrow && o.w == 480 && o.h == 360,
              "locked: the profile's 480x360");
        Check(o.cx == 2300 && o.cy == 900, "centred on the planet");
        Check(!h.Pending() && h.Step(in).act == SlewFrameHold::Act::None, "once");

        SlewFrameHold old;
        old.Arm("Saturn", 640, 480, 3840, 2160);
        SlewFrameHold::In still = FullFrame();
        still.locked = true; still.centroidValid = true; still.centroidX = 100; still.centroidY = 100;
        Check(old.Step(still).act == SlewFrameHold::Act::None && old.Pending(),
              "the lock from before the slew (Jupiter's, still LOCKED mid-slew) does not narrow it");
        still.locked = false; still.centroidValid = false;
        old.Step(still);                       // the slew ended: the tracker was reset
        still.locked = true; still.centroidValid = true; still.centroidX = 1500; still.centroidY = 1000;
        const auto on = old.Step(still);
        Check(on.act == SlewFrameHold::Act::Narrow && on.cx == 1500, "the new lock does");

        SlewFrameHold nc;
        nc.Arm("Jupiter", 480, 360, 3840, 2160);
        SlewFrameHold::In lk = FullFrame();
        lk.locked = true;
        Check(nc.Step(lk).act == SlewFrameHold::Act::None && nc.Pending(), "locked with no centroid: it waits");
    }

    printf("\n5. LOCATE: its frame first, then this one\n");
    {
        SlewFrameHold h;
        h.Arm("Jupiter", 480, 360, 3840, 2160);
        SlewFrameHold::In in = FullFrame();
        in.locateBusy = true;
        in.roiW = 1920; in.roiH = 1080;       // a chase's own frame
        Check(h.Step(in).act == SlewFrameHold::Act::None && h.Pending(),
              "a frame LOCATE set is not a change by hand");
        in.locateBusy = false;
        in.roiW = 3840; in.roiH = 2160;       // LOCATE gave the full frame back
        in.locked = true; in.centroidValid = true; in.centroidX = 1920; in.centroidY = 1080;
        Check(h.Step(in).act == SlewFrameHold::Act::Narrow, "then the lock narrows it");
    }

    printf("\n6. A frame changed by hand is left alone\n");
    {
        SlewFrameHold h;
        h.Arm("Jupiter", 480, 360, 3840, 2160);
        SlewFrameHold::In in = FullFrame();
        in.roiW = 640; in.roiH = 480;
        const auto o = h.Step(in);
        Check(o.act == SlewFrameHold::Act::Forget && !h.Pending(), "640 pressed: forgotten");
        in.locked = true; in.centroidValid = true;
        Check(h.Step(in).act == SlewFrameHold::Act::None, "and a later lock does not move it");
    }

    printf("\n7. A recording\n");
    {
        SlewFrameHold h;
        h.Arm("Jupiter", 480, 360, 3840, 2160);
        SlewFrameHold::In in = FullFrame();
        in.centroidValid = true; in.centroidX = 2000; in.centroidY = 1200;
        const auto o = h.BeforeRecording(in);
        Check(o.act == SlewFrameHold::Act::Narrow && o.w == 480 && o.h == 360 && o.cx == 2000 && o.cy == 1200,
              "the planet in view: recorded on the profile's frame, centred on it");

        SlewFrameHold none;
        none.Arm("Jupiter", 480, 360, 3840, 2160);
        const auto o2 = none.BeforeRecording(FullFrame());
        Check(o2.act == SlewFrameHold::Act::Forget && o2.warn && !none.Pending(),
              "no planet in view: the full frame is recorded, and said");

        SlewFrameHold idle;
        Check(idle.BeforeRecording(in).act == SlewFrameHold::Act::None, "nothing pending: nothing to do");

        SlewFrameHold hand;
        hand.Arm("Jupiter", 480, 360, 3840, 2160);
        SlewFrameHold::In box = in;
        box.roiW = 800; box.roiH = 600;
        const auto o3 = hand.BeforeRecording(box);
        Check(o3.act == SlewFrameHold::Act::Forget && !o3.warn, "a frame chosen by hand is recorded as it is, quietly");
    }

    printf("\n%s (%d failed)\n", g_fail ? "FAILED" : "PASSED", g_fail);
    return g_fail ? 1 : 0;
}
