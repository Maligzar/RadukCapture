#pragma once
// ============================================================
//  SkyRunView -- phase 156.2c: what the app's SKY RUN window says
//
//  The owner's rule (2026-11-21): the app is the instrument; Dash is a
//  remote for an iPhone or iPad and a test harness. 156.2a gave the sky
//  run its controls only in Dash, which is the debt this pays: the run is
//  started, watched and stopped from the app's own window
//  (gui/SkyRunWindow.h, Shift+R), and Dash's card mirrors it.
//
//  Pure: the controller's state in, the lines and the buttons' states
//  out, so the wording is tested on Linux (tests/sky_run_view.cpp) and the
//  window only paints what it is given.
// ============================================================

#include <string>
#include <vector>

#include "LinesView.h"
#include "SkyRunController.h"
#include "../core/SelfTest.h"

namespace raduk::app {

using SkyRunLine = ViewLine;

struct SkyRunViewModel {
    std::string state;                 // the one-line headline
    std::vector<SkyRunLine> lines;
    bool canStart = false, canStop = false;
    // 2026-12-06: the self-test's setup buttons, shown while a limit is
    // missing (core/SkyRun.h SetupSteps).
    bool setupNeeded = false, canLimits = false, canParkHere = false;
};

inline const char* SkyRunPhaseText(SkyRunController::Phase p) {
    using P = SkyRunController::Phase;
    switch (p) {
        case P::Idle:        return "not started";
        case P::Refused:     return "refused";
        case P::WaitingDark: return "waiting for the dark window";
        case P::Running:     return "running";
        case P::Holding:     return "holding";
        case P::Parking:     return "parking";
        case P::Done:        return "done";
    }
    return "?";
}

inline SkyRunLine::Tone SkyRunStatusTone(sr::Status s) {
    using T = SkyRunLine::Tone;
    switch (s) {
        case sr::Status::Passed:       return T::Good;
        case sr::Status::Collected:    return T::Accent;
        case sr::Status::Running:      return T::Accent;
        case sr::Status::Failed:
        case sr::Status::AbortedStall: return T::Bad;
        case sr::Status::Clouded:      return T::Warn;
        default:                       return T::Dim;
    }
}

inline bool SkyRunActive(SkyRunController::Phase p) {
    using P = SkyRunController::Phase;
    return p == P::WaitingDark || p == P::Running || p == P::Holding || p == P::Parking;
}

inline SkyRunViewModel BuildSkyRunView(const SkyRunController& c) {
    using T = SkyRunLine::Tone;
    using P = SkyRunController::Phase;
    SkyRunViewModel v;
    const P phase = c.phase();
    const bool active = SkyRunActive(phase);
    v.canStart = !active;
    v.canStop  = active && phase != P::Parking;

    v.state = SkyRunPhaseText(phase);
    if (phase == P::Done && !c.Supervisor().StopReason().empty()) v.state += ": " + c.Supervisor().StopReason();

    if (phase == P::Idle) {
        v.lines.push_back({"START checks the rig, waits for the dark window, runs each test group that applies "
                           "to what is in view, and parks at the end.", T::Dim});
        v.lines.push_back({"STOP ends the run and parks. Esc or Space (the emergency stop) ends it without a park.", T::Dim});
        v.lines.push_back({"Results go to field-results\\<night>\\results.json.", T::Dim});
        return v;
    }
    if (active && !c.StepText().empty()) v.lines.push_back({"Now: " + c.StepText(), T::Accent});
    if (phase == P::Refused) {
        v.lines.push_back({"Not started. Every reason:", T::Bad, true});
        for (const auto& r : c.Refusals()) v.lines.push_back({"  " + r, T::Bad});
        return v;
    }

    const auto& plan = c.Supervisor().Plan();
    if (!plan.empty()) v.lines.push_back({"PLAN", T::Normal, true});
    for (const auto& e : plan) {
        std::string t = e.group + " on " + e.target + ": " + sr::StatusText(e.status);
        if (!e.detail.empty()) t += " (" + e.detail + ")";
        v.lines.push_back({t, SkyRunStatusTone(e.status)});
        if (!e.itemStatus.empty()) {
            std::string items = "    items:";
            for (size_t i = 0; i < e.itemStatus.size(); i++)
                items += (i ? ", " : " ") + std::to_string(e.itemStatus[i].first) + " " +
                         sr::StatusText(e.itemStatus[i].second);
            v.lines.push_back({items, T::Dim});
        }
    }
    return v;
}

// For the window (gui/LinesWindow.h): the headline, the lines, START and STOP.
inline LinesView SkyRunLines(const SkyRunViewModel& v) {
    LinesView w;
    w.headline = "SKY RUN: " + v.state;
    w.lines = v.lines;
    w.buttons.push_back({"START", "\xE2\x96\xB6  START", v.canStart, ViewLine::Tone::Good});
    w.buttons.push_back({"STOP", "\xE2\x96\xA0  STOP (parks)", v.canStop, ViewLine::Tone::Bad});
    return w;
}

// ── Phase 195.0: the same window as the SKY SELF-TEST ────────
//
// Opened from TOOLS (and Shift+R). Idle, it lists the tests in the order
// the hour runs them, with the one picked for ONE marked; running, it is
// the sky run's view. Buttons: pick the test (PREV, NEXT), then ONE, HOUR
// (all, cut to fit 60 minutes) or NIGHT (all, until dawn), and STOP.

inline int SelfTestCount() { return (int)raduk::core::selftest::Catalog().size(); }
inline int SelfTestWrap(int sel) { const int n = SelfTestCount(); return n ? ((sel % n) + n) % n : 0; }

// setup: what rig.ini's limits say now (null: not known, no setup lines).
// mountConnected: PARK HERE reads where the mount points.
inline SkyRunViewModel BuildSelfTestView(const SkyRunController& c, int selected,
                                         const sr::SetupView* setup = nullptr, bool mountConnected = false) {
    namespace st = raduk::core::selftest;
    using T = SkyRunLine::Tone;
    SkyRunViewModel v = BuildSkyRunView(c);
    if (c.phase() != SkyRunController::Phase::Idle && c.phase() != SkyRunController::Phase::Refused &&
        c.phase() != SkyRunController::Phase::Done)
        return v;
    std::vector<SkyRunLine> head;
    if (c.phase() == SkyRunController::Phase::Idle) v.lines.clear();
    // 2026-12-06: what to set before a run, above the test list, so a
    // refusal for a missing limit says what to do and not only which key.
    std::vector<SkyRunLine> setupLines;
    if (setup && !setup->Complete()) {
        v.setupNeeded = true;
        v.canLimits   = setup->limitsWritable;
        v.canParkHere = mountConnected;
        setupLines.push_back({"SET UP FIRST: a run needs these, and none has a default", T::Warn, true});
        for (const auto& s : setup->steps) setupLines.push_back({"  " + s, T::Warn});
    }
    head.push_back({"ONE runs the picked test now; HOUR runs every test, what failed on the sky first, "
                    "cut to fit an hour; NIGHT loops them until dawn and parks. Each checks the rig first, "
                    "waits for the dark window, and every slew goes through the GoTo panel's guards.", T::Dim});
    head.push_back({"TESTS (PREV and NEXT pick one for ONE)", T::Normal, true});
    const int sel = SelfTestWrap(selected);
    const auto& cat = st::Catalog();
    for (int i = 0; i < (int)cat.size(); i++) {
        const auto& t = cat[(size_t)i];
        std::string phases;
        for (const auto& p : t.phases) phases += (phases.empty() ? "" : ", ") + std::string(p.phase);
        std::string line = std::string(i == sel ? "> " : "  ") + t.title + "  (" + std::to_string(t.budgetMin) +
                           " min; phase " + phases + ")";
        if (!SkyRunController::Built(t.id)) line += "  steps not built yet";
        head.push_back({line, i == sel ? T::Accent : (SkyRunController::Built(t.id) ? T::Normal : T::Dim)});
    }
    head.push_back({"Results: field-results\\<night>\\results.json. A sky night's confirmations wait in "
                    "selftest-outbox for the pull request the app will open (195.3).", T::Dim});
    // Refused or done: what happened first, then the list to go again.
    if (!v.lines.empty()) v.lines.insert(v.lines.begin(), {"LAST RUN", T::Normal, true});
    v.lines.insert(v.lines.end(), setupLines.begin(), setupLines.end());
    v.lines.insert(v.lines.end(), head.begin(), head.end());
    return v;
}

inline LinesView SelfTestLines(const SkyRunViewModel& v) {
    using Tone = ViewLine::Tone;
    LinesView w;
    w.headline = "SKY SELF-TEST: " + v.state;
    w.lines = v.lines;
    if (v.setupNeeded) {
        // Setup first: LIMITS and PARK HERE in place of PREV and NEXT, so
        // the row stays six wide.
        w.buttons.push_back({"LIMITS", "LIMITS", v.canStart && v.canLimits, Tone::Warn});
        w.buttons.push_back({"PARKHERE", "PARK HERE", v.canStart && v.canParkHere, Tone::Warn});
    } else {
        w.buttons.push_back({"PREV", "\xE2\x97\x80", v.canStart, Tone::Accent});
        w.buttons.push_back({"NEXT", "\xE2\x96\xB6", v.canStart, Tone::Accent});
    }
    w.buttons.push_back({"ONE", "ONE", v.canStart, Tone::Good});
    w.buttons.push_back({"HOUR", "1 HOUR", v.canStart, Tone::Good});
    w.buttons.push_back({"NIGHT", "NIGHT", v.canStart, Tone::Good});
    w.buttons.push_back({"STOP", "\xE2\x96\xA0  STOP", v.canStop, Tone::Bad});
    return w;
}

} // namespace raduk::app
