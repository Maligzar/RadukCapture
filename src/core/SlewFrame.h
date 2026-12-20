#pragma once
// ============================================================
//  SlewFrame.h -- phase 217.0: the frame after a slew to a planet
//
//  The owner, 2026-12-20: "When we slew to a planet it should always
//  default to full view. At least until we have far more precision with
//  the mount. Make this a preference. Default is Full. Preference allows
//  you to switch it to 'profile ROI'".
//
//  Why (his StarMachine session, 2026-12-19 23:51): a Jupiter GoTo landed
//  about 2.9' from the centre, but the Jupiter profile had already set the
//  camera to 480x360, a field of about 1.6' x 1.2', so nothing could see
//  the planet. The full frame found it at once.
//
//  So, with Full (the default), a GoTo to a planet applies the planet's
//  profile (gain, exposure, gamma, white balance, USB, bit depth, limit,
//  prefix, note) but opens the camera on the whole sensor. The profile's
//  own ROI is kept here and comes back on the planet:
//
//    - narrow when PLANET LOCK reaches LOCKED with a centroid: the
//      profile's frame, centred on the planet. A lock from before the
//      slew does not count (the tracker is reset only when the slew
//      ends): the tracker must have been out of LOCKED since the slew;
//    - narrow when a recording is about to start and the planet is in
//      view (a centroid): the profile's frame, centred on it. With no
//      planet in view the recording runs on the full frame, and says so,
//      because a frame centred on nothing would crop the planet out;
//    - forget, without moving anything, when the frame is changed by hand
//      (a dragged box, 640, FULL, LOAD) or a new slew arms it again;
//    - hold, while an autofocus sweep runs (a frame that changes size
//      halfway through a sweep compares two different images) and while
//      LOCATE or a chase owns the frame (it gives its own frame back when
//      it ends, and only then is this one's turn).
//
//  Profile ROI is the behaviour before this phase: the profile's frame
//  straight away. rig.ini [Rig] SlewFrame=Full|ProfileROI, set in PREFS.
//
//  Pure: no Windows, no camera. main.cpp applies what it says through
//  applyFormat and reports the size the camera granted (NoteApplied).
//  tests/slew_frame.cpp checks it.
// ============================================================

#include <cctype>
#include <cstring>
#include <string>

namespace raduk::core {

enum class SlewFrameMode { Full, ProfileRoi };

// The rig.ini value.
inline const char* SlewFrameKey(SlewFrameMode m) {
    return m == SlewFrameMode::ProfileRoi ? "ProfileROI" : "Full";
}

// Anything that is not a clear "profile ROI" is Full, the default.
inline SlewFrameMode ParseSlewFrame(const std::string& s) {
    std::string t;
    for (char c : s) if (!std::isspace((unsigned char)c) && c != '_' && c != '-')
        t += (char)std::tolower((unsigned char)c);
    if (t == "profileroi" || t == "profile" || t == "roi") return SlewFrameMode::ProfileRoi;
    return SlewFrameMode::Full;
}

inline const wchar_t* SlewFrameLabel(SlewFrameMode m) {
    return m == SlewFrameMode::ProfileRoi ? L"Profile ROI" : L"Full";
}

// The planets, as GoTo names them. The Moon, the Sun, stars and deep-sky
// objects keep their profiles' frames (the Moon's is the full sensor
// already; a star is centred by the align and focus tools).
inline bool IsPlanetName(const std::string& name) {
    static const char* const kPlanets[] = {
        "Mercury", "Venus", "Mars", "Jupiter", "Saturn", "Uranus", "Neptune"
    };
    for (const char* p : kPlanets) {
        const size_t n = std::strlen(p);
        if (name.size() != n) continue;
        bool same = true;
        for (size_t i = 0; i < n && same; ++i)
            same = std::tolower((unsigned char)name[i]) == std::tolower((unsigned char)p[i]);
        if (same) return true;
    }
    return false;
}

// Whether a slew to this target opens on the full sensor. Never while a
// recording runs: a slew does not turn a planet recording into a 4K one.
inline bool SlewOpensFull(SlewFrameMode m, const std::string& target, bool recording) {
    return m == SlewFrameMode::Full && !recording && IsPlanetName(target);
}

class SlewFrameHold {
public:
    enum class Act { None, Narrow, Forget };

