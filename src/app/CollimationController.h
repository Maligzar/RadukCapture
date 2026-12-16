#pragma once
// ============================================================
//  CollimationController.h -- phase 187.1: the COLLIMATE tool
//
//  187.0 measured a doughnut and solved three screws from a learned
//  response. This runs that with the scope:
//
//    START    the focuser goes out from the last autofocus (or from where
//             it is) by CollimateDefocusSteps, so the star is a ring; the
//             ring is measured over several frames and the median kept.
//    LEARN    "turn screw A one eighth of a turn clockwise", NEXT, measure;
//             then B, then C. Each turn's effect on the shadow is how the
//             coach knows this scope.
//    COACH    the turns that bring the shadow to the middle, worked out
//             from what was learned; turn them, NEXT, measure again. Each
//             round also corrects what was learned (a Broyden update), so a
//             screw that moves more than its first eighth showed is caught.
//    DONE     under 0.05 of the ring's radius. The focuser goes back.
//
//  The offset is kept as a fraction of the ring's radius, so a little
//  focus drift between rounds does not read as a screw's work. Before a
//  measure is used, a ring far from the middle of the frame is brought
//  back (the hook: PLANET LOCK's move, or a GoTo back to the star), because
//  off axis the shadow sits off centre in a well-collimated scope too.
//
//  STOP puts the focuser back where it was. Without a focuser the tool
//  still works on a star already defocused by hand.
//
//  Pure: the focuser, the recentre and the emulator's hands are hooks,
//  tested on Linux (tests/collimation_coach.cpp).
// ============================================================

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

#include "../core/CollimationDonut.h"
#include "../core/CollimationFrame.h"

namespace raduk::app {

struct CollimationHooks {
    std::function<bool(int& pos)> focuserPosition;   // false: no focuser
    std::function<bool(int target)> moveFocuser;     // false: refused
    std::function<bool()> focuserMoving;
    std::function<bool(int& pos)> lastFocus;         // best position of the last good autofocus
    // Move the star by (dx, dy) frame pixels. Returns "" when the move was
    // made or started, else why it could not be.
    std::function<std::string(double dx, double dy)> recentre;
    // The emulator's hands: turn screw 0..2 by this many eighths. Empty on
    // a real scope, where the owner turns them.
    std::function<void(int screw, double eighths)> hands;
    std::function<void(const std::string&)> log;     // "[COLLIMATE] ..."
};

struct CollimationSettings {
    int    defocusSteps = 400;      // rig.ini [focuser] CollimateDefocusSteps
    double settleSec = 2.5;         // after a move or a turn, before measuring
    int    samples = 8;             // frames whose median is one measure
    double goal = 0.05;             // offset / radius that counts as collimated
    double centreTol = 0.10;        // of the frame's short side, before a recentre
    int    maxRecentres = 2;        // per measure
    int    rounds = 3;              // coach rounds before LEARN AGAIN is offered
    double moveTimeoutSec = 120;
};

class CollimationController {
public:
    enum class Stage { Idle, Moving, Settling, Measuring, Turning, Done, Failed };
    enum class Purpose { Baseline, Learn, Coach };

    explicit CollimationController(CollimationHooks h, CollimationSettings s = {})
        : m_h(std::move(h)), m_s(s) {}

    void SetSettings(const CollimationSettings& s) { m_s = s; }
    const CollimationSettings& Settings() const { return m_s; }

    bool Active() const {
        return m_stage == Stage::Moving || m_stage == Stage::Settling ||
               m_stage == Stage::Measuring || m_stage == Stage::Turning;
    }
    Stage GetStage() const { return m_stage; }
    Purpose GetPurpose() const { return m_purpose; }
    int Screw() const { return m_screw; }
    int Round() const { return m_round; }
    const std::string& Message() const { return m_msg; }
    const std::string& Note() const { return m_note; }
    const raduk::core::FrameDonut& Live() const { return m_live; }
    bool HaveMeasure() const { return m_haveMeasure; }
    const raduk::core::DonutResult& Measure() const { return m_measure; }   // px, the last median
    double OffsetFraction() const { return m_haveMeasure ? m_measure.offsetFraction : 0.0; }
    double FirstFraction() const { return m_firstFrac; }
    const double* PlanTurns() const { return m_plan; }
    bool HavePlan() const { return m_havePlan; }
    bool Learned() const { return m_resp.Ready(); }
    int  FocuserStart() const { return m_startPos; }
    bool FocuserMoved() const { return m_moved; }

