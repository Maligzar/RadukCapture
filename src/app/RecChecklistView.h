#pragma once
// ============================================================
//  RecChecklistView.h -- phase 220.0: what the BEFORE REC window says (E)
//
//  core/RecChecklist.h's lines as a LinesView, with one button, RECORD,
//  which is the panel's RECORD and nothing else: it is on whatever the
//  list says. While a run is going the window keeps the list as it was
//  when the run started, because that is the one the file will be judged
//  against.
//
//  Every line that is not OK starts with its word (CHECK, FIX, NOTE, ?),
//  so night vision, where every tone is red, still tells them apart.
//
//  Pure: tests/rec_checklist.cpp.
// ============================================================

#include <string>

#include "LinesView.h"
#include "../core/RecChecklist.h"

namespace raduk::app {

inline LinesView BuildRecChecklistView(const raduk::core::reccheck::List& l, bool recording, bool canRecord) {
    using raduk::core::reccheck::State;
    using Tone = ViewLine::Tone;
    LinesView v;
    const int problems = l.Problems(), unknown = l.Count(State::Unknown);
    if (recording) v.headline = "RECORDING: the list as this run started";
    else if (problems) v.headline = std::to_string(problems) + " TO CHECK BEFORE REC";
    else if (unknown) v.headline = "NOTHING WRONG FOUND, " + std::to_string(unknown) + " NOT KNOWN";
    else v.headline = "READY TO RECORD";
    for (const auto& i : l.items) {
        const Tone t = i.state == State::Good ? Tone::Good : i.state == State::Note ? Tone::Normal
                     : i.state == State::Warn ? Tone::Warn : i.state == State::Bad ? Tone::Bad : Tone::Dim;
        v.lines.push_back({std::string(raduk::core::reccheck::Word(i.state)) + "  " + i.name + ": " + i.text, t, false});
    }
    v.buttons.push_back({"RECORD", recording ? "RECORDING" : "RECORD", !recording && canRecord, Tone::Accent});
    return v;
}

}  // namespace raduk::app
