#pragma once
// ============================================================
//  CollimationView.h -- phase 187.1: what the COLLIMATE window says
//
//  A headline, the step the owner is on, the offset now and where it
//  points as a clock hour (12 is the top of the image), the goal, and the
//  buttons that make sense at this step. Painted by gui/LinesWindow.h.
//
//  Pure: tests/collimation_coach.cpp.
// ============================================================

#include <cmath>
#include <cstdio>
#include <string>

#include "CollimationController.h"
#include "LinesView.h"

namespace raduk::app {

// 12 at the top of the image, 3 to the right.
inline int CollimationClockHour(double dx, double dy) {
    double deg = std::atan2(dx, -dy) * 180.0 / 3.14159265358979323846;
    if (deg < 0) deg += 360.0;
    int h = (int)std::lround(deg / 30.0) % 12;
    return h == 0 ? 12 : h;
}

inline LinesView BuildCollimationView(const CollimationController& c) {
    using Tone = ViewLine::Tone;
    using Stage = CollimationController::Stage;
    LinesView v;
    v.headline = "COLLIMATE";
    const Stage st = c.GetStage();

    Tone msgTone = Tone::Normal;
    if (st == Stage::Done) msgTone = Tone::Good;
    else if (st == Stage::Failed) msgTone = Tone::Bad;
    else if (st == Stage::Turning) msgTone = Tone::Accent;
    v.lines.push_back({c.Message(), msgTone, false});
    if (!c.Note().empty()) v.lines.push_back({c.Note(), Tone::Warn, false});

    char b[200];
    if (c.HaveMeasure()) {
        const auto& m = c.Measure();
        const double f = m.offsetFraction;
        std::snprintf(b, sizeof(b), "Shadow offset %.3f of the radius, toward %d o'clock. Goal: under %.2f.",
                      f, CollimationClockHour(m.offsetX, m.offsetY), c.Settings().goal);
        v.lines.push_back({b, f < c.Settings().goal ? Tone::Good : (f < 0.15 ? Tone::Warn : Tone::Bad), false});
        if (c.FirstFraction() > 0 && c.Round() > 0) {
            std::snprintf(b, sizeof(b), "It started at %.3f. Round %d.", c.FirstFraction(), c.Round());
            v.lines.push_back({b, Tone::Dim, false});
        }
    }
    if (c.Active()) {
        const auto& live = c.Live();
        if (live.d.valid) {
            std::snprintf(b, sizeof(b), "Live: ring %.0f px across, offset %.3f R.", live.d.radiusPx * 2.0,
                          live.d.offsetFraction);
            v.lines.push_back({b, Tone::Dim, false});
        } else if (!live.why.empty()) {
            v.lines.push_back({"Live: " + live.why + ".", Tone::Dim, false});
        }
    }
    if (st == Stage::Idle || st == Stage::Done || st == Stage::Failed) {
        v.lines.push_back({"Name the screws A, B and C clockwise from the top, seen from the front of the tube.",
                           Tone::Dim, false});
    }

    const bool active = c.Active();
    v.buttons.push_back({"START", "START", !active, Tone::Accent});
    v.buttons.push_back({"NEXT", "NEXT", st == Stage::Turning, Tone::Accent});
    v.buttons.push_back({"LEARN", "LEARN AGAIN",
                         c.HaveMeasure() && (st == Stage::Turning || st == Stage::Done || st == Stage::Failed),
                         Tone::Normal});
    v.buttons.push_back({"RECENTRE", "RECENTRE", active && c.Live().d.valid, Tone::Normal});
    v.buttons.push_back({"STOP", "STOP", active, Tone::Warn});
    return v;
}

} // namespace raduk::app
