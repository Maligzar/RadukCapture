// ============================================================
//  Phase 208.2: a planet found at the edge with no lock calibration,
//  centred by two probe moves (src/core/ProbeCentre.h)
//
//  A simulated sky: the camera turned and maybe mirrored, 0.203 "/px,
//  the full 3840 x 2160 frame; each axis may lose part of a move in slack
//  when it turns round. The planet is lost when it leaves the frame.
//
//    1. The 2026-12-11 find (274, 1986 px on the sensor), the zenith as
//       rig.ini says: two probes and a centring move put it in the middle.
//    2. A mirrored frame turned 30 deg, the zenith hint wrong: the first
//       probe goes the wrong way but stays in the frame, and it is centred.
//    3. Slack (15" lost on every turn round): centred all the same,
//       because only directions come from the probes.
//    4. An axis that does not follow: gives up, PLANET LOCK where it is.
//    5. 20 px from the edge: the probe is the smallest step, the wrong way
//       loses it, and the other way finds it.
//    6. Lost both ways: gives up.
//    7. Every probe stays inside the frame when its sign is right; the
//       middle quarter is not probed; the steps are bounded.
//    8. A sweep of camera angles, mirrored and not: always centred.
//    9. A find cut off by the edge, its centroid pulled in: the first
//       centring misses, and the centring move's own direction centres it.
// ============================================================

#include "core/ProbeCentre.h"

#include <cmath>
#include <cstdio>
#include <string>

using namespace raduk::core;

static int g_fail = 0;
static void Check(bool ok, const std::string& what, const std::string& detail = "") {
    if (ok) printf("  ok    %s\n", what.c_str());
    else { printf("  FAIL  %s %s\n", what.c_str(), detail.c_str()); ++g_fail; }
}

// The sky: where the planet is in the frame for the mount's offset from
// the find, through the camera's turn and mirror, with slack.
struct Sky {
    double plate = 0.203;
    double rotDeg = 0;          // +altitude moves the planet up the frame, turned this far clockwise
    bool mirrored = false;
    double p0x = 0, p0y = 0;    // where it was found, px from the middle
    double slackAs[2] = {0, 0}; // azimuth, altitude: lost on each turn round
    double follow[2] = {1, 1};  // azimuth, altitude: the share of a move the axis makes
    double clipPx = 0;          // a disc this many px across its edge: within it of an edge, cut off

    // The tube's true offset (what the axes really did) and each axis's last direction.
    double trueAz = 0, trueAlt = 0, lastDir[2] = {0, 0}, asked[2] = {0, 0};
    int moves = 0;

    void Axis(int i, double target, double& truePos) {
        const double d = target - asked[i];
        asked[i] = target;
        if (d == 0) return;
        double m = d * follow[i];
        const double dir = d > 0 ? 1 : -1;
        if (lastDir[i] != 0 && dir != lastDir[i]) m -= dir * std::min(std::fabs(m), slackAs[i]);
        lastDir[i] = dir;
        truePos += m;
    }
    void MoveTo(const ProbeCentre::Move& m) {
        ++moves;
        Axis(0, m.azAs, trueAz);
        Axis(1, m.altAs, trueAlt);
    }
    void Where(double& x, double& y) const {
        const double t = rotDeg * 3.14159265358979 / 180.0;
        const double lx = std::sin(t), ly = -std::cos(t);            // +alt: up, turned clockwise
        double ax = -ly, ay = lx;                                    // +az: a quarter turn clockwise of it
        if (mirrored) { ax = -ax; ay = -ay; }
        x = p0x + (trueAlt * lx + trueAz * ax) / plate;
        y = p0y + (trueAlt * ly + trueAz * ay) / plate;
    }
    bool Seen(double x, double y) const { return std::fabs(x) < 1920 && std::fabs(y) < 1080; }
    // Where the finder puts it: a disc cut off by an edge has its centroid
    // pulled in from it, by half of what is cut off.
    void Measured(double x, double y, double& mx, double& my) const {
        auto in = [&](double v, double half) {
            const double d = half - std::fabs(v);
            return d < clipPx ? v - (v > 0 ? 1 : -1) * (clipPx - d) * 0.5 : v;
        };
        mx = in(x, 1920); my = in(y, 1080);
    }
};

