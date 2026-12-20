#pragma once
// Phase 176.5: LOCATE, a search for a target that a GoTo missed.
//
// Two pure pieces, no I/O:
//   LocateSpiral   -- an outward square spiral of look points, nearest
//                     first, in sky degrees around the expected position.
//   LocateSearch   -- step-and-look: move, settle, look at a few frames,
//                     and stop on a centroid seen on two looks in a row,
//                     at the radius limit, at the time limit, or on Abort.
//
// Why a spiral and not an S raster: a GoTo miss is most likely small, so
// searching nearest-first finds a 0.3-degree miss in a few looks, where a
// raster finds it only when its row comes up (plan, 176.5).
// Why step-and-look: a planet smears into a streak while the mount moves
// and the centroid will not find it.
//
// The caller owns the hardware. It turns a requested offset into a mount
// move, says when the move is done, and reports per look whether a
// centroid was found. tests/locate_search.cpp drives it on a simulated sky.

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <string>
#include <vector>

namespace raduk::core {

struct LocatePoint {
    double dx = 0, dy = 0;   // sky degrees: dx along azimuth (on the sky), dy in altitude
    int    ring = 0;         // 0 = the expected position itself
};

// Outward square spiral in step units: (0,0), then E, N, W, W, S, S, E, E,
// E, ... with leg lengths 1,1,2,2,3,3,... The two axes have their own
// step, because the full frame is not square (3840x2160 is 16:9). Points
// more than maxRadiusDeg from the start on either axis are dropped, so the
// search covers a rectangle of half-width maxRadiusDeg.
inline std::vector<LocatePoint> LocateSpiral(double stepXDeg, double stepYDeg,
                                             double maxRadiusDeg) {
    std::vector<LocatePoint> out;
    if (stepXDeg <= 0 || stepYDeg <= 0) return out;
    const int maxX = (int)std::floor(maxRadiusDeg / stepXDeg + 1e-9);
    const int maxY = (int)std::floor(maxRadiusDeg / stepYDeg + 1e-9);
    const int maxRing = (std::max)(maxX, maxY);
    int x = 0, y = 0;
    out.push_back({0, 0, 0});
    static const int dirs[4][2] = {{1, 0}, {0, 1}, {-1, 0}, {0, -1}};
    int d = 0;
    for (int leg = 1; leg <= 2 * maxRing + 1; ++leg) {
        for (int rep = 0; rep < 2; ++rep) {
            for (int i = 0; i < leg; ++i) {
                x += dirs[d][0]; y += dirs[d][1];
                if (std::abs(x) <= maxX && std::abs(y) <= maxY)
                    out.push_back({x * stepXDeg, y * stepYDeg, (std::max)(std::abs(x), std::abs(y))});
            }
            d = (d + 1) % 4;
        }
    }
    return out;
}

class LocateSearch {
public:
    enum class State { Idle, Moving, Settling, Looking, Returning, Found, NotFound, Aborted };

    struct Config {
        // ~80% of the full-resolution field on each axis, so looks overlap.
        // 3840x2160 at 0.203 "/px is 0.217 x 0.122 deg.
        double stepXDeg     = 0.17;
        double stepYDeg     = 0.10;
        double maxRadiusDeg = 1.0;    // rig.ini LocateMaxDeg
        double settleSec    = 1.0;
        int    looksPerStep = 3;      // frames examined at each point
        double timeLimitSec = 600.0;
        // Phase 208.0 (the owner, 2026-12-19: "it should return home after
        // each slew so we can ensure the whole sky is searched"): go back to
        // the starting point, and look there, between legs, so the pattern
        // stays anchored on the target. Point: after every point (the default;
        // the owner, 2026-12-20: "After every look"); Ring: after each ring of
        // points; Off: never (before 208.0).
        enum class Home { Off, Ring, Point };
        Home returnHome = Home::Point;
    };

