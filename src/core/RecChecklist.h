#pragma once
// ============================================================
//  RecChecklist.h -- phase 220.0: one checklist before REC
//
//  Roadmap row 13 of the 2026-12-23 platform review: "ROI, focus,
//  histogram and clipping, derotation-aware plan ... Left: one checklist
//  before REC". Every answer here is one the app already measures, but
//  each lives on a different tab, dock line or notice, and a run that is
//  soft, clipped, or cut in half by rotation is found out afterwards.
//
//  The contract:
//    - It never blocks RECORD and never moves or changes anything. A
//      moment worth recording is worth recording soft. RECORD does what
//      it did before; the list only says what it saw.
//    - Not known is said as not known. It is not a pass, and it is not a
//      problem either: a manual focus with no autofocus reference is
//      normal, and warning about it every run would teach the owner to
//      ignore the list (Readiness.h: silence when ready).
//    - One reading, one source: the focus verdict is FocusVerdict's, the
//      clip limit is AfReadiness's, the exposure bands are the
//      histogram's (FrameAnalyzer.h), the run's end is RecordingCap's
//      and the disk's verdict is DiskBudget's. Nothing is judged twice.
//
//  Pure: tests/rec_checklist.cpp, at least one case per line.
//  UNVERIFIED(item 181): the list agrees with what the operator sees before real runs, and its one notice is worth reading
// ============================================================

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "AfReadiness.h"
#include "DiskBudget.h"
#include "DiskGuard.h"
#include "FocusVerdict.h"
#include "FrameAnalyzer.h"
#include "RecordingCap.h"

namespace raduk::core::reccheck {

// Good: checked and fine. Note: fine, with something to know. Unknown:
// nothing measured it. Warn: the run will be worse for it. Bad: there is
// little or nothing to record.
enum class State { Good, Note, Unknown, Warn, Bad };

struct Item {
    std::string name;    // "Focus"
    State       state = State::Unknown;
    std::string text;    // what was measured, and what to do about it
    // Another notice already says this as RECORD is pressed (the disk's
    // speed, a refused format): the list shows it, the notice leaves it.
    bool        saidElsewhere = false;
};

struct In {
    bool light = true;              // a Light frame; false for darks, flats and bias

    // The frame, as last analysed.
    bool  frameValid = false;       // an analysis of a live frame exists
    bool  filled     = false;       // the Moon or the Sun: larger than the frame, so no disc to centre
    bool  targetFound = false;
    bool  faint      = false;       // a deep sky or NEO profile: a live frame may well show nothing
    float targetFramePct = 0;       // the target's share of the frame
    float cx = 0, cy = 0;           // its centre, px
    int   w = 0, h = 0;             // the recording's box, px
    float highlightDN = 0;          // the target's (or the filled frame's) highlight, 0-255
    float clipPct = 0;              // and its clipped share
    bool  fading = false;           // a fade warning in the last two minutes

    FocusState focus = FocusState::NoReference;
    float focusRatio = 0;           // live sharpness over the reference
    bool  focuserMoving = false;    // or autofocus running

    bool mountConnected = false;
    bool mountTracking  = false;
    bool lockRunning    = false;    // PLANET LOCK is on
    bool lockHeld       = false;    // and centring or locked

    // The run.
    bool     byFrames = true;
    uint32_t limitFrames = 0;       // 0 = until stopped
    double   limitSec = 0;          // 0 = until stopped
    double   fps = 0;               // 0 = not known
    double   windowSec = 0;         // rotation window, 0 = none for this target
    std::string body;               // whose window
    bool     stopAtWindow = false;