// The zenith's angle (clockwise from the top) for a sky turned rotDeg: +alt
// moves the planet up turned rotDeg, so away from a zenith at rotDeg + 180.
static double ZenithFor(double rotDeg) { return std::fmod(rotDeg + 180.0 + 360.0, 360.0); }

struct Result { ProbeCentre::Stage stage; double x, y; int moves; std::string why, log; bool mirrored; };

static Result Run(Sky sky, double zenithDeg, ProbeCentre::Config c = ProbeCentre::Config()) {
    c.zenithAngleDeg = zenithDeg;
    ProbeCentre p(c);
    Result r{};
    double m0x, m0y; sky.Measured(sky.p0x, sky.p0y, m0x, m0y);
    ProbeCentre::Move m = p.Begin((float)m0x, (float)m0y);
    r.log += p.Said() + "\n";
    for (int i = 0; i < 10 && p.Active(); ++i) {
        sky.MoveTo(m);
        double x, y; sky.Where(x, y);
        const bool seen = sky.Seen(x, y);
        double mx, my; sky.Measured(x, y, mx, my);
        m = p.OnSettled(seen, (float)mx, (float)my);
        r.log += p.Said() + "\n";
        if (p.GetStage() == ProbeCentre::Stage::Done) {
            r.x = x; r.y = y;
            if (!seen) r.x = r.y = 1e9;
        }
    }
    r.stage = p.GetStage(); r.moves = sky.moves; r.why = p.Why(); r.mirrored = p.Mirrored();
    return r;
}
static bool Middle(const Result& r, double px = 60) { return std::hypot(r.x, r.y) < px; }
static std::string At(const Result& r) {
    char b[96]; snprintf(b, sizeof b, "(%.0f, %.0f) after %d moves", r.x, r.y, r.moves); return b;
}