    // Hardware hooks, supplied by the caller.
    // Move to (dx, dy) sky degrees from the expected position. Return false
    // if a guard (altitude floor, cord wrap, sun) forbids that point: it is
    // skipped, not taken.
    std::function<bool(double dx, double dy)> moveTo;
    std::function<bool()>                     moveDone;
    std::function<void(const std::string&)>   log;
    // Optional: why moveTo last refused a point, so a search that could
    // take none of them says so (2026-12-06; it said only "radius limit").
    std::function<std::string()>              lastRefusal;
    // Phase 208.0 (the owner, 2026-12-20, LOCATE on Jupiter 03:54-03:59: "I
    // saw Jupiter pass through a couple times on Locate which is why I
    // stopped it"): every frame is watched during a move too. A frame that
    // shows the planet while the mount slews ends that move (cancelMove), and
    // the search goes back to where the encoders pointed at that frame
    // (seenWhileMoving fills it in, sky degrees from the start, with the
    // planet's own offset in the frame added when known) and looks there and
    // at its eight neighbours before the pattern goes on.
    std::function<bool(LocatePoint&)>         seenWhileMoving;
    std::function<void()>                     cancelMove;
    static constexpr int kMaxBacktracks = 3;

    void Start(const Config& c, double now) {
        StartPoints(c, LocateSpiral(c.stepXDeg, c.stepYDeg, c.maxRadiusDeg), now);
    }
    // Phase 208.0: the caller's own look points (ChasePattern), in order;
    // the first is the starting point itself.
    void StartPoints(const Config& c, std::vector<LocatePoint> pts, double now) {
        m_cfg = c;
        m_pts = std::move(pts);
        m_idx = -1; m_looks = 0; m_hitsThisStep = 0; m_prevHit = false;
        m_skipped = 0; m_visited = 0; m_homeLooks = 0; m_t0 = now;
        m_backtracks = 0; m_movingFrames = 0;
        m_atHome = false; m_stopping = false; m_reason.clear();
        m_state = State::Moving;
        Advance(now);
    }

    // Ends at once, where the mount is (STOP, a new GoTo, HOME).
    void Abort(const std::string& why) {
        if (Active()) { m_state = State::Aborted; m_reason = why; Say("[LOCATE] stopped: " + why); }
    }
    // Phase 208.0: ends by going back to the starting point first (the
    // button pressed again). Aborted once it is there.
    void Stop(const std::string& why) {
        if (!Active()) return;
        if (m_state == State::Returning) { m_stopping = true; m_reason = why; return; }
        m_reason = why; m_stopping = true;
        Say("[LOCATE] stopping: " + why + "; going back to the starting point");
        BeginReturn();
    }

    // Call often (e.g. every frame or 10 Hz).
    void Tick(double now) {
        if (!Active()) return;
        if (now - m_t0 > m_cfg.timeLimitSec && m_state != State::Returning) {
            m_reason = "time limit"; BeginReturn(); return;
        }
        if (m_state == State::Moving && moveDone && moveDone()) {
            if (m_movingFrames > 0)
                Say("[LOCATE] move done: " + std::to_string(m_movingFrames)
                    + " frames watched on the way, none showed the planet");
            m_movingFrames = 0;
            m_state = State::Settling; m_settleT0 = now;
        } else if (m_state == State::Settling && now - m_settleT0 >= m_cfg.settleSec) {
            m_state = State::Looking; m_looks = 0; m_hitsThisStep = 0;
        } else if (m_state == State::Returning && moveDone && moveDone()) {
            if (m_stopping) {
                m_state = State::Aborted;
                Say("[LOCATE] stopped: " + m_reason + "; back at the starting point");
            } else {
                m_state = State::NotFound;
                Say("[LOCATE] not found within " + Fmt(m_cfg.maxRadiusDeg) + " deg (" + m_reason
                    + "); back at the starting point");
            }
        }
    }