    struct Out {
        Act         act = Act::None;
        int         w = 0, h = 0;      // frame size to apply (Narrow)
        int         cx = 0, cy = 0;    // its centre, sensor pixels
        const char* why = "";
        bool        warn = false;      // worth telling the operator, not just the log
    };

    struct In {
        bool focusing      = false;    // an autofocus sweep is running
        bool locateBusy    = false;    // LOCATE (or a chase) owns the frame
        bool locked        = false;    // the tracker reached LOCKED
        bool centroidValid = false;
        int  centroidX = 0, centroidY = 0;   // sensor pixels
        int  roiW = 0, roiH = 0;             // the frame now
    };

    bool Pending() const { return m_pending; }
    int  ProfileW() const { return m_profW; }
    int  ProfileH() const { return m_profH; }
    int  FullW() const { return m_fullW; }
    int  FullH() const { return m_fullH; }
    const std::string& Target() const { return m_target; }

    // A slew opened the full frame of fullW x fullH; the profile asked for
    // profW x profH (0 = the whole sensor). Nothing to keep when the
    // profile's frame is the whole sensor already. Returns whether armed.
    bool Arm(const std::string& target, int profW, int profH, int fullW, int fullH) {
        m_pending = false;
        if (fullW <= 0 || fullH <= 0) return false;
        if (profW <= 0) profW = fullW;
        if (profH <= 0) profH = fullH;
        if (profW >= fullW && profH >= fullH) return false;
        m_pending = true;
        m_target = target;
        m_profW = profW < fullW ? profW : fullW;
        m_profH = profH < fullH ? profH : fullH;
        m_fullW = fullW; m_fullH = fullH;
        m_sawUnlocked = false;
        return true;
    }

    // What the camera actually granted for the full frame.
    void NoteApplied(int w, int h) {
        if (m_pending && w > 0 && h > 0) { m_fullW = w; m_fullH = h; }
    }

    // LOAD, a profile ROI preference, or anything else that settles the
    // frame on purpose.
    void Disarm() { m_pending = false; }

    // Every main-loop pass.
    Out Step(const In& in) {
        Out o;
        if (!m_pending) return o;
        if (!in.locked) m_sawUnlocked = true;   // a lock from before the slew is not this one
        if (in.locateBusy) return o;            // its frame, until it gives it back
        if (in.roiW != m_fullW || in.roiH != m_fullH) {
            m_pending = false;
            o.act = Act::Forget;
            o.why = "the frame was changed by hand after the slew: left as it is";
            return o;
        }
        if (in.focusing) return o;              // never under a sweep
        if (in.locked && in.centroidValid && m_sawUnlocked)
            return NarrowOut(in, "locked: the profile's frame, on the planet");
        return o;
    }

    // Right before a recording starts.
    Out BeforeRecording(const In& in) {
        Out o;
        if (!m_pending) return o;
        if (in.roiW != m_fullW || in.roiH != m_fullH) {
            m_pending = false;
            o.act = Act::Forget;
            o.why = "the frame was changed by hand after the slew: left as it is";
            return o;
        }
        if (in.centroidValid)
            return NarrowOut(in, "a recording is starting: the profile's frame, on the planet");
        m_pending = false;
        o.act = Act::Forget;
        o.why = "a recording is starting with no planet in view: recording the full frame";
        o.warn = true;
        return o;
    }

private:
    Out NarrowOut(const In& in, const char* why) {
        m_pending = false;
        Out o;
        o.act = Act::Narrow;
        o.w = m_profW; o.h = m_profH;
        o.cx = in.centroidX; o.cy = in.centroidY;
        o.why = why;
        return o;
    }

    bool        m_pending = false;
    std::string m_target;
    int         m_profW = 0, m_profH = 0;
    int         m_fullW = 0, m_fullH = 0;
    bool        m_sawUnlocked = false;
};

} // namespace raduk::core