int main() {
    printf("1. the 2026-12-11 find\n");
    {
        Sky s; s.p0x = 274 - 1920; s.p0y = 1986 - 1080;   // sensor (274, 1986)
        const Result r = Run(s, ZenithFor(0));
        printf("%s", r.log.c_str());
        Check(r.stage == ProbeCentre::Stage::Done, "done");
        Check(Middle(r), "centred", At(r));
        Check(r.moves == 3, "two probes and the centring move", At(r));
        Check(!r.mirrored, "not mirrored");
    }

    printf("2. mirrored, turned 30 deg, the zenith hint wrong\n");
    {
        Sky s; s.rotDeg = 30; s.mirrored = true; s.p0x = 1700; s.p0y = -900;
        const Result r = Run(s, ZenithFor(30 + 180));   // the hint says the opposite way
        printf("%s", r.log.c_str());
        Check(r.stage == ProbeCentre::Stage::Done && Middle(r), "centred", At(r));
        Check(r.mirrored, "found the frame mirrored");
        Check(r.moves == 3, "the wrong way first still stays in the frame: three moves", At(r));
    }

    printf("3. slack\n");
    {
        Sky s; s.p0x = -1500; s.p0y = 700; s.slackAs[0] = s.slackAs[1] = 15; s.rotDeg = -60;
        const Result r = Run(s, ZenithFor(-60));
        printf("%s", r.log.c_str());
        Check(r.stage == ProbeCentre::Stage::Done && Middle(r, 120), "centred within 25\"", At(r));
        Sky u = s; u.follow[1] = 0.6;   // altitude makes 60 % of each probe
        const Result r2 = Run(u, ZenithFor(-60));
        Check(r2.stage == ProbeCentre::Stage::Done, "an axis making 60 % of a probe still counts", r2.why);
    }

    printf("4. an axis that does not follow\n");
    {
        Sky s; s.p0x = 1400; s.p0y = 600; s.follow[1] = 0.1;
        const Result r = Run(s, ZenithFor(0));
        Check(r.stage == ProbeCentre::Stage::Failed && r.why.find("did not follow") != std::string::npos, "gives up", r.why);
        Check(r.moves == 1, "after the one probe");
    }

    printf("5. 20 px from the edge\n");
    {
        Sky s; s.p0x = 1900; s.p0y = 0; s.rotDeg = 90;   // +alt moves it right: toward the edge
        ProbeCentre::Config c;
        const Result r = Run(s, ZenithFor(-90), c);       // the hint wrong
        printf("%s", r.log.c_str());
        Check(r.stage == ProbeCentre::Stage::Done && Middle(r), "centred", At(r));
        Check(r.log.find("probe lost it") != std::string::npos && r.moves == 4, "the wrong way lost it; the other way found it", At(r));
        ProbeCentre p(c);
        p.Begin(1900, 0);
        Check(std::fabs(p.StepAs() - c.minStepAs) < 1e-9, "the smallest step", std::to_string(p.StepAs()));
    }

    printf("6. lost both ways\n");
    {
        ProbeCentre p;
        p.Begin(1500, 900);
        p.OnSettled(false, 0, 0);
        p.OnSettled(false, 0, 0);
        Check(p.GetStage() == ProbeCentre::Stage::Failed && p.Why().find("both ways") != std::string::npos, "gives up", p.Why());
    }

    printf("7. bounds\n");
    {
        ProbeCentre p;
        Check(!p.OffMiddle(300, 200) && p.OffMiddle(600, 0) && p.OffMiddle(0, 300), "the middle quarter is left alone");
        ProbeCentre::Move m = p.Begin(-1000, 100);
        Check(std::fabs(m.azAs) < 1e-9 && std::fabs(m.altAs) == p.StepAs(), "probe 1 is altitude only");
        Check(p.StepAs() <= 90.0 && p.StepAs() >= 30.0, "the step is bounded", std::to_string(p.StepAs()));
        // The right sign keeps it inside: half the way to the edge, 90" at most.
        Sky s; s.p0x = -1000; s.p0y = 100;
        s.MoveTo(m); double x, y; s.Where(x, y);
        const double movedPx = std::fabs(y - 100), stepPx = p.StepAs() / 0.203;
        Check(s.Seen(x, y) && std::fabs(movedPx - stepPx) < 1 && std::fabs(y) < 1080 - 980 * 0.5, "moved one step, still well inside the frame", std::to_string(y));
    }

    printf("8. every camera angle, mirrored or not\n");
    {
        int bad = 0, n = 0;
        for (int rot = 0; rot < 360; rot += 15)
            for (int mir = 0; mir < 2; ++mir)
                for (int hintOk = 0; hintOk < 2; ++hintOk) {
                    Sky s; s.rotDeg = rot; s.mirrored = mir; s.p0x = 1300; s.p0y = -850; s.slackAs[0] = s.slackAs[1] = 8;
                    const Result r = Run(s, hintOk ? ZenithFor(rot) : ZenithFor(rot + 180));
                    ++n;
                    if (!(r.stage == ProbeCentre::Stage::Done && Middle(r, 100) && r.mirrored == (mir == 1))) {
                        ++bad; printf("    rot %d mir %d hint %d: %s %s\n", rot, mir, hintOk, At(r).c_str(), r.why.c_str());
                    }
                }
        Check(bad == 0, "all " + std::to_string(n) + " centred, mirror read right", std::to_string(bad) + " not");
    }

    printf("9. a find cut off by the edge (the emulator, 2026-12-23: 61 px from it)\n");
    {
        Sky s; s.rotDeg = 40; s.p0x = 1859; s.p0y = 769; s.clipPx = 220;
        const Result r = Run(s, ZenithFor(40));
        Check(r.stage == ProbeCentre::Stage::Done && Middle(r, 100), "centred", At(r) + "\n" + r.log);
        Check(r.log.find("centring again") != std::string::npos && r.moves <= 5, "by centring again", At(r));
        int bad = 0, n = 0;
        for (int rot = 0; rot < 360; rot += 15)
            for (int mir = 0; mir < 2; ++mir) {
                Sky k; k.rotDeg = rot; k.mirrored = mir; k.p0x = 1850; k.p0y = 800; k.clipPx = 220;
                const Result q = Run(k, ZenithFor(rot));
                ++n;
                if (!(q.stage == ProbeCentre::Stage::Done && std::fabs(q.x) <= 192 && std::fabs(q.y) <= 108)) {
                    ++bad; printf("    rot %d mir %d: %s %s\n", rot, mir, At(q).c_str(), q.why.c_str());
                }
            }
        Check(bad == 0, "every angle, cut off at a corner: all " + std::to_string(n) + " centred", std::to_string(bad) + " not");
    }

    printf(g_fail ? "\nFAILED: %d\n" : "\nALL PASS\n", g_fail);
    return g_fail ? 1 : 0;
}