    // The hint for the next frame's search: the last ring, when there is one.
    bool Hint(double& x, double& y, double& r) const {
        if (!m_live.d.valid) return false;
        x = m_live.d.ringX; y = m_live.d.ringY; r = m_live.d.radiusPx;
        return true;
    }

    void Start(double now) {
        if (Active()) return;
        m_resp = {};
        m_round = 0; m_havePlan = false; m_haveMeasure = false; m_firstFrac = 0;
        m_moved = false; m_note.clear();
        int pos = 0;
        if (m_h.focuserPosition && m_h.focuserPosition(pos)) {
            m_startPos = pos;
            int base = pos, af = 0;
            const bool fromAf = m_h.lastFocus && m_h.lastFocus(af) && af > 0;
            if (fromAf) base = af;
            const int target = base + m_s.defocusSteps;
            if (m_h.moveFocuser && m_h.moveFocuser(target)) {
                m_moved = true;
                m_purpose = Purpose::Baseline;
                m_stage = Stage::Moving;
                m_stageAt = now;
                char b[200];
                std::snprintf(b, sizeof(b), "Defocusing: the focuser goes to %d, %d steps out from %s.",
                              target, m_s.defocusSteps, fromAf ? "the last autofocus" : "where it is");
                m_msg = b;
                Log(std::string("start: ") + b);
                return;
            }
            m_note = "The focuser refused the move, so the star is measured as it is: defocus by hand into a ring if it is not one.";
        } else {
            m_startPos = 0;
            m_note = "No focuser: defocus by hand until the star is a ring.";
        }
        Log("start without a focuser move: " + m_note);
        BeginSettle(Purpose::Baseline, now);
    }

    void Stop(double now) {
        (void)now;
        if (!Active() && m_stage != Stage::Done && m_stage != Stage::Failed) return;
        const bool wasActive = Active();
        RestoreFocuser();
        m_stage = Stage::Idle;
        if (wasActive) {
            m_msg = m_moved ? "Stopped. The focuser is going back to where it was." : "Stopped.";
            Log("stopped");
        }
    }

    // NEXT: the asked turn is made. In the emulator the hands make it.
    bool Next(double now) {
        if (m_stage != Stage::Turning) return false;
        if (m_h.hands) {
            if (m_purpose == Purpose::Learn) m_h.hands(m_screw, 1.0);
            else if (m_purpose == Purpose::Coach)
                for (int i = 0; i < 3; ++i) if (m_plan[i] != 0.0) m_h.hands(i, m_plan[i]);
        }
        BeginSettle(m_purpose, now);
        return true;
    }

    // LEARN AGAIN: forget the response and learn it from where the scope is.
    bool LearnAgain(double now) {
        if (m_stage != Stage::Turning && m_stage != Stage::Done && m_stage != Stage::Failed) return false;
        if (!m_haveMeasure) return false;
        if (!Active()) {   // after DONE or a failure the focuser went back: defocus again first
            Start(now);
            return true;
        }
        m_resp = {};
        m_round = 0; m_havePlan = false;
        Log("learn again");
        BeginLearn(0, Norm(m_measure));
        return true;
    }

    // RECENTRE: move the live ring to the middle of the frame.
    bool Recentre(int frameW, int frameH, double now) {
        if (!Active() || !m_live.d.valid || !m_h.recentre) return false;
        const std::string why = m_h.recentre(frameW / 2.0 - m_live.d.ringX, frameH / 2.0 - m_live.d.ringY);
        if (!why.empty()) { m_note = why; return false; }
        m_note = "Recentred.";
        if (m_stage == Stage::Measuring || m_stage == Stage::Settling) BeginSettle(m_purpose, now);
        return true;
    }

    void Tick(double now) {
        if (m_stage == Stage::Moving) {
            const bool moving = m_h.focuserMoving && m_h.focuserMoving();
            if (!moving) BeginSettle(m_purpose, now);
            else if (now - m_stageAt > m_s.moveTimeoutSec) Fail("The focuser did not arrive. Check it and press START again.");
        } else if (m_stage == Stage::Settling) {
            if (now >= m_settleUntil) {
                m_stage = Stage::Measuring;
                m_samples.clear();
                m_bad = 0;
                m_msg = "Measuring the ring...";
            }
        }
    }

