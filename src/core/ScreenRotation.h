#pragma once
// ============================================================
// ScreenRotation.h -- the panel screens swap round, windows and all
// ============================================================
//
// The owner, 2026-11-22: "To prevent screen burn the 4 display monitors
// should rotate their full screen windows from monitor to monitor every
// 15 minutes." A sky map or status board held still for a night leaves
// its outline on a panel; moving each one to the next screen in turn
// spreads the wear across all of them.
//
// The owner, 2026-12-12, refining it: "I want the 4 "panel" monitors
// to swap. Not the main screen: full screen or windowed they should
// return to their previous condition."
//
// So the rotation now moves SCREENS, not just full-screen windows:
//   - the main screen -- the one holding the main window with the live
//     preview, which the caller marks `excluded` -- takes no part, and
//     nothing on it moves (the second sky map lives there);
//   - every other screen is a panel screen. Taken left to right (then
//     top to bottom), everything on panel screen i moves to panel
//     screen i+1, the last to the first -- full screen, maximised or an
//     ordinary window alike, hidden ones too, so a panel closed now
//     opens on the same screen as its neighbours later;
//   - a window keeps its condition: one filling its screen fills the
//     new one the same way, and an ordinary window keeps its size and
//     its place within the work area, nudged in only if the new screen
//     is smaller. N turns bring every window back where it started.
//
// Before this only full-screen windows moved, and only among the
// screens holding one, so ordinary panels never moved and a screen of
// them was never part of the swap.
//
// `stay` marks a window that is never moved but, unlike `excluded`,
// does not make its screen the main one (minimised windows, and hidden
// maximised ones, which cannot be moved without being shown).
//
// Pure: the caller enumerates monitors and windows and applies the moves.
// ============================================================

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <vector>

