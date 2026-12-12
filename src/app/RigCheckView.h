#pragma once
// ============================================================
//  RigCheckView -- phase 200.0: RIG CHECK in the SKY SELF-TEST window
//
//  The owner (2026-12-12): "I have a test button already built in
//  RadukCapture we should focus on enhancing it instead." So RIG CHECK
//  lives in the window TOOLS > SKY SELF-TEST opens (Shift+R), beside the
//  sky tests, with two more buttons on its row:
//    ARM        "I am at the scope and the area is clear" (ten minutes);
//               pressed again while armed, it disarms
//    RIG CHECK  runs the camera, the EAF and the mount checks, armed only
//  and the window's STOP halts a rig check where it is.
//
//  Pure, like SkyRunView.h: the controller in, lines and buttons out,
//  tested on Linux (tests/rig_check.cpp section 7).
// ============================================================

#include <cmath>
#include <string>
#include <vector>

#include "LinesView.h"
#include "RigCheckController.h"

namespace raduk::app {

inline ViewLine::Tone RigCheckTone(rc::Status s) {
    using T = ViewLine::Tone;
    switch (s) {
        case rc::Status::Passed:  return T::Good;
        case rc::Status::Running: return T::Accent;
        case rc::Status::Failed:  return T::Bad;
        case rc::Status::Stopped: return T::Warn;
        default:                  return T::Dim;
    }
}

// The checks with their status, one line each, then the step under way.
inline std::vector<ViewLine> RigCheckStatusLines(const RigCheckController& c) {
    using T = ViewLine::Tone;
    std::vector<ViewLine> v;
    for (const auto& e : c.Entries()) {
        const rc::Test* t = rc::FindTest(e.id);
        std::string name = t ? std::string(t->title) : e.id;
        name = name.substr(0, name.find(':'));   // "Camera", "EAF", "Mount"
        std::string line = "  " + name + ": " + rc::StatusText(e.status);
        if (!e.detail.empty() && e.status != rc::Status::Running && e.status != rc::Status::Pending) line += " (" + e.detail + ")";
        if (!e.returned.empty()) line += "; left " + e.returned;
        v.push_back({line, RigCheckTone(e.status)});
    }
    if (c.phase() == RigCheckController::Phase::Running && !c.StepText().empty())
        v.push_back({"  now: " + c.StepText(), T::Accent});
    return v;
}

// The self-test window's view with RIG CHECK added. skyActive: a sky run
// is under way, so RIG CHECK and ARM wait for it.
inline LinesView WithRigCheck(LinesView w, const RigCheckController& c, double now, bool skyActive) {
    using T = ViewLine::Tone;
    using P = RigCheckController::Phase;
    const bool running = c.phase() == P::Running;
    const bool armed = c.Armed(now);

    if (running) {
        // The window is the rig check's while it runs: STOP is the only button.
        LinesView r;
        r.headline = std::string("SKY SELF-TEST: RIG CHECK running") + (c.Emulator() ? " on the emulator" : " on the gear");
        r.lines.push_back({"STOP, Esc or Space halts every motion where it is; nothing moves again.", T::Warn});
        r.lines.push_back({"RIG CHECK", T::Normal, true});
        auto s = RigCheckStatusLines(c);
        r.lines.insert(r.lines.end(), s.begin(), s.end());
        for (auto b : w.buttons) {
            b.enabled = b.id == "STOP";
            if (b.id == "STOP") {
                r.buttons.push_back({"ARM", "ARM", false, T::Warn});
                r.buttons.push_back({"RIG", "RIG CHECK", false, T::Good});
            }
            r.buttons.push_back(b);
        }
        return r;
    }

    w.lines.push_back({"RIG CHECK (the gear itself, no sky needed)", T::Normal, true});
    w.lines.push_back({"Moves the EAF a few hundred steps and the mount in short slow jogs, never more than 2 degrees "
                       "from where it starts, and checks the camera's settings and a 10 s recording. Every device goes "
                       "back where it started; STOP leaves it where it is.", T::Dim});
    for (const auto& t : rc::Catalog())
        w.lines.push_back({std::string("  ") + t.title + "  (up to " + std::to_string((int)std::lround(t.budgetSec / 60.0)) + " min)", T::Normal});
    if (armed)
        w.lines.push_back({"ARMED: " + std::to_string((int)std::ceil(c.ArmLeftSec(now) / 60.0)) +
                           " min left. RIG CHECK starts now; ARM again to disarm.", T::Warn});
    else
        w.lines.push_back({"Press ARM once you are at the scope and nothing is in the way, then RIG CHECK.", T::Dim});
    if (c.phase() == P::Refused) {
        std::string why;
        for (const auto& r : c.Refusals()) why += (why.empty() ? "" : "; ") + r;
        w.lines.push_back({"Refused: " + why, T::Bad});
    } else if (c.phase() == P::Done) {
        w.lines.push_back({"LAST RIG CHECK: " + c.StopReason(), T::Normal, true});
        auto s = RigCheckStatusLines(c);
        w.lines.insert(w.lines.end(), s.begin(), s.end());
        w.lines.push_back({"Results: field-results\\<night>\\rigcheck-<time>.json (never confirmations).", T::Dim});
    }

    // ARM and RIG CHECK go in before STOP.
    std::vector<ViewButton> b;
    for (const auto& x : w.buttons) {
        if (x.id == "STOP") {
            b.push_back({"ARM", armed ? "DISARM" : "ARM", !skyActive, T::Warn});
            b.push_back({"RIG", "RIG CHECK", armed && !skyActive, T::Good});
        }
        b.push_back(x);
    }
    w.buttons = b;
    return w;
}

} // namespace raduk::app
