#pragma once
// ============================================================
// BitDepthAdvice.h - a planet about to be recorded in 16-bit
//
// The owner's request, 2026-12-12: every recording that night went to
// disk as 16-bit without him noticing ("Add the warning"). The planet
// profiles default to 8-bit; 16-bit came from a saved profile or the
// 16b button. Nothing is changed for him: the app warns and leaves the
// setting where it is.
//
// Why it matters for a planet: a 16-bit frame is twice the bytes of an
// 8-bit one. When the camera is held back by USB, as the ASI678MC was at
// 640x480 (215 fps, "transfer-limited" in the run log), 8-bit can reach
// up to about twice the frame rate, and the files are half the size. The
// sensor reads out at 12 bits, so 16-bit keeps detail 8-bit drops, but on
// a bright disc stacked from thousands of frames that rarely shows.
//
// When it warns: once when the state begins (a planet profile with
// 16-bit, by profile, button or restart), and again at each recording
// start while it holds. The toolbar's button reads "16b!" for as long as
// it holds. Moon, stars and DSO are left alone: the DSO profile is
// 16-bit by design.
// UNVERIFIED(item 91): the warning seen at the scope before and at a 16-bit planet recording
// ============================================================

#include <string>

namespace raduk::core {

inline bool SixteenBitPlanet(const std::string& targetType, int bits) {
    return bits == 16 && targetType == "planet";
}

inline std::string SixteenBitPlanetText() {
    return "This planet is set to record in 16-bit. 8-bit can reach up to about "
           "twice the frame rate when USB is the limit, and halves the file size. "
           "Press 8b to change it; nothing was changed for you.";
}

// Decides when to say it. Step() each tick with whether the state holds
// and whether a recording is running.
class SixteenBitWatch {
public:
    enum class Event { None, Entered, RecordStart };

    Event Step(bool warnState, bool recording) {
        Event ev = Event::None;
        if (warnState && recording && !m_wasRecording) ev = Event::RecordStart;
        else if (warnState && !m_wasWarn && !recording) ev = Event::Entered;
        m_wasWarn = warnState;
        m_wasRecording = recording;
        return ev;
    }

private:
    bool m_wasWarn = false;
    bool m_wasRecording = false;
};

}  // namespace raduk::core