    // One frame's measure (from MeasureDonutInFrame), frame size in pixels.
    void Feed(const raduk::core::FrameDonut& fd, int frameW, int frameH, double now) {
        m_live = fd;
        if (m_stage != Stage::Measuring) return;
        if (!fd.d.valid) {
            ++m_bad;
            if (m_bad >= 3) m_msg = std::string("Waiting for a ring: ") + fd.why + ".";
            return;
        }
        m_samples.push_back(fd.d);
        if ((int)m_samples.size() < m_s.samples) return;

        raduk::core::DonutResult m = MedianOf(m_samples);
        m_samples.clear();
        const double shortSide = (double)(std::min)(frameW, frameH);
        const double off = std::hypot(m.ringX - frameW / 2.0, m.ringY - frameH / 2.0) / (shortSide > 0 ? shortSide : 1.0);
        if (off > m_s.centreTol && m_recentres < m_s.maxRecentres && m_h.recentre) {
            const std::string why = m_h.recentre(frameW / 2.0 - m.ringX, frameH / 2.0 - m.ringY);
            if (why.empty()) {
                ++m_recentres;
                Log("ring off centre, recentring");
                const int keep = m_recentres;
                BeginSettle(m_purpose, now);
                m_recentres = keep;
                m_msg = "Bringing the star back to the middle...";
                return;
            }
            m_note = "The ring is off centre and could not be moved back (" + why + "): centre it by hand for the best result.";
        }
        OnMeasured(m);
    }

private:
    static raduk::core::DonutResult MedianOf(const std::vector<raduk::core::DonutResult>& v) {
        auto med = [&](double raduk::core::DonutResult::*f) {
            std::vector<double> a;
            for (const auto& d : v) a.push_back(d.*f);
            std::nth_element(a.begin(), a.begin() + a.size() / 2, a.end());
            return a[a.size() / 2];
        };
        raduk::core::DonutResult m;
        m.valid = true;
        m.ringX = med(&raduk::core::DonutResult::ringX);
        m.ringY = med(&raduk::core::DonutResult::ringY);
        m.radiusPx = med(&raduk::core::DonutResult::radiusPx);
        m.offsetX = med(&raduk::core::DonutResult::offsetX);
        m.offsetY = med(&raduk::core::DonutResult::offsetY);
        m.holeX = m.ringX + m.offsetX;
        m.holeY = m.ringY + m.offsetY;
        m.offsetFraction = std::hypot(m.offsetX, m.offsetY) / (m.radiusPx > 0 ? m.radiusPx : 1.0);
        m.angleDeg = std::atan2(m.offsetY, m.offsetX) * 180.0 / 3.14159265358979323846;
        return m;
    }

    // The offset in units of the ring's radius.
    static raduk::core::DonutResult Norm(const raduk::core::DonutResult& d) {
        raduk::core::DonutResult n = d;
        const double r = d.radiusPx > 0 ? d.radiusPx : 1.0;
        n.offsetX = d.offsetX / r; n.offsetY = d.offsetY / r;
        return n;
    }

    void BeginSettle(Purpose p, double now) {
        m_purpose = p;
        m_stage = Stage::Settling;
        m_settleUntil = now + m_s.settleSec;
        m_samples.clear();
        m_recentres = 0;
        m_msg = "Letting the image settle...";
    }

    void BeginLearn(int screw, const raduk::core::DonutResult& before) {
        m_before = before;
        m_screw = screw;
        m_purpose = Purpose::Learn;
        m_stage = Stage::Turning;
        static const char* kName[3] = {"A", "B", "C"};
        char b[200];
        std::snprintf(b, sizeof(b), "Learning %d of 3: turn screw %s one eighth of a turn clockwise (seen from the front), then press NEXT.",
                      screw + 1, kName[screw]);
        m_msg = b;
        Log(b);
    }

    void OnMeasured(const raduk::core::DonutResult& m) {
        m_measure = m;
        m_haveMeasure = true;
        const raduk::core::DonutResult n = Norm(m);
        char b[160];
        std::snprintf(b, sizeof(b), "measure: offset %.3f R (%.1f px), radius %.1f px, at %.0f,%.0f",
                      m.offsetFraction, m.offsetFraction * m.radiusPx, m.radiusPx, m.ringX, m.ringY);
        Log(b);

        if (m_purpose == Purpose::Baseline) {
            m_firstFrac = m.offsetFraction;
            if (m.offsetFraction < m_s.goal) { Finish("Already collimated: the shadow is within 0.05 of the radius."); return; }
            BeginLearn(0, n);
            return;
        }
        if (m_purpose == Purpose::Learn) {
            raduk::core::LearnScrew(m_resp, m_screw, m_before, n, 1.0);
            if (m_screw < 2) { BeginLearn(m_screw + 1, n); return; }
            Log("learned all three screws");
            Coach(n);
            return;
        }
        // Coach: correct the response by what the last turns did.
        if (m_havePlan) {
            double tt = 0, px = 0, py = 0;
            for (int i = 0; i < 3; ++i) {
                tt += m_plan[i] * m_plan[i];
                px += m_resp.dx[i] * m_plan[i];
                py += m_resp.dy[i] * m_plan[i];
            }
            if (tt > 0) {
                const double ex = (n.offsetX - m_before.offsetX) - px;
                const double ey = (n.offsetY - m_before.offsetY) - py;
                for (int i = 0; i < 3; ++i) {
                    m_resp.dx[i] += ex * m_plan[i] / tt;
                    m_resp.dy[i] += ey * m_plan[i] / tt;
                }
            }
        }
        if (m.offsetFraction < m_s.goal) {
            char d[200];
            std::snprintf(d, sizeof(d), "Collimated: the shadow is %.3f of the radius off (it was %.3f), after %d round%s.",
                          m.offsetFraction, m_firstFrac, m_round, m_round == 1 ? "" : "s");
            Finish(d);
            return;
        }
        Coach(n);
    }