    // Report each analysed frame while the mount moves to a look point or
    // back to the start (208.0).
    void OnMovingFrame(bool centroidFound) {
        if (m_state != State::Moving) return;
        ++m_movingFrames;
        if (!centroidFound || m_backtracks >= kMaxBacktracks || !seenWhileMoving) return;
        // Already on the way back to a sighting: that is where it will look.
        if (!m_atHome && m_idx >= 0 && m_idx < (int)m_pts.size() && m_pts[m_idx].ring < 0) return;
        LocatePoint p;
        if (!seenWhileMoving(p)) return;
        ++m_backtracks;
        Say("[LOCATE] the planet showed in a frame during the move, near " + Fmt(p.dx) + ", " + Fmt(p.dy)
            + " deg: going back to it (" + std::to_string(m_backtracks) + " of " + std::to_string(kMaxBacktracks) + ")");
        if (cancelMove) cancelMove();
        // There first, then its eight neighbours; ring -1: no trip back to the
        // start between them.
        std::vector<LocatePoint> local;
        local.push_back({p.dx, p.dy, -1});
        for (int j = -1; j <= 1; ++j) for (int i = -1; i <= 1; ++i)
            if (i || j) local.push_back({p.dx + i * m_cfg.stepXDeg, p.dy + j * m_cfg.stepYDeg, -1});
        const int at = m_atHome ? m_idx + 1 : (std::max)(m_idx, 0);
        // The point being moved to is not looked at now: it comes after the local ones.
        m_pts.insert(m_pts.begin() + (std::min)(at, (int)m_pts.size()), local.begin(), local.end());
        m_idx = at - 1;
        m_atHome = false; m_prevHit = false; m_movingFrames = 0;
        Advance(m_t0);
    }
    int Backtracks() const { return m_backtracks; }

    // Report one examined frame while Looking.
    void OnLook(bool centroidFound) {
        if (m_state != State::Looking) return;
        ++m_looks;
        if (centroidFound) ++m_hitsThisStep;
        if (m_looks < m_cfg.looksPerStep) return;
        const bool hit = m_hitsThisStep * 2 > m_cfg.looksPerStep;   // a majority of the frames
        ++m_visited;
        if (hit && m_prevHit) {
            m_state = State::Found;
            Say("[LOCATE] found at " + Fmt(Cur().dx) + ", " + Fmt(Cur().dy) + " deg after "
                + std::to_string(m_visited) + " looks" + (m_atHome ? " (back at the starting point)" : ""));
            return;
        }
        if (hit) { m_prevHit = true; m_looks = 0; m_hitsThisStep = 0; return; }  // look again, same place
        m_prevHit = false;
        m_state = State::Moving;
        Advance(m_t0);
    }

    State  GetState() const { return m_state; }
    bool   Active() const {
        return m_state == State::Moving || m_state == State::Settling
            || m_state == State::Looking || m_state == State::Returning;
    }
    bool   Looking() const { return m_state == State::Looking; }
    int    Visited() const { return m_visited; }
    int    Skipped() const { return m_skipped; }
    int    TotalPoints() const { return (int)m_pts.size(); }
    int    HomeLooks() const { return m_homeLooks; }   // 208.0: looks back at the starting point
    // Offset of the current (or found) point, sky degrees.
    LocatePoint Cur() const {
        if (m_atHome) return LocatePoint{};
        return (m_idx >= 0 && m_idx < (int)m_pts.size()) ? m_pts[m_idx] : LocatePoint{};
    }
    const std::string& Reason() const { return m_reason; }

private:
    void Advance(double) {
        // Phase 208.0: back to the start between legs. Not after the start
        // itself, nor after a look at the start, nor before the first point.
        if (m_atHome) {
            m_atHome = false;
        } else if (m_cfg.returnHome != Config::Home::Off && m_idx >= 0 && m_idx + 1 < (int)m_pts.size()) {
            const LocatePoint& was = m_pts[m_idx];
            const LocatePoint& next = m_pts[m_idx + 1];
            const bool away = was.dx != 0.0 || was.dy != 0.0;
            const bool leg = m_cfg.returnHome == Config::Home::Point || next.ring > was.ring;
            if (away && leg && next.ring >= 0 && moveTo && moveTo(0.0, 0.0)) {
                m_atHome = true; ++m_homeLooks;
                Say("[LOCATE] back to the starting point to look, before ring " + std::to_string(next.ring));
                return;
            }
        }
        while (++m_idx < (int)m_pts.size()) {
            const auto& p = m_pts[m_idx];
            if (moveTo && moveTo(p.dx, p.dy)) {
                Say("[LOCATE] look " + std::to_string(m_idx + 1) + " of " + std::to_string(m_pts.size())
                    + " at " + Fmt(p.dx) + ", " + Fmt(p.dy) + " deg (ring " + std::to_string(p.ring) + ")");
                return;
            }
            ++m_skipped;
        }
        m_reason = "radius limit";
        if (m_visited == 0 && m_skipped == (int)m_pts.size()) {
            m_reason = "every point was refused";
            const std::string w = lastRefusal ? lastRefusal() : std::string();
            if (!w.empty()) m_reason += ": " + w;
        }
        BeginReturn();
    }
    void BeginReturn() {
        m_state = State::Returning;
        m_idx = -1; m_atHome = false;
        if (!moveTo || !moveTo(0, 0)) {   // back to the expected position
            m_state = State::NotFound;
            Say("[LOCATE] not found (" + m_reason + "); could not return to the start");
        }
    }
    void Say(const std::string& s) { if (log) log(s); }
    static std::string Fmt(double v) { char b[32]; std::snprintf(b, sizeof b, "%.2f", v); return b; }

