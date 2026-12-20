// Phase 176.5: tests for core/LocateSearch.h on a simulated sky.
#include "core/LocateSearch.h"
#include "core/SkyRun.h"
#include <cmath>
#include <cstdio>
#include <set>
#include <string>
#include <utility>

using namespace raduk::core;
static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { std::printf("  FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)

// The full frame, 3840x2160 at 0.203 "/px.
static const double FW = 3840 * 0.203 / 3600.0, FH = 2160 * 0.203 / 3600.0;

struct Run { LocateSearch::State st; int looks; double x, y; int moves; };

// Target placed (tx, ty) sky degrees from where the GoTo put us. Each move
// takes 3 ticks of 0.5 s; each look is one frame.
static Run Simulate(double tx, double ty, LocateSearch::Config cfg,
                    std::function<bool(double, double)> guard = nullptr) {
    LocateSearch s;
    double px = 0, py = 0; int moveTicks = 0, moves = 0;
    s.moveTo = [&](double dx, double dy) {
        if (guard && !guard(dx, dy)) return false;
        px = dx; py = dy; moveTicks = 3; ++moves; return true;
    };
    s.moveDone = [&]() { return moveTicks <= 0; };
    double t = 0;
    s.Start(cfg, t);
    for (int i = 0; i < 200000 && s.Active(); ++i) {
        t += 0.5; if (moveTicks > 0) --moveTicks;
        s.Tick(t);
        while (s.Looking())
            s.OnLook(std::fabs(tx - px) <= FW / 2 && std::fabs(ty - py) <= FH / 2);
    }
    return {s.GetState(), s.Visited(), px, py, moves};
}

int main() {
    std::printf("\n=== Phase 176.5: LOCATE search ===\n");
    LocateSearch::Config cfg;
    cfg.timeLimitSec = 1e9;
    std::printf("  field %.3f x %.3f deg, steps %.2f x %.2f deg\n", FW, FH, cfg.stepXDeg, cfg.stepYDeg);
    CHECK(cfg.stepXDeg < FW && cfg.stepYDeg < FH);   // neighbouring looks overlap

    // The spiral: starts at 0, nearest first, every point unique and inside the box.
    {
        auto pts = LocateSpiral(0.17, 0.10, 1.0);
        CHECK(!pts.empty() && pts[0].dx == 0 && pts[0].dy == 0);
        std::set<std::pair<long, long>> seen; bool inside = true, monotone = true;
        int lastRing = 0;
        for (auto& p : pts) {
            seen.insert({std::lround(p.dx * 1000), std::lround(p.dy * 1000)});
            inside &= std::fabs(p.dx) <= 1.0 + 1e-9 && std::fabs(p.dy) <= 1.0 + 1e-9;
            monotone &= p.ring >= lastRing - 1;   // square rings, never jumping back inward
            lastRing = (std::max)(lastRing, p.ring);
        }
        CHECK(seen.size() == pts.size());
        CHECK(inside);
        CHECK(monotone);
        CHECK((int)pts.size() == 11 * 21);   // 5 steps each side in x, 10 in y
        std::printf("  spiral to 1.0 deg: %zu points\n", pts.size());
        CHECK(LocateSpiral(0, 0.1, 1.0).empty());
    }

    // Found nearby fast, further out later; each a centroid on two looks.
    struct Case { double tx, ty; int maxLooks; };
    for (Case c : {Case{0.05, 0.03, 2}, Case{0.20, 0.10, 30}, Case{0.50, -0.30, 160}, Case{-0.9, 0.9, 500}}) {
        Run r = Simulate(c.tx, c.ty, cfg);
        std::printf("  target %+.2f,%+.2f: %s after %d looks\n", c.tx, c.ty,
                    r.st == LocateSearch::State::Found ? "found" : "NOT found", r.looks);
        CHECK(r.st == LocateSearch::State::Found);
        CHECK(r.looks <= c.maxLooks);
        CHECK(std::fabs(c.tx - r.x) <= FW / 2 && std::fabs(c.ty - r.y) <= FH / 2);
    }

    // Beyond the radius: not found, and back at the start.
    {
        Run r = Simulate(1.3, 0.0, cfg);
        CHECK(r.st == LocateSearch::State::NotFound);
        CHECK(r.x == 0 && r.y == 0);
    }

    // A guard forbids the lower half (altitude floor): those points are
    // skipped, the search still finds a target above.
    {
        int forbidden = 0;
        Run r = Simulate(0.3, 0.3, cfg, [&](double, double dy) {
            if (dy < 0) { ++forbidden; return false; } return true; });
        CHECK(r.st == LocateSearch::State::Found);
        CHECK(forbidden > 0);
    }

    // A single stray frame does not count as a find.
    {
        LocateSearch s; int moves = 0; bool done = true;
        s.moveTo = [&](double, double) { ++moves; done = true; return true; };
        s.moveDone = [&]() { return done; };
        LocateSearch::Config c = cfg; c.maxRadiusDeg = 0.2;
        s.Start(c, 0); s.Tick(0.1); s.Tick(2.0);
        CHECK(s.Looking());
        s.OnLook(true); s.OnLook(false); s.OnLook(false);
        CHECK(s.GetState() == LocateSearch::State::Moving);
    }

    // The time limit returns to the start; Abort stops at once.
    {
        LocateSearch::Config c = cfg; c.timeLimitSec = 20;
        Run r = Simulate(0.9, -0.9, c);
        CHECK(r.st == LocateSearch::State::NotFound);
        CHECK(r.x == 0 && r.y == 0);
        LocateSearch s; s.moveTo = [](double, double) { return true; };
        s.moveDone = [] { return false; };
        s.Start(cfg, 0); s.Abort("STOP");
        CHECK(s.GetState() == LocateSearch::State::Aborted && !s.Active());
    }

    // The gate. 2026-12-06: a sky-map GoTo onto an empty frame left the
    // arrival search running and LOCATE greyed out behind it.
    {
        LocateGate g;
        g.mountConnected = true; g.haveTarget = true;
        std::string why;
        CHECK(g.CanStart(&why));
        g.lockStage = LocateGate::Lock::PlainSearch;
        CHECK(g.CanStart(&why));                                   // the fix
        g.lockStage = LocateGate::Lock::Busy;
        CHECK(!g.CanStart(&why) && why == "PLANET LOCK is on");    // calibrating, centring, locked, full sequence
        g.lockStage = LocateGate::Lock::PlainSearch;
        g.centroidInView = true;
        CHECK(!g.CanStart(&why) && why == "a centroid is already in view");   // the search has something
        g.centroidInView = false; g.runsWaiting = true;
        CHECK(!g.CanStart(&why) && why == "GOTO + RUNS is waiting for its lock");
        g.runsWaiting = false; g.slewing = true;
        CHECK(!g.CanStart(&why) && why == "the mount is slewing");
        g.slewing = false; g.haveTarget = false;
        CHECK(!g.CanStart(&why) && why == "no target: GoTo one first");
        g.haveTarget = true; g.recording = true;
        CHECK(!g.CanStart(&why) && why == "recording");
        g.recording = false; g.autofocusBusy = true;
        CHECK(!g.CanStart(&why) && why == "autofocus is running");
        g.autofocusBusy = false; g.mountConnected = false;
        CHECK(!g.CanStart(&why) && why == "no mount");
        CHECK(!g.CanStart());                                      // why may be null
    }
    // 2026-12-06: a target outside LOCATE's limits is refused at the
    // button, with why, instead of a search that can take no point.
    {
        LocateGate g;
        g.mountConnected = true; g.haveTarget = true;
        std::string why;
        CHECK(g.CanStart(&why));
        g.targetOutside = "at 6 deg, below the horizon limit of 10 deg at azimuth 90";
        CHECK(!g.CanStart(&why));
        CHECK(why.find("outside the limits") != std::string::npos && why.find("at 6 deg") != std::string::npos);
    }

    // 2026-12-06: LOCATE with no horizon set. Every point was refused and
    // the search ended at once: "not found (radius limit); could not
    // return to the start". Mars was at 67 deg.
    {
        namespace sr = raduk::core::skyrun;
        sr::Limits unset;                                   // SkyHorizon not set
        CHECK(!sr::WithinLimits(unset, 67.0, 156.0));       // a sky run still refuses it
        const sr::Limits att = sr::ForAttendedSearch(unset);
        CHECK(sr::WithinLimits(att, 67.0, 156.0));          // LOCATE may go there
        CHECK(sr::WithinLimits(att, 10.5, 90.0));
        CHECK(!sr::WithinLimits(att, 9.0, 90.0));           // the floor holds
        sr::Limits set; std::string w;
        sr::ParseHorizon("0:25,180:25", set.horizon, w);
        CHECK(!sr::WithinLimits(sr::ForAttendedSearch(set), 20.0, 90.0));   // a set horizon is kept as it is

        // The search through the guard: the night's case, then the fix.
        auto run = [](const sr::Limits& lim, std::string& said) {
            LocateSearch s;
            std::string refusal;
            s.moveTo = [&](double, double dy) {
                std::string why;
                if (!sr::WithinLimits(lim, 67.0 + dy, 156.0, &why)) { refusal = why; return false; }
                return true;
            };
            s.moveDone = [] { return true; };
            s.lastRefusal = [&] { return refusal; };
            s.log = [&](const std::string& m) { said += m + "\n"; };
            s.Start(LocateSearch::Config{}, 0.0);
            return s.GetState();
        };
        std::string said;
        CHECK(run(unset, said) == LocateSearch::State::NotFound);
        CHECK(said.find("every point was refused: at ") != std::string::npos && said.find("below the horizon limit of 90 deg") != std::string::npos);
        said.clear();
        CHECK(run(sr::ForAttendedSearch(unset), said) == LocateSearch::State::Moving);   // it searches
        // 208.0: each look point is logged; nothing was refused.
        CHECK(said.find("[LOCATE] look 1 of ") != std::string::npos && said.find("refused") == std::string::npos);
    }

    std::printf("locate_search: %s (%d failures)\n", g_fail ? "FAIL" : "PASS", g_fail);
    return g_fail ? 1 : 0;
}