    void Coach(const raduk::core::DonutResult& n) {
        const raduk::core::ScrewPlan p = raduk::core::SolveScrews(m_resp, n, 0.0);
        if (!p.valid) { Fail(std::string(p.why) + ". Press LEARN AGAIN with larger turns."); return; }
        bool any = false;
        for (int i = 0; i < 3; ++i) {
            // Half eighths: finer than a hand can turn is not worth saying.
            double t = std::round(p.turns[i] * 2.0) / 2.0;
            if (std::fabs(t) < 0.5) t = 0.0;
            m_plan[i] = t;
            any = any || t != 0.0;
        }
        if (!any) {   // the solve wants less than half an eighth on every screw
            int big = 0;
            for (int i = 1; i < 3; ++i) if (std::fabs(p.turns[i]) > std::fabs(p.turns[big])) big = i;
            m_plan[big] = p.turns[big] >= 0 ? 0.5 : -0.5;
        }
        m_havePlan = true;
        m_before = n;
        ++m_round;
        m_purpose = Purpose::Coach;
        m_stage = Stage::Turning;
        m_msg = PlanText();
        if (m_round > m_s.rounds)
            m_note = "This is taking more rounds than it should: LEARN AGAIN measures the screws afresh.";
        Log("round " + std::to_string(m_round) + ": " + m_msg);
    }

    std::string PlanText() const {
        static const char* kName[3] = {"A", "B", "C"};
        std::string s;
        for (int i = 0; i < 3; ++i) {
            if (m_plan[i] == 0.0) continue;
            char b[96];
            const double a = std::fabs(m_plan[i]);
            std::snprintf(b, sizeof(b), "%sscrew %s %g eighth%s %s", s.empty() ? "" : ", ", kName[i], a,
                          a == 1.0 ? "" : "s", m_plan[i] > 0 ? "clockwise" : "counterclockwise");
            s += b;
        }
        return "Round " + std::to_string(m_round) + ": turn " + s + ", then press NEXT.";
    }

    void Finish(const std::string& msg) {
        m_stage = Stage::Done;
        m_msg = msg + (m_moved ? " The focuser is going back." : "");
        Log("done: " + msg);
        RestoreFocuser();
    }

    void Fail(const std::string& msg) {
        m_stage = Stage::Failed;
        m_msg = msg + (m_moved ? " The focuser is going back." : "");
        Log("failed: " + msg);
        RestoreFocuser();
    }

    void RestoreFocuser() {
        if (m_moved && m_h.moveFocuser) {
            m_h.moveFocuser(m_startPos);
            Log("focuser back to " + std::to_string(m_startPos));
        }
        m_moved = false;
    }

    void Log(const std::string& s) { if (m_h.log) m_h.log("[COLLIMATE] " + s); }

    CollimationHooks m_h;
    CollimationSettings m_s;
    Stage m_stage = Stage::Idle;
    Purpose m_purpose = Purpose::Baseline;
    double m_stageAt = 0, m_settleUntil = 0;
    int m_startPos = 0;
    bool m_moved = false;
    int m_screw = 0, m_round = 0, m_bad = 0, m_recentres = 0;
    std::vector<raduk::core::DonutResult> m_samples;
    raduk::core::FrameDonut m_live;
    raduk::core::DonutResult m_measure, m_before;
    bool m_haveMeasure = false;
    double m_firstFrac = 0;
    raduk::core::ScrewResponse m_resp;
    double m_plan[3] = {0, 0, 0};
    bool m_havePlan = false;
    std::string m_msg = "Point at a bright star near the zenith, centre it, then press START.";
    std::string m_note;
};

} // namespace raduk::app