    // The disk.
    double   frameBytes = 0;
    uint64_t freeBytes = 0;
    bool     freeKnown = false;
    double   diskMBs = 0;           // what the disk has shown, 0 = not measured
    double   bufferBytes = 0;
    std::string volume;             // "D:"
    std::string formatRefusal;      // why this format cannot be recorded, or empty
    bool     flushing = false;      // the last recording is still being written
};

inline constexpr float kEdgeFrac = 0.05f;   // the limb this close to the edge drifts out in a gust
inline constexpr float kRoomyRatio = 4.0f;  // a box over four discs across has rows to give back
inline constexpr int   kSmallBoxW = 640;    // the smallest box on the toolbar

// "3:05", and "1:02:07" from an hour.
inline std::string Clock(double sec) {
    const long long s = sec > 0.0 ? (long long)std::floor(sec + 0.5) : 0;
    char b[40];
    if (s >= 3600) std::snprintf(b, sizeof(b), "%lld:%02lld:%02lld", s / 3600, (s / 60) % 60, s % 60);
    else           std::snprintf(b, sizeof(b), "%lld:%02lld", s / 60, s % 60);
    return b;
}

// How long the run will go. known is false for a frame limit without a
// rate; endless is a run with no limit of its own.
struct Length { bool known = false, endless = false, atWindow = false; double sec = 0; };
inline Length LengthOf(const In& in) {
    Length r;
    if (in.byFrames ? in.limitFrames == 0 : !(in.limitSec > 0.0)) r.endless = true;
    else if (!in.byFrames) { r.known = true; r.sec = in.limitSec; }
    else if (in.fps > 0.0) { r.known = true; r.sec = in.limitFrames / in.fps; }
    if (in.stopAtWindow && in.windowSec > 0.0 && (r.endless || !r.known || r.sec > in.windowSec)) {
        // Without a rate the frame limit may still come first; the window
        // is then the longest the run can be, not how long it is.
        if (r.known || r.endless) { r.known = true; r.endless = false; r.atWindow = true; r.sec = in.windowSec; }
    }
    return r;
}

inline Item FrameItem(const In& in) {
    Item i; i.name = "Frame";
    char b[240];
    if (!in.frameValid) { i.text = "no frame from the camera yet"; return i; }
    if (in.filled) {
        i.state = State::Good;
        std::snprintf(b, sizeof(b), "%d x %d of a target larger than the frame", in.w, in.h);
        i.text = b;
        return i;
    }
    if (!in.targetFound && in.faint) {
        std::snprintf(b, sizeof(b), "%d x %d: too faint for the finder, so the framing is yours to judge", in.w, in.h);
        i.text = b;
        return i;
    }
    if (!in.targetFound) {
        i.state = State::Bad;
        i.text = "no target stands clear of the sky: centre it, or raise the exposure";
        return i;
    }
    const double shortSide = (std::min)(in.w, in.h);
    // The disc the target's area would make. Saturn's rings reach a little
    // further than this, a crescent less.
    const double dia = 2.0 * std::sqrt((double)in.targetFramePct / 100.0 * in.w * in.h / 3.14159265358979);
    const double gap = (std::min)((std::min)((double)in.cx, (double)in.w - in.cx),
                                  (std::min)((double)in.cy, (double)in.h - in.cy)) - dia / 2.0;
    if (gap < kEdgeFrac * shortSide) {
        i.state = State::Warn;
        if (gap <= 0.0) std::snprintf(b, sizeof(b), "the target is cut by the edge of the %d x %d frame: centre it, or use a larger one", in.w, in.h);
        else            std::snprintf(b, sizeof(b), "the target is %.0f px from the edge of the %d x %d frame: centre it, or use a larger one", gap, in.w, in.h);
        i.text = b;
        return i;
    }
    if (in.w > kSmallBoxW && shortSide > kRoomyRatio * dia) {
        i.state = State::Note;
        std::snprintf(b, sizeof(b), "%d x %d around a target about %.0f px across: a smaller frame would run faster", in.w, in.h, dia);
        i.text = b;
        return i;
    }
    i.state = State::Good;
    std::snprintf(b, sizeof(b), "%d x %d, the target %.0f px clear of the edge", in.w, in.h, gap);
    i.text = b;
    return i;
}

inline Item FocusItem(const In& in) {
    Item i; i.name = "Focus";
    char b[200];
    if (in.focuserMoving) { i.state = State::Warn; i.text = "the focuser is moving: wait for it"; return i; }
    switch (in.focus) {
        case FocusState::Focused:
            i.state = State::Good;
            std::snprintf(b, sizeof(b), "FOCUSED: %.0f%% of the sharpness after the last autofocus", in.focusRatio * 100.0f);
            i.text = b; break;
        case FocusState::Soft:
            i.state = State::Warn;
            std::snprintf(b, sizeof(b), "SOFT: %.0f%% of the sharpness after the last autofocus. Refocus, or the seeing has worsened", in.focusRatio * 100.0f);
            i.text = b; break;
        case FocusState::Out:
            i.state = State::Warn;
            std::snprintf(b, sizeof(b), "OUT: %.0f%% of the sharpness after the last autofocus. Refocus", in.focusRatio * 100.0f);
            i.text = b; break;
        case FocusState::Measuring:
            i.text = "autofocus has just finished: measuring the reference"; break;
        default:
            i.text = "not known: no autofocus on this target yet"; break;
    }
    return i;
}

inline Item ExposureItem(const In& in) {
    Item i; i.name = "Exposure";
    char b[200];
    if (!in.frameValid) { i.text = "no frame from the camera yet"; return i; }
    if (!in.filled && !in.targetFound) { i.text = "no target to measure"; return i; }
    const double pct = in.highlightDN / 255.0 * 100.0;
    if (in.clipPct > kAfMaxClipPct) {
        i.state = State::Warn;
        std::snprintf(b, sizeof(b), "%.1f%% of the target is clipped: lower the exposure or gain", in.clipPct);
    } else if (pct < exposure::LevelPctForStops(exposure::UNDER_STOPS)) {
        i.state = State::Warn;
        std::snprintf(b, sizeof(b), "the target peaks at %.0f%%, near the noise: raise the exposure or gain", pct);
    } else if (pct < exposure::LevelPctForStops(exposure::GOOD_STOPS)) {
        i.state = State::Note;
        std::snprintf(b, sizeof(b), "the target peaks at %.0f%%: room for more exposure or gain", pct);
    } else {
        i.state = State::Good;
        std::snprintf(b, sizeof(b), "the target peaks at %.0f%%, not clipped", pct);
    }
    i.text = b;
    return i;
}

inline Item TrackingItem(const In& in) {
    Item i; i.name = "Tracking";
    if (in.lockHeld)         { i.state = State::Good; i.text = "PLANET LOCK is holding the target"; }
    else if (in.lockRunning) { i.state = State::Warn; i.text = "PLANET LOCK is still searching or calibrating: wait for LOCKED"; }
    else if (!in.mountConnected) i.text = "no mount connected";
    else if (in.mountTracking) { i.state = State::Note; i.text = "the mount is tracking; PLANET LOCK is off"; }
    else                     { i.state = State::Warn; i.text = "the mount is not tracking: the target will drift out"; }
    return i;
}

inline Item LengthItem(const In& in) {
    Item i; i.name = "Run length";
    const Length len = LengthOf(in);
    const bool window = in.windowSec > 0.0;
    const std::string whose = in.body.empty() ? std::string("the rotation window")
                                              : in.body + "'s rotation window";
    if (len.atWindow) {
        i.state = State::Good;
        i.text = "stops at " + Clock(len.sec) + ", " + whose;
        return i;
    }
    if (len.endless) {
        if (!window) { i.state = State::Note; i.text = "no limit: it runs until you stop it"; return i; }
        i.state = State::Warn;
        i.text = "no limit, and " + whose + " is " + Clock(in.windowSec) + ": detail blurs after that";
        return i;
    }
    if (!len.known) {
        i.text = "not known: no frame rate yet";
        if (window) i.text += " (" + whose + " is " + Clock(in.windowSec) + ")";
        return i;
    }
    if (window && len.sec > in.windowSec) {
        i.state = State::Warn;
        i.text = Clock(len.sec) + " is past " + whose + " of " + Clock(in.windowSec) +
                 ": shorten it, or turn on the derotation stop";
        return i;
    }
    i.state = State::Good;
    i.text = Clock(len.sec) + (window ? ", inside " + whose + " of " + Clock(in.windowSec) : std::string());
    return i;
}

inline Item DiskItem(const In& in) {
    Item i; i.name = "Disk";
    char b[260];
    const std::string vol = in.volume.empty() ? std::string("the output drive") : in.volume;
    if (in.flushing) {
        i.state = State::Bad; i.saidElsewhere = true;
        i.text = "still writing the last recording: RECORD is back when FLUSHING ends";
        return i;
    }
    if (!in.formatRefusal.empty()) {
        i.state = State::Bad; i.saidElsewhere = true; i.text = in.formatRefusal;
        return i;
    }
    // Space: the run's frames at their raw size (a compressed format needs
    // less), and the floor the writer stops at (DiskGuard).
    double frames = -1.0;
    const Length len = LengthOf(in);
    if (len.known && in.fps > 0.0) frames = len.sec * in.fps;
    if (in.byFrames && in.limitFrames > 0 && (frames < 0.0 || frames > in.limitFrames)) frames = in.limitFrames;
    const double floorB = (double)DiskFloorBytes(0, 0, frames > 0.0 ? (uint64_t)frames : 0);
    if (in.freeKnown && (double)in.freeBytes <= floorB) {
        i.state = State::Bad;
        std::snprintf(b, sizeof(b), "%s is full (%.1f GB free)", vol.c_str(), in.freeBytes / 1e9);
        i.text = b;
        return i;
    }
    const double need = frames > 0.0 ? frames * in.frameBytes : 0.0;
    if (in.freeKnown && need > 0.0 && need + floorB > (double)in.freeBytes) {
        i.state = State::Warn;
        std::snprintf(b, sizeof(b), "the run needs %.1f GB and %s has %.1f GB free: it will stop early", need / 1e9, vol.c_str(), in.freeBytes / 1e9);
        i.text = b;
        return i;
    }
    const DiskVerdict dv = JudgeDiskRate(in.frameBytes, in.fps, in.diskMBs, in.bufferBytes, in.volume);
    // A buffer that outlasts the run loses nothing.
    if (dv.warn && !(len.known && dv.fillSec > len.sec)) {
        i.state = State::Warn; i.saidElsewhere = true;
        std::snprintf(b, sizeof(b), "%.0f MB/s into %s, which has managed %.0f: frames drop after about %.0f s",
                      dv.needMBs, vol.c_str(), dv.haveMBs, dv.fillSec > 0.0 ? dv.fillSec : 0.0);
        i.text = b;
        return i;
    }
    if (!in.freeKnown) { i.text = "the free space on " + vol + " could not be read"; return i; }
    i.state = State::Good;
    if (need > 0.0) std::snprintf(b, sizeof(b), "%.1f GB of the %.0f GB free on %s", need / 1e9, in.freeBytes / 1e9, vol.c_str());
    else            std::snprintf(b, sizeof(b), "%.0f GB free on %s", in.freeBytes / 1e9, vol.c_str());
    i.text = b;
    return i;
}

struct List {
    std::vector<Item> items;
    int Count(State s) const {
        int n = 0;
        for (const auto& i : items) if (i.state == s) ++n;
        return n;
    }
    int Problems() const { return Count(State::Warn) + Count(State::Bad); }
    const Item* Find(const std::string& name) const {
        for (const auto& i : items) if (i.name == name) return &i;
        return nullptr;
    }
};

// In the order they are put right at the scope.
inline List Build(const In& in) {
    List l;
    if (in.light) {
        l.items.push_back(FrameItem(in));
        l.items.push_back(TrackingItem(in));
        l.items.push_back(FocusItem(in));
        l.items.push_back(ExposureItem(in));
        if (in.fading) {
            Item f; f.name = "Sky"; f.state = State::Warn;
            f.text = "the target is fading: look for dew or cloud";
            l.items.push_back(f);
        }
    }
    l.items.push_back(LengthItem(in));
    l.items.push_back(DiskItem(in));
    return l;
}

// The one notice as a hand-pressed RECORD starts: the worst line no other
// notice carries, and how many more there are. Empty when there is nothing
// to say, which is most runs.
inline std::string Notice(const List& l) {
    const Item* worst = nullptr;
    int n = 0;
    for (const auto& i : l.items) {
        if (i.saidElsewhere || (i.state != State::Warn && i.state != State::Bad)) continue;
        ++n;
        if (!worst || (i.state == State::Bad && worst->state != State::Bad)) worst = &i;
    }
    if (!worst) return "";
    std::string s = "Recording, but check " + worst->name + ": " + worst->text;
    if (n > 1) s += " (and " + std::to_string(n - 1) + " more: press E)";
    return s;
}

inline const char* Word(State s) {
    switch (s) {
        case State::Good: return "OK";
        case State::Note: return "NOTE";
        case State::Warn: return "CHECK";
        case State::Bad:  return "FIX";
        default:          return "?";
    }
}

// One log line per run, so a poor run can be read back against what was
// known when it started.
inline std::string LogLine(const List& l) {
    std::string s;
    for (const auto& i : l.items) {
        if (!s.empty()) s += " | ";
        s += i.name + " " + Word(i.state);
        if (i.state != State::Good) s += ": " + i.text;
    }
    return s;
}

}  // namespace raduk::core::reccheck
