// Phase 208: tests for core/ChaseSolve.h (CHASE: where the planet went after
// it left the frame), LocateSearch's return to the start between legs, and
// core/PointingOffset.h (the hand control against the sky, from centred
// locks). Every loss is played on a simulated sky: a camera turned -30 deg
// and mirrored, 0.203 "/px, a 3840x2160 sensor, the planet at 51 deg.
#include "core/ChaseSolve.h"
#include "core/PointingOffset.h"

#include <cmath>
#include <cstdio>
#include <functional>
#include <string>

using namespace raduk::core;
static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { std::printf("  FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)

static const double kScale = 0.203, kAlt = 51.0, kRot = -30.0 * 3.14159265358979 / 180.0;
static const float  kSW = 3840, kSH = 2160;

// Sky offset (on-sky arcsec, x azimuth, y altitude) of the planet from the
// tube's pointing -> pixels from the sensor centre. Turned and mirrored.
static void SkyToPx(double sx, double sy, double& px, double& py) {
    px = ( std::cos(kRot) * sx - std::sin(kRot) * sy) / kScale;
    py = (-std::sin(kRot) * sx - std::cos(kRot) * sy) / kScale;
}

// The calibration a lock would have measured on this camera: the image's
// response to +azimuth and +altitude offsets at 10 "/s, px per ms.
static ChaseAxes Axes() {
    ChaseAxes a; a.valid = true; a.offsetAs = 10.0f; a.calAltDeg = (float)kAlt;
    const double c = std::cos(kAlt * 3.14159265358979 / 180.0);
    double px, py;
    SkyToPx(-0.01 * c, 0.0, px, py); a.ex = (float)px; a.ey = (float)py;   // the tube moves +az: the planet moves the other way
    SkyToPx(0.0, -0.01, px, py);     a.nx = (float)px; a.ny = (float)py;
    return a;
}

// A loss to play: the planet's offset from the encoders' pointing, on the
// sky, against time (the slip: the tube is where the encoders say, minus
// this), and whether PLANET LOCK drove then. The planet leaves when it is
// outside the ROI.
struct Scenario {
    const char* name;
    ChaseCause expect;
    float roiW, roiH;
    std::function<void(double t, double& sx, double& sy)> slip;
    std::function<bool(double t)> driven;
    double tEnd = 400.0;
};

struct Played { ChaseLoss loss; bool found = false; int looks = 0; double missAs = 0; double tFound = 0; };

static Played Play(const Scenario& sc, bool withAxes = true, double pressAfter = 5.0) {
    ChaseRecorder rec;
    ChaseFrame fr;
    fr.sensorW = kSW; fr.sensorH = kSH; fr.altDeg = (float)kAlt; fr.plateScale = (float)kScale;
    fr.roiX0 = (kSW - sc.roiW) / 2; fr.roiY0 = (kSH - sc.roiH) / 2;
    fr.roiX1 = fr.roiX0 + sc.roiW; fr.roiY1 = fr.roiY0 + sc.roiH;
    rec.NoteFrame(fr);
    if (withAxes) rec.NoteAxes(Axes());
    double t = 0.0, tLoss = -1.0;
    for (; t < sc.tEnd; t += 0.1) {
        double sx, sy; sc.slip(t, sx, sy);
        double px, py; SkyToPx(sx, sy, px, py);
        const float x = (float)(kSW / 2 + px), y = (float)(kSH / 2 + py);
        ChaseSample s; s.t = t; s.x = x; s.y = y; s.driven = sc.driven(t);
        s.valid = x >= fr.roiX0 && x < fr.roiX1 && y >= fr.roiY0 && y < fr.roiY1;
        rec.Add(s);
        if (rec.Lost(t, &tLoss)) break;
    }
    Played out;
    if (tLoss < 0) { std::printf("  %s: never left the frame\n", sc.name); return out; }
    out.loss = AnalyseLoss(rec.Samples(), rec.Axes(), rec.Frame());
    const double tStart = t + pressAfter;   // someone presses LOCATE a little later

    // The search, at FULL frame, from the prediction made when each move goes.
    ChaseTuning k;
    const ChasePrediction p0 = PredictChase(out.loss, tStart, k);
    const double lastDx = (out.loss.offX - p0.offX) / 3600.0, lastDy = (out.loss.offY - p0.offY) / 3600.0;
    LocateSearch::Config cfg;
    cfg.stepXDeg = 0.8 * kSW * kScale / 3600.0; cfg.stepYDeg = 0.8 * kSH * kScale / 3600.0;
    cfg.maxRadiusDeg = 1.5; cfg.timeLimitSec = 900; cfg.settleSec = 1.0;
    LocateSearch ls;
    double now = tStart, ex = 0, ey = 0; int ticks = 0;
    ls.moveTo = [&](double dx, double dy) {
        const ChasePrediction p = PredictChase(out.loss, now, k);
        ex = p.offX + dx * 3600.0; ey = p.offY + dy * 3600.0;
        ticks = 6; return true;
    };
    ls.moveDone = [&] { return ticks <= 0; };
    ls.StartPoints(cfg, ChasePattern(p0, cfg.stepXDeg, cfg.stepYDeg, cfg.maxRadiusDeg, lastDx, lastDy, 1.5), now);
    for (int i = 0; i < 100000 && ls.Active(); ++i) {
        now += 0.5; if (ticks > 0) --ticks;
        ls.Tick(now);
        while (ls.Looking()) {
            double sx, sy; sc.slip(now, sx, sy);
            double px, py; SkyToPx(sx - ex, sy - ey, px, py);   // the planet against where the encoders now point
            ls.OnLook(std::fabs(px) < kSW / 2 - 20 && std::fabs(py) < kSH / 2 - 20);
        }
    }
    out.found = ls.GetState() == LocateSearch::State::Found;
    out.looks = ls.Visited();
    out.tFound = now - tStart;
    double sx, sy; sc.slip(now, sx, sy);
    out.missAs = std::hypot(sx - ex, sy - ey);
    return out;
}

int main() {
    std::printf("\n=== Phase 208: CHASE, LOCATE's legs, the pointing offset ===\n");

    // The calibration's map gives back the planet's sky offset.
    {
        const ChaseAxes a = Axes();
        double px, py; SkyToPx(120.0, -45.0, px, py);
        double sx = 0, sy = 0;
        CHECK(a.PlanetOffset((float)px, (float)py, (float)kAlt, sx, sy));
        CHECK(std::fabs(sx - 120.0) < 0.5 && std::fabs(sy + 45.0) < 0.5);
        ChaseAxes none;
        CHECK(!none.PlanetOffset(10, 10, 45, sx, sy));
    }

    // Fits: a known track comes back.
    {
        std::vector<double> t, p;
        for (int i = 0; i < 30; ++i) { const double x = -3.0 + 0.1 * i; t.push_back(x); p.push_back(5 + 2 * x + 0.5 * 0.8 * x * x); }
        const ChaseFit f = FitTrack(t, p, true);
        CHECK(f.ok && std::fabs(f.p - 5) < 1e-6 && std::fabs(f.v - 2) < 1e-6 && std::fabs(f.a - 0.8) < 1e-6);
    }

    auto always = [](double) { return true; };
    auto never  = [](double) { return false; };

    const Scenario scen[] = {
        // 2026-12-19 20:32, replayed from the night's shape: locked; the
        // altitude axis runs away along the image diagonal (5 to 280 px/s
        // over 9 s), guiding is abandoned ~920 px off centre, then the hand
        // control's tracking carries it ~6 px/s down-left out of the bottom
        // of the full frame near x 600. The exit is a drift on the hand control.
        {"tonight: runaway, hand-back, drift out of the bottom", ChaseCause::HandDrift, kSW, kSH,
         [](double t, double& sx, double& sy) {
             const double t0 = 10.0, k = std::log(57.0) / 9.0;   // ~1 to 57 "/s in 9 s
             double fall = 0.0;
             if (t > t0) fall = (std::exp(k * (std::min)(t - t0, 9.0)) - 1.0) / k;
             sy = 18.0 - 1.5 * fall; sx = -10.0 - 0.6 * fall;
             if (t > t0 + 9.0) {   // the hand control: down-left ~6 px/s
                 const double d = t - (t0 + 9.0);
                 double px, py; SkyToPx(1.0, 0.0, px, py);
                 // 6 px/s along (-1, +1)/sqrt2 in the image, turned back to the sky
                 const double vx = -4.24, vy = 4.24, c = std::cos(kRot), s = std::sin(kRot);
                 const double dsx = (c * vx - s * vy) * kScale, dsy = (-s * vx - c * vy) * kScale;
                 (void)px; (void)py;
                 sx += dsx * d; sy += dsy * d;
             }
         },
         [](double t) { return t < 19.0; }, 600.0},
        // A runaway that leaves a 640x480 crop while it is still falling.
        {"altitude runaway out of a 640 crop", ChaseCause::AltFall, 640, 480,
         [](double t, double& sx, double& sy) {
             const double t0 = 5.0, k = std::log(57.0) / 9.0;
             double fall = t > t0 ? (std::exp(k * (std::min)(t - t0, 9.0)) - 1.0) / k : 0.0;
             if (t > t0 + 9.0) fall += 57.0 * 3.0 * (1.0 - std::exp(-(t - t0 - 9.0) / 3.0));   // stops falling over ~3 s
             sx = 0.03 * fall; sy = -fall;
         }, always},
        // A clutch that keeps slipping for 15 s after the planet has gone,
        // ~850" past the edge: found along the path, not at the decay's guess.
        {"altitude runaway that keeps going", ChaseCause::AltFall, 640, 480,
         [](double t, double& sx, double& sy) {
             const double t0 = 5.0, k = std::log(57.0) / 9.0;
             double fall = t > t0 ? (std::exp(k * (std::min)(t - t0, 9.0)) - 1.0) / k : 0.0;
             if (t > t0 + 9.0) fall += 57.0 * (std::min)(t - t0 - 9.0, 15.0);
             sx = 0.03 * fall; sy = -fall;
         }, always},
        // Stick-slip: the altitude axis stalls and winds up, then snaps ~300 px.
        {"altitude stick-slip snap out of a 640 crop", ChaseCause::StickSlip, 640, 480,
         [](double t, double& sx, double& sy) {
             sx = 2.0; sy = 0.0;
             if (t > 5.0)  sy = -0.8 * (std::min)(t - 5.0, 20.0);   // wind-up: 16" over 20 s
             if (t > 25.0) sy += 120.0 * (std::min)((t - 25.0) / 0.4, 1.0);   // the snap: 120" (~600 px) in 0.4 s
         }, always},
        // The hand control alone, drifting 1.2 "/s, still drifting while it searches.
        {"steady drift on the hand control", ChaseCause::HandDrift, 640, 480,
         [](double t, double& sx, double& sy) { sx = -0.9 * t; sy = -0.8 * t; }, never, 900.0},
        // PLANET LOCK driving, losing it at 3 "/s.
        {"steady drift while PLANET LOCK drove", ChaseCause::RateError, 640, 480,
         [](double t, double& sx, double& sy) { sx = 3.0 * t; sy = 0.3 * t; }, always},
        // A knock in azimuth: 100" in half a second, and it stays.
        {"a jolt in azimuth", ChaseCause::Gust, 640, 480,
         [](double t, double& sx, double& sy) { sx = t > 8.0 ? 100.0 * (std::min)((t - 8.0) / 0.5, 1.0) : 0.0; sy = 2.0; },
         always},
    };
    auto named = [&](const char* n) -> const Scenario& {
        for (const auto& sc : scen) if (std::string(sc.name) == n) return sc;
        return scen[0];
    };
    const Scenario& drift = named("steady drift on the hand control");
    for (const auto& sc : scen) {
        const Played p = Play(sc);
        std::printf("  %-55s %-38s found %s after %d looks, %.0f s, %.0f\" off\n", sc.name,
                    ChaseCauseName(p.loss.cause), p.found ? "yes" : "NO", p.looks, p.tFound, p.missAs);
        CHECK(p.loss.ok);
        CHECK(p.loss.cause == sc.expect);
        CHECK(p.found);
        CHECK(p.looks <= 12);
    }
    // Tonight's exit edge and image speed are what the night saw.
    {
        const Played p = Play(scen[0]);
        CHECK(p.loss.exitEdge == "bottom");
        std::printf("  tonight: left at (%.0f, %.0f) px\n", p.loss.lastX, p.loss.lastY);
        CHECK(p.loss.lastX > 300 && p.loss.lastX < 1400);
        CHECK(p.loss.pxPerSec > 4.0 && p.loss.pxPerSec < 8.0);
        CHECK(p.loss.drivenShare == 0.0f);
        CHECK(p.loss.nearEdge);
        CHECK(p.loss.Summary().find("bottom") != std::string::npos);
    }
    // Pressed five minutes later, a drift has gone well past the frame it
    // left: the prediction still finds it in a couple of looks, where
    // searching round the last sighting would not.
    {
        const Played p = Play(drift, true, 300.0);
        std::printf("  drift, pressed 300 s later: found %s after %d looks, %.0f\" off\n", p.found ? "yes" : "NO", p.looks, p.missAs);
        CHECK(p.found && p.looks <= 3);
        const ChasePrediction pr = PredictChase(p.loss, p.loss.tLast + 300.0);
        double sx = -0.9 * (p.loss.tLast + 300.0), sy = -0.8 * (p.loss.tLast + 300.0);
        CHECK(std::hypot(pr.offX - sx, pr.offY - sy) < 0.25 * std::hypot(p.loss.offX - sx, p.loss.offY - sy));
    }
    // No calibration: it says so, and searches round where it was seen.
    {
        const Played p = Play(drift, false);
        CHECK(p.loss.ok && !p.loss.axesKnown);
        CHECK(p.loss.Summary().find("no calibration") != std::string::npos);
        const ChasePrediction pr = PredictChase(p.loss, p.loss.tLast + 30.0);
        CHECK(pr.offX == p.loss.offX && pr.offY == p.loss.offY);
    }
    // Gone from the middle of the frame (cloud, dew): not "left the frame".
    {
        std::deque<ChaseSample> d;
        for (int i = 0; i < 50; ++i) d.push_back({i * 0.1, 1920.0f + 0.1f * i, 1080.0f, true, true});
        ChaseFrame f; f.roiX0 = 1600; f.roiX1 = 2240; f.roiY0 = 840; f.roiY1 = 1320;
        const ChaseLoss L = AnalyseLoss(d, Axes(), f);
        CHECK(L.ok && !L.nearEdge && L.edgePx > 200);
    }
    // Too few frames: Unknown, round the last place.
    {
        std::deque<ChaseSample> d;
        d.push_back({1.0, 2000, 1100, true, false});
        d.push_back({1.1, 2001, 1100, true, false});
        const ChaseLoss L = AnalyseLoss(d, Axes(), ChaseFrame{});
        CHECK(L.ok && L.cause == ChaseCause::Unknown);
        std::deque<ChaseSample> none;
        CHECK(!AnalyseLoss(none, Axes(), ChaseFrame{}).ok);
    }

    // The pattern: the prediction first, bounded round the last sighting.
    {
        ChasePrediction p; p.dirX = 0; p.dirY = -1; p.sigAlongAs = 900; p.sigAcrossAs = 60;
        const auto pts = ChasePattern(p, 0.17, 0.1, 1.5, 0.0, 0.3, 0.6);
        CHECK(!pts.empty() && pts[0].dx == 0 && pts[0].dy == 0 && pts[0].ring == 0);
        bool bounded = true, ringsUp = true; int lastRing = 0;
        for (const auto& q : pts) {
            bounded &= std::hypot(q.dx - 0.0, q.dy - 0.3) <= 0.6 + 1e-9;
            ringsUp &= q.ring >= lastRing; lastRing = q.ring;
        }
        CHECK(bounded && ringsUp);
        // Along the path (altitude) before across it.
        CHECK(std::fabs(pts[1].dx) < 1e-9);
    }

    // LocateSearch goes back to the start after every look (the default), or between rings, and looks there.
    CHECK(LocateSearch::Config{}.returnHome == LocateSearch::Config::Home::Point);
    {
        auto run = [](LocateSearch::Config::Home h, double tx, double ty, int& homes, int& looks,
                      int& moves, double& lastX, double& lastY) {
            LocateSearch s; LocateSearch::Config c; c.returnHome = h; c.timeLimitSec = 1e9;
            double px = 0, py = 0; int tk = 0; moves = 0;
            s.moveTo = [&](double dx, double dy) { px = dx; py = dy; tk = 2; ++moves; return true; };
            s.moveDone = [&] { return tk <= 0; };
            double t = 0; s.Start(c, t);
            for (int i = 0; i < 100000 && s.Active(); ++i) {
                t += 0.5; if (tk > 0) --tk; s.Tick(t);
                while (s.Looking()) s.OnLook(std::fabs(tx - px) <= 0.1 && std::fabs(ty - py) <= 0.06);
            }
            homes = s.HomeLooks(); looks = s.Visited(); lastX = px; lastY = py;
            return s.GetState();
        };
        int h = 0, l = 0, m = 0; double x = 0, y = 0;
        CHECK(run(LocateSearch::Config::Home::Ring, 0.5, -0.3, h, l, m, x, y) == LocateSearch::State::Found);
        CHECK(h >= 2);                              // back at the start before rings 2 and 3 at least
        const int ringHomes = h;
        CHECK(run(LocateSearch::Config::Home::Point, 0.5, -0.3, h, l, m, x, y) == LocateSearch::State::Found);
        CHECK(h > ringHomes);                       // after every point
        CHECK(run(LocateSearch::Config::Home::Off, 0.5, -0.3, h, l, m, x, y) == LocateSearch::State::Found);
        CHECK(h == 0);
        // Not found: it ends back at the start.
        CHECK(run(LocateSearch::Config::Home::Ring, 5.0, 5.0, h, l, m, x, y) == LocateSearch::State::NotFound);
        CHECK(x == 0 && y == 0);
        // A planet that drifts back to the start is found on a look there.
        LocateSearch s; LocateSearch::Config c; c.timeLimitSec = 1e9;
        double px = 0, py = 0; int tk = 0;
        s.moveTo = [&](double dx, double dy) { px = dx; py = dy; tk = 2; return true; };
        s.moveDone = [&] { return tk <= 0; };
        double t = 0; s.Start(c, t);
        for (int i = 0; i < 100000 && s.Active(); ++i) {
            t += 0.5; if (tk > 0) --tk; s.Tick(t);
            const bool back = t > 40.0;   // it comes back into the start's field after 40 s
            while (s.Looking()) s.OnLook(back && px == 0 && py == 0);
        }
        CHECK(s.GetState() == LocateSearch::State::Found && s.Cur().dx == 0 && s.Cur().dy == 0);
    }
    // 2026-12-20 03:54-03:59, Jupiter: the planet crossed the frame while
    // LOCATE slewed between looks, and it was never looked for there. Every
    // frame is watched on the way now: a crossing ends the move, the search
    // goes back to where the encoders pointed then, and finds it there.
    {
        auto run = [](bool watch, int& looks, int& backs, double& fx, double& fy) {
            LocateSearch s; LocateSearch::Config c; c.timeLimitSec = 1e9;   // back to the start after every look
            const double tx = 0.62, ty = 0.30;     // out along azimuth and up: in no early look's field
            double fromX = 0, fromY = 0, toX = 0, toY = 0, px = 0, py = 0; int tk = 0; const int kTicks = 8;
            s.moveTo = [&](double dx, double dy) { fromX = px; fromY = py; toX = dx; toY = dy; tk = kTicks; return true; };
            s.moveDone = [&] { return tk <= 0; };
            s.cancelMove = [&] { tk = 0; };
            auto inView = [&](double x, double y) { return std::fabs(tx - x) <= 0.1 && std::fabs(ty - y) <= 0.06; };
            if (watch) s.seenWhileMoving = [&](LocatePoint& p) { p.dx = px; p.dy = py; p.ring = -1; return true; };
            double t = 0; s.Start(c, t);
            for (int i = 0; i < 200000 && s.Active(); ++i) {
                t += 0.5;
                if (tk > 0) {   // the mount on its way: the frame shows what passes under it
                    --tk;
                    // A hand-control GoTo overshoots and comes back to its
                    // target from one side (the owner: "slewing FAR outside"),
                    // so its path sweeps sky no look point covers yet.
                    const double f = 1.0 - (double)tk / kTicks;
                    const double ox = toX + 0.45, oy = toY + 0.25;
                    if (f <= 0.5) { px = fromX + (ox - fromX) * f * 2; py = fromY + (oy - fromY) * f * 2; }
                    else          { px = ox + (toX - ox) * (f - 0.5) * 2; py = oy + (toY - oy) * (f - 0.5) * 2; }
                    if (watch) s.OnMovingFrame(inView(px, py));
                }
                s.Tick(t);
                while (s.Looking()) s.OnLook(inView(px, py));
            }
            looks = s.Visited(); backs = s.Backtracks(); fx = s.Cur().dx; fy = s.Cur().dy;
            return s.GetState();
        };
        int la = 0, ba = 0, lb = 0, bb = 0; double fx = 0, fy = 0;
        // A pattern that steps past the planet on its way out: watched, it is
        // caught on a move and found at once, far sooner than by its own look.
        CHECK(run(false, la, ba, fx, fy) == LocateSearch::State::Found);
        CHECK(run(true, lb, bb, fx, fy) == LocateSearch::State::Found);
        std::printf("  a crossing mid-move: found after %d looks watching the moves, %d without (%d back-tracks)\n", lb, la, bb);
        CHECK(bb >= 1 && lb < la);
        CHECK(std::fabs(fx - 0.62) <= 0.1 && std::fabs(fy - 0.30) <= 0.06);
        // A hot pixel that shows everywhere: at most three trips back, then the pattern.
        LocateSearch s; LocateSearch::Config c; c.timeLimitSec = 1e9; c.returnHome = LocateSearch::Config::Home::Off;
        int tk = 0;
        s.moveTo = [&](double, double) { tk = 2; return true; };
        s.moveDone = [&] { return tk <= 0; };
        s.seenWhileMoving = [&](LocatePoint& p) { p.dx = 0.3; p.dy = 0.3; return true; };
        double t = 0; s.Start(c, t);
        for (int i = 0; i < 400 && s.Active(); ++i) {
            t += 0.5; if (tk > 0) { --tk; s.OnMovingFrame(true); }
            s.Tick(t); while (s.Looking()) s.OnLook(false);
        }
        CHECK(s.Backtracks() == LocateSearch::kMaxBacktracks);
    }

    // 2026-12-21 20:04, Saturn: look 2 was a 0.10 deg move, and a frame on
    // the way showed the planet while the hand control read 4.8 deg away
    // (-2.15, -4.27). The search went there and found nothing; the planet
    // was by the start. A reading that far off the move is not believed
    // now: the search looks along the move instead, and finds it.
    {
        LocateSearch s; LocateSearch::Config c; c.timeLimitSec = 1e9;
        std::vector<std::string> said;
        s.log = [&](const std::string& m) { said.push_back(m); };
        double px = 0, py = 0; int tk = 0; int moves = 0;
        s.moveTo = [&](double dx, double dy) { px = dx; py = dy; tk = 3; ++moves; return true; };
        s.moveDone = [&] { return tk <= 0; };
        s.cancelMove = [&] { tk = 0; };
        s.seenWhileMoving = [&](LocatePoint& p) { p.dx = -2.24; p.dy = -4.28; p.ring = -1; return true; };
        bool crossed = false;
        double t = 0; s.Start(c, t);
        for (int i = 0; i < 4000 && s.Active(); ++i) {
            t += 0.5;
            if (tk > 0) {
                --tk;
                // The planet is one step out (by the start, not where the reading says); it shows once on that move.
                if (!crossed && moves == 2) { crossed = true; s.OnMovingFrame(true); }
            }
            s.Tick(t);
            while (s.Looking()) s.OnLook(std::fabs(px - c.stepXDeg) < 0.05 && std::fabs(py) < 0.05);
        }
        bool notBelieved = false, wentFar = false;
        for (const auto& m : said) {
            if (m.find("not believed") != std::string::npos) notBelieved = true;
            if (m.find("-2.24") != std::string::npos && m.find("look ") == 9) wentFar = true;
        }
        CHECK(notBelieved);
        CHECK(!wentFar);
        CHECK(s.GetState() == LocateSearch::State::Found && std::fabs(s.Cur().dx - c.stepXDeg) < 0.05 && std::fabs(s.Cur().dy) < 0.05);
    }
    // Stop goes back to the start; Abort stays where it is.
    {
        LocateSearch s; LocateSearch::Config c;
        double px = 9, py = 9; int tk = 0;
        s.moveTo = [&](double dx, double dy) { px = dx; py = dy; tk = 2; return true; };
        s.moveDone = [&] { return tk <= 0; };
        std::string said; s.log = [&](const std::string& m) { said += m + "\n"; };
        double t = 0; s.Start(c, t);
        for (int i = 0; i < 40; ++i) { t += 0.5; if (tk > 0) --tk; s.Tick(t); while (s.Looking()) s.OnLook(false); }
        CHECK(s.Active());
        s.Stop("LOCATE pressed again");
        for (int i = 0; i < 10 && s.Active(); ++i) { t += 0.5; if (tk > 0) --tk; s.Tick(t); }
        CHECK(s.GetState() == LocateSearch::State::Aborted && px == 0 && py == 0);
        CHECK(said.find("back at the starting point") != std::string::npos);
        LocateSearch a; a.moveTo = s.moveTo; a.moveDone = s.moveDone; a.Start(c, 0);
        a.Abort("emergency stop");
        CHECK(a.GetState() == LocateSearch::State::Aborted);
    }

    // A loss is a loss only once the frames have gone on without it.
    {
        ChaseRecorder r;
        for (int i = 0; i < 30; ++i) r.Add({i * 0.1, 1900.0f + i, 1080, true, true});
        double tl = 0;
        CHECK(!r.Lost(3.0, &tl));
        for (int i = 30; i < 60; ++i) r.Add({i * 0.1, 0, 0, false, false});
        CHECK(r.Lost(6.0, &tl) && std::fabs(tl - 2.9) < 1e-9);
        r.NoteMount(2.0, 1.5, -10.0); r.NoteMount(4.0, 1.6, -10.1);
        double ra = 0, dec = 0;
        CHECK(r.MountNear(2.9, 2.0, ra, dec) && ra == 1.5);
        CHECK(!r.MountNear(20.0, 2.0, ra, dec));
        CHECK(ChaseFresh(true, 60.0) && !ChaseFresh(true, 1000.0) && !ChaseFresh(false, 1.0));
        r.Clear();
        CHECK(!r.Lost(7.0));
    }

    // The pointing offset: tonight's slips step it ~0.09 deg each.
    {
        PointingOffsetKeeper k;
        auto at = [](double t, double dAlt, double alt, const char* tg) {
            PointingOffsetSample s; s.t = t; s.dAltDeg = dAlt; s.dAzDeg = 0.04; s.altDeg = alt; s.azDeg = 216.0; s.target = tg; return s;
        };
        double step = 0;
        CHECK(k.Add(at(0, 0.02, 52, "Saturn")) == PointingOffsetKeeper::Note::First);
        CHECK(k.Add(at(30, 0.025, 52, "Saturn"), &step) == PointingOffsetKeeper::Note::Same);
        CHECK(k.Add(at(400, 0.115, 51.5, "Saturn"), &step) == PointingOffsetKeeper::Note::Stepped);
        CHECK(std::fabs(step - 0.09) < 0.001);
        CHECK(k.Steps() == 1);
        // Another target far away is not compared.
        CHECK(k.Add(at(500, 0.5, 30, "Uranus")) == PointingOffsetKeeper::Note::First);
        // Too big: the wrong target.
        CHECK(k.Add(at(600, 7.0, 30, "Uranus")) == PointingOffsetKeeper::Note::Refused);
        // Aim: the hand control's alt/az for the sky's.
        double a = 0, z = 0;
        CHECK(k.Aim(700, 1800, 40.0, 359.98, a, z));
        CHECK(std::fabs(a - 40.5) < 1e-9 && std::fabs(z - 0.02) < 1e-9);   // azimuth wraps
        CHECK(!k.Aim(700 + 2000, 1800, 40, 100, a, z));                    // too old
        k.Reset();
        CHECK(!k.Have() && !k.Aim(700, 1800, 40, 100, a, z));
        // 2026-12-19 evening: the azimuth crept ~-0.015 deg a minute with no
        // slip. An hour of it, measured every 30 s, is never a step; a lock
        // taken again 40 minutes later is not a slip either; aiming carries
        // it forward; a 0.09 deg altitude step on top of it still is a step.
        {
            PointingOffsetKeeper c;
            auto sat = [](double t, double dAlt, double dAz) {
                PointingOffsetSample s; s.t = t; s.dAltDeg = dAlt; s.dAzDeg = dAz; s.altDeg = 45; s.azDeg = 200; s.target = "Saturn"; return s;
            };
            int stepped = 0;
            for (int i = 0; i <= 40; ++i) {   // 20 minutes
                const double t = i * 30.0;
                if (c.Add(sat(t, 0.01, -0.015 * t / 60.0)) == PointingOffsetKeeper::Note::Stepped) ++stepped;
            }
            CHECK(stepped == 0);
            double rA = 0, rZ = 0;
            CHECK(c.Rate(rA, rZ) && std::fabs(rZ + 0.015) < 1e-6 && std::fabs(rA) < 1e-6);
            // 40 minutes later, the creep has gone on: not a slip.
            double step = 0;
            const double t2 = 1200.0 + 2400.0;
            CHECK(c.Add(sat(t2, 0.01, -0.015 * t2 / 60.0), &step) == PointingOffsetKeeper::Note::Same);
            CHECK(step < 0.01);
            // Aim 30 minutes after that carries it forward.
            double ha = 0, hz = 0;
            CHECK(c.Aim(t2 + 1800.0, 3600.0, 40.0, 100.0, ha, hz));
            CHECK(std::fabs(hz - (100.0 - 0.015 * (t2 + 1800.0) / 60.0)) < 0.01);
            // A slip on top of the creep.
            const double t3 = t2 + 30.0;
            CHECK(c.Add(sat(t3, 0.10, -0.015 * t3 / 60.0), &step) == PointingOffsetKeeper::Note::Stepped);
            CHECK(std::fabs(step - 0.09) < 0.005);
        }
        PointingOffsetKeeper big;
        big.Add(at(0, 3.0, 40, "Mars"));
        CHECK(!big.Aim(10, 1800, 40, 100, a, z));                           // over 2 deg: not aimed by
    }

    std::printf("chase: %s (%d failures)\n", g_fail ? "FAIL" : "PASS", g_fail);
    return g_fail ? 1 : 0;
}