    Config m_cfg;
    std::vector<LocatePoint> m_pts;
    int    m_idx = -1, m_looks = 0, m_hitsThisStep = 0, m_skipped = 0, m_visited = 0;
    bool   m_prevHit = false;
    bool   m_atHome = false, m_stopping = false;   // 208.0
    int    m_homeLooks = 0;
    int    m_backtracks = 0, m_movingFrames = 0;   // 208.0
    double m_t0 = 0, m_settleT0 = 0;
    State  m_state = State::Idle;
    std::string m_reason;
};

// Whether LOCATE may start now, and if not, why (shown on the bar). Pure:
// main.cpp fills the inputs from the live objects, and the same answer
// enables the button every 500 ms.
// lockStage: PLANET LOCK. PlainSearch is the search a GoTo starts on
// arrival (no corrections, never advances with nothing in the frame), so
// LOCATE takes it over; Busy is anything further along, or the full
// sequence PLANET LOCK runs, which LOCATE leaves alone. The 2026-12-06
// case: a sky-map GoTo onto an empty frame left LOCATE greyed out behind
// that search.
struct LocateGate {
    enum class Lock { Off, PlainSearch, Busy };
    bool mountConnected = false;
    bool haveTarget     = false;   // a GoTo has been made
    bool slewing        = false;
    bool runsWaiting    = false;   // a GOTO + RUNS waits for its lock
    Lock lockStage      = Lock::Off;
    bool centroidInView = false;
    bool recording      = false;
    bool autofocusBusy  = false;
    // 2026-12-06: non-empty when the target itself is outside LOCATE's
    // limits (SkyRun.h WithinLimits, through ForAttendedSearch), with why.
    // Refused at the button, so a search that could take no point never
    // starts and the reason is on screen.
    std::string targetOutside;

    bool CanStart(std::string* why = nullptr) const {
        auto no = [&](const char* w) { if (why) *why = w; return false; };
        if (!mountConnected)         return no("no mount");
        if (!haveTarget)             return no("no target: GoTo one first");
        if (!targetOutside.empty()) {
            if (why) *why = "the target is outside the limits: it is " + targetOutside;
            return false;
        }
        if (slewing)                 return no("the mount is slewing");
        if (runsWaiting)             return no("GOTO + RUNS is waiting for its lock");
        if (lockStage == Lock::Busy) return no("PLANET LOCK is on");
        if (centroidInView)          return no("a centroid is already in view");
        if (recording)               return no("recording");
        if (autofocusBusy)           return no("autofocus is running");
        return true;
    }
};

} // namespace raduk::core
