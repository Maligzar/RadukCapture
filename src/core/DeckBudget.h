#pragma once
// ============================================================
// DeckBudget.h -- phase 212.0: what the telemetry deck may spend
//
// The owner said the 3D "does not compete with anything else for
// resources". On the screen it is right: nothing else is drawn there. On
// the machine it would be wrong if left alone: the deck runs on the same
// computer as a 4K capture at 38 fps, whose writer moves ~320 MB/s into
// RAM and ~190 MB/s to S:. So the deck spends to a budget, measured, not
// guessed:
//
//   - a share of ONE core per second (the time its frames took, times the
//     frames it drew), 25 % at rest and 4 % while recording;
//   - a frame rate cap, 20 at rest and 5 while recording (TelemetryDeckRecFps);
//   - while recording, no slow turning: a scene stands still and is drawn
//     again only when its reading changes (about once a second);
//   - a render scale, 1.0 down to 0.4 of the window, smoothed back up when
//     drawing; the text is always drawn sharp at full size, only the 3D
//     goes softer;
//   - nothing at all while the window is hidden or minimised, and, with
//     TelemetryDeckWhileRecording=0, nothing while a recording runs.
//
// It steps down at once when a second's frames went over, and steps back
// up only after five seconds well under (half the budget), so it does not
// hunt. Pure: the window feeds it each frame's time; tests/telemetry_deck.cpp
// proves it holds the budget.
// ============================================================

#include <algorithm>
#include <cstdint>

namespace raduk::core::deckbudget {

struct Settings {
    int   restFps = 20;            // TelemetryDeckFps
    int   recFps  = 5;             // TelemetryDeckRecFps
    bool  whileRecording = true;   // TelemetryDeckWhileRecording (false: pause)
    float restShare = 0.25f;       // of one core, at rest
    float recShare  = 0.04f;       // of one core, while recording
};

struct Plan {
    bool  draw = true;     // false: draw nothing (hidden, minimised, or paused while recording)
    int   fps = 20;        // frames a second to aim for
    float scale = 1.0f;    // render size over window size
    bool  sway = true;     // the scenes turn slowly; false: they stand still
    int   sceneMinMs = 0;  // a scene redraws no oftener than this unless its data or view changed
    int   IntervalMs() const { return fps > 0 ? 1000 / fps : 1000; }
};

constexpr float kScales[] = { 1.0f, 0.85f, 0.7f, 0.55f, 0.4f };
constexpr int kLevels = (int)(sizeof(kScales) / sizeof(kScales[0]));

class Budget {
public:
    explicit Budget(Settings s = {}) : m_s(s) {}
    void SetSettings(const Settings& s) { m_s = s; }
    const Settings& Get() const { return m_s; }

    // Each frame drawn: how long it took (ms of the drawing thread) and when.
    void Frame(double ms, int64_t nowMs) {
        if (m_secStart < 0) m_secStart = nowMs;
        m_secMs += ms;
        m_lastMs = ms;
        if (nowMs - m_secStart >= 1000) Close(nowMs);
    }

    Plan Now(bool visible, bool recording) {
        Plan p;
        if (recording != m_wasRec) {   // a new regime starts from its own top level
            m_wasRec = recording;
            m_level = recording ? 2 : 0;
            m_calm = 0;
        }
        if (!visible || (recording && !m_s.whileRecording)) { p.draw = false; p.fps = 0; return p; }
        p.fps = (std::max)(1, recording ? m_s.recFps : m_s.restFps);
        if (m_level >= kLevels) {                      // the last step: fewer frames
            p.fps = (std::max)(1, p.fps / (1 + (m_level - kLevels + 1)));
        }
        p.scale = kScales[(std::min)(m_level, kLevels - 1)];
        // While recording the scenes stand still and redraw only when what
        // they show changed (a reading, about once a second), so most
        // seconds cost one or two scenes, not five times the frame rate.
        p.sway = !recording;
        p.sceneMinMs = recording ? 1000 : 0;
        m_planFps = p.fps;
        m_rec = recording;
        return p;
    }

    int Level() const { return m_level; }
    double LastSecondShare() const { return m_lastShare; }   // of one core
    double LastFrameMs() const { return m_lastMs; }

private:
    void Close(int64_t nowMs) {
        const double span = (double)(nowMs - m_secStart);
        const double share = span > 0 ? m_secMs / span : 0.0;
        m_lastShare = share;
        const double cap = m_rec ? m_s.recShare : m_s.restShare;
        if (share > cap) {
            m_level = (std::min)(m_level + 1, kLevels + 2);
            m_calm = 0;
        } else if (share < cap * 0.5) {
            if (++m_calm >= 5 && m_level > (m_rec ? 2 : 0)) { --m_level; m_calm = 0; }
        } else {
            m_calm = 0;
        }
        m_secStart = nowMs;
        m_secMs = 0.0;
    }

    Settings m_s;
    int m_level = 0, m_calm = 0, m_planFps = 20;
    bool m_wasRec = false, m_rec = false;
    int64_t m_secStart = -1;
    double m_secMs = 0.0, m_lastShare = 0.0, m_lastMs = 0.0;
};

}  // namespace raduk::core::deckbudget