namespace raduk::core::rotation {

struct Rect { long l = 0, t = 0, r = 0, b = 0; };

struct Screen {
    Rect full, work;
    bool primary = false;
};

struct Win {
    intptr_t id = 0;          // the caller's handle
    Rect rect;
    bool zoomed = false;      // maximised
    bool visible = true;
    bool excluded = false;    // never moved, and its screen is the main one
    bool stay = false;        // never moved (minimised, hidden and maximised)
};

enum class Fill { None, Full, Work, Maximized };

// How a window fills a screen. `slack` absorbs the borders Windows adds
// round a window placed edge to edge.
inline bool Covers(const Rect& w, const Rect& s, long slack) {
    return std::labs(w.l - s.l) <= slack && std::labs(w.t - s.t) <= slack &&
           std::labs(w.r - s.r) <= slack && std::labs(w.b - s.b) <= slack;
}

inline Fill FillOf(const Win& w, const Screen& s, long slack = 10) {
    if (w.zoomed) {
        // A maximised window's rect overhangs the work area by its border.
        const long cx = (w.rect.l + w.rect.r) / 2, cy = (w.rect.t + w.rect.b) / 2;
        if (cx >= s.full.l && cx < s.full.r && cy >= s.full.t && cy < s.full.b) return Fill::Maximized;
        return Fill::None;
    }
    if (Covers(w.rect, s.full, slack)) return Fill::Full;
    if (Covers(w.rect, s.work, slack)) return Fill::Work;
    return Fill::None;
}

struct Move {
    intptr_t id = 0;
    int from = -1, to = -1;   // indexes into the screens given
    Fill fill = Fill::None;   // None: an ordinary window
    Rect target;              // where it goes (for Maximized: the new screen's work area)
};

inline bool Contains(const Rect& r, long x, long y) {
    return x >= r.l && x < r.r && y >= r.t && y < r.b;
}

// The screen whose area holds the centre of a rect, or -1.
inline int ScreenOf(const std::vector<Screen>& screens, const Rect& r) {
    const long cx = (r.l + r.r) / 2, cy = (r.t + r.b) / 2;
    for (int s = 0; s < (int)screens.size(); ++s)
        if (Contains(screens[s].full, cx, cy)) return s;
    return -1;
}

// An ordinary window moved from one work area to another: same size and
// the same offset from the work area's corner, pulled in to fit, shrunk
// only if the new work area is smaller than the window.
inline Rect TranslateRect(const Rect& r, const Rect& fromWork, const Rect& toWork) {
    long w = r.r - r.l, h = r.b - r.t;
    const long tw = toWork.r - toWork.l, th = toWork.b - toWork.t;
    if (w > tw) w = tw;
    if (h > th) h = th;
    long l = toWork.l + (r.l - fromWork.l);
    long t = toWork.t + (r.t - fromWork.t);
    if (l + w > toWork.r) l = toWork.r - w;
    if (t + h > toWork.b) t = toWork.b - h;
    if (l < toWork.l) l = toWork.l;
    if (t < toWork.t) t = toWork.t;
    return {l, t, l + w, t + h};
}

// The panel screens, in turn order: every screen but the main one(s),
// left to right, then top to bottom. The main screen is the one an
// excluded window sits on; with none excluded, the primary.
inline std::vector<int> PanelRing(const std::vector<Screen>& screens, const std::vector<Win>& wins) {
    std::vector<int> mains;
    for (const Win& w : wins)
        if (w.excluded) {
            const int s = ScreenOf(screens, w.rect);
            if (s >= 0 && std::find(mains.begin(), mains.end(), s) == mains.end()) mains.push_back(s);
        }
    if (mains.empty())
        for (int s = 0; s < (int)screens.size(); ++s)
            if (screens[s].primary) mains.push_back(s);
    std::vector<int> ring;
    for (int s = 0; s < (int)screens.size(); ++s)
        if (std::find(mains.begin(), mains.end(), s) == mains.end()) ring.push_back(s);
    std::sort(ring.begin(), ring.end(), [&](int a, int b) {
        const Rect& ra = screens[a].full; const Rect& rb = screens[b].full;
        return ra.l != rb.l ? ra.l < rb.l : ra.t < rb.t;
    });
    return ring;
}

// Where a screen's contents are after `turns` turns (negative: before).
// A screen not in the ring stays put. Used backwards by the layout save,
// which records where the windows live, not where the rotation has them.
inline int ScreenAfter(const std::vector<int>& ring, int screen, int turns) {
    const auto it = std::find(ring.begin(), ring.end(), screen);
    if (it == ring.end() || ring.empty()) return screen;
    const int n = (int)ring.size();
    const int at = (int)(it - ring.begin());
    return ring[(((at + turns) % n) + n) % n];
}

// The moves for one turn. Fewer than two panel screens: nothing to do.
inline std::vector<Move> PlanRotation(const std::vector<Screen>& screens, const std::vector<Win>& wins) {
    const std::vector<int> ring = PanelRing(screens, wins);
    if (ring.size() < 2) return {};
    std::vector<Move> out;
    for (const Win& w : wins) {
        if (w.excluded || w.stay) continue;
        // How it fills a screen, if it does; otherwise where its centre is.
        int from = -1;
        Fill fill = Fill::None;
        for (int s = 0; s < (int)screens.size(); ++s) {
            const Fill f = FillOf(w, screens[s]);
            if (f != Fill::None) { from = s; fill = f; break; }
        }
        if (from < 0) from = ScreenOf(screens, w.rect);
        if (from < 0) continue;                 // on no screen: leave it
        const int to = ScreenAfter(ring, from, 1);
        if (to == from) continue;               // the main screen
        Move m;
        m.id = w.id; m.from = from; m.to = to; m.fill = fill;
        m.target = fill == Fill::Full ? screens[to].full
                 : fill == Fill::None ? TranslateRect(w.rect, screens[from].work, screens[to].work)
                 : screens[to].work;
        out.push_back(m);
    }
    return out;
}

// When the next turn is due. Off when minutes <= 0. A turn is put off,
// not skipped, while the owner is dragging something (`busy`).
class RotationTimer {
public:
    void Configure(int minutes) { m_periodSec = minutes > 0 ? (int64_t)minutes * 60 : 0; }
    bool Enabled() const { return m_periodSec > 0; }
    // Called on each tick with seconds on any steady clock.
    bool Due(int64_t nowSec, bool busy) {
        if (!Enabled()) return false;
        if (m_lastSec < 0) { m_lastSec = nowSec; return false; }   // the first period starts now
        if (nowSec - m_lastSec < m_periodSec || busy) return false;
        m_lastSec = nowSec;
        return true;
    }
    void Restart(int64_t nowSec) { m_lastSec = nowSec; }   // after a layout change or a manual turn
private:
    int64_t m_periodSec = 0;
    int64_t m_lastSec = -1;
};

} // namespace raduk::core::rotation
