// ============================================================
//  Following a target by moving the ROI
//
//  Phase 107. The simulation below is a sensor with a window on it,
//  a target that drifts, and a window that takes a few frames to
//  apply a move, as a camera does. What needs the real camera is
//  whether ASISetStartPos applies during capture at all, and how
//  long it takes. The follower logs that, and gives up if it never
//  happens, and both of those are gated here.
// ============================================================

#include "core/RoiFollower.h"

#include <chrono>
#include <cstdio>
#include <string>
#include <vector>

using namespace raduk::core;

static int g_fail = 0;
static void Check(bool ok, const char* what) {
    printf("  %s  %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) ++g_fail;
}

static std::vector<uint8_t> Disc(int w, int h, float cx, float cy, float r,
                                 int bits, int level) {
    std::vector<uint8_t> f((size_t)w * h * (bits / 8), 0);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            if (std::hypot(x - cx, y - cy) > r) continue;
            if (bits == 16) f[((size_t)y * w + x) * 2 + 1] = (uint8_t)level;
            else            f[(size_t)y * w + x] = (uint8_t)level;
        }
    return f;
}

// A window on a sensor. Moves apply `latency` frames after they are made.
struct Sim {
    int  w = 640, h = 480, sensorW = 3840, sensorH = 2160;
    int  latency = 2;
    bool applies = true;
    double tx = 1920, ty = 1080;       // target on the sensor
    int  shownX = 1600, shownY = 840;  // the window frames actually come from
    int  pendX = 0, pendY = 0, pendIn = -1;

    void Command(int x, int y) { pendX = x; pendY = y; pendIn = latency; }
    void Step(double dx, double dy) {
        tx += dx; ty += dy;
        if (pendIn >= 0 && pendIn-- == 0 && applies) {
            shownX = pendX; shownY = pendY;
        }
    }
    float Cx() const { return (float)(tx - shownX); }
    float Cy() const { return (float)(ty - shownY); }
    bool  InFrame() const { return Cx() >= 0 && Cx() < w && Cy() >= 0 && Cy() < h; }
};

int main() {
    printf("ROI following\n");

    // ── The centroid ───────────────────────────────────────────
    for (int bits : { 8, 16 }) {
        const auto f = Disc(640, 480, 200.0f, 300.0f, 40.0f, bits, 200);
        float x = 0, y = 0;
        const bool ok = FastCentroid(f.data(), 640, 480, bits, 4, x, y);
        Check(ok && fabs(x - 200) < 2.0f && fabs(y - 300) < 2.0f,
              bits == 8 ? "finds a disc, RAW8" : "finds a disc, RAW16");
    }
    {
        std::vector<uint8_t> dark(640 * 480, 10);
        float x, y;
        Check(!FastCentroid(dark.data(), 640, 480, 8, 4, x, y),
              "dark noise is not a target");
        auto f = Disc(640, 480, 320.0f, 240.0f, 30.0f, 8, 220);
        for (auto& v : f) if (v == 0) v = 8;
        Check(FastCentroid(f.data(), 640, 480, 8, 4, x, y) &&
              fabs(x - 320) < 2.0f, "a background does not drag it");
        Check(!FastCentroid(nullptr, 640, 480, 8, 4, x, y), "no frame, no answer");
    }
    {
        const auto f = Disc(640, 480, 320.0f, 240.0f, 60.0f, 8, 200);
        float x, y;
        const auto a = std::chrono::steady_clock::now();
        volatile float keep = 0; for (int i = 0; i < 200; ++i) { FastCentroid(f.data(), 640, 480, 8, 4, x, y); keep = x; } (void)keep;
        const double us = std::chrono::duration<double, std::micro>(
            std::chrono::steady_clock::now() - a).count() / 200.0;
        printf("        %.1f us per 640x480 frame\n", us);
        Check(us < 800.0, "cheap enough for the capture thread at 500 fps");
    }

    // ── Holding a drifting target ──────────────────────────────
    {
        Sim s;
        RoiFollower f;
        f.Arm(s.shownX, s.shownY, s.w, s.h, s.sensorW, s.sensorH);
        Check(f.Armed(), "arms on a crop");
        bool held = true;
        double worst = 0;
        for (int i = 0; i < 1500; ++i) {
            s.Step(0.9, -0.5);
            held = held && s.InFrame();
            worst = (std::max)(worst, (double)std::hypot(s.Cx() - 320.0f, s.Cy() - 240.0f));
            const auto m = f.Update(s.Cx(), s.Cy(), true);
            if (m.move) s.Command(m.x, m.y);
        }
        printf("        worst %.0f px off centre, %d moves, %d landed, up to %d frames\n",
               worst, f.Moves(), f.Landed(), f.MaxLandingFrames());
        Check(held, "a target drifting 1350 px never leaves a 640 px window");
        Check(f.Moves() > 10 && f.Landed() >= f.Moves() - 1, "every move lands");
        Check(f.MaxLandingFrames() >= s.latency &&
              f.MaxLandingFrames() <= s.latency + 2,
              "and the camera's latency is measured");
        Check(f.OffsetX() == f.OriginX() - 1600, "the offset is from home");
        Check(f.OriginX() % 8 == 0 && f.OriginY() % 2 == 0,
              "the origin stays on the camera's alignment");
    }
    {
        // Without waiting to land, stale frames would command the same
        // error again and the window would overshoot.
        Sim s;
        s.latency = 5;
        s.tx += 100;
        RoiFollower f;
        f.Arm(s.shownX, s.shownY, s.w, s.h, s.sensorW, s.sensorH);
        int commands = 0;
        for (int i = 0; i < 12; ++i) {
            s.Step(0, 0);
            const auto m = f.Update(s.Cx(), s.Cy(), true);
            if (m.move) { s.Command(m.x, m.y); ++commands; }
        }
        Check(commands == 1, "stale frames after a move do not move it again");
        Check(fabs(s.Cx() - 320.0f) <= 4.0f, "and one move is enough");
    }

    // ── The mount's view ───────────────────────────────────────
    {
        // The tracker sees frame position + offset. That has to equal the
        // target's true distance from home, or the mount stops offloading.
        Sim s;
        RoiFollower f;
        f.Arm(s.shownX, s.shownY, s.w, s.h, s.sensorW, s.sensorH);
        for (int i = 0; i < 400; ++i) {
            s.Step(1.0, 0.0);
            const auto m = f.Update(s.Cx(), s.Cy(), true);
            if (m.move) s.Command(m.x, m.y);
        }
        for (int i = 0; i < 10; ++i) { s.Step(0, 0); f.Update(s.Cx(), s.Cy(), true); }
        const double seen = s.Cx() + f.OffsetX() - 320.0;
        Check(f.OffsetX() > 300 && fabs(seen - 400.0) < 1.0,
              "frame position plus offset is the true error on the sensor");
    }

    // ── Refusing to do the wrong thing ─────────────────────────
    {
        RoiFollower f;
        f.Arm(0, 0, 3840, 2160, 3840, 2160);
        Check(!f.Armed(), "a full-sensor frame has nowhere to go");
        f.Arm(1600, 840, 640, 480, 3840, 2160);
        Check(!f.Update(330, 240, true).move, "inside the deadband, no move");
        Check(!f.Update(600, 240, false).move, "a lost target holds position");
    }
    {
        RoiFollower f;
        f.Arm(3200, 1680, 640, 480, 3840, 2160);    // already in the corner
        f.Update(320, 240, true);
        Check(!f.Update(420, 340, true).move, "at the sensor's edge it stops");
        Check(f.OriginX() == 3200 && f.OriginY() == 1680, "and stays on the sensor");
    }
    {
        RoiFollower f;
        f.Arm(1000, 800, 640, 480, 3840, 2160);
        f.Update(320, 240, true);
        Check(!f.Update(20, 20, true).move, "one wild frame does not move it");
        Check(!f.Update(320, 240, true).move, "and it settles when the frame was wrong");
        Check(!f.Update(20, 20, true).move && !f.Update(22, 21, true).move,
              "two in agreement still wait");
        Check(f.Update(21, 20, true).move, "three in agreement mean it is really there");
    }
    {
        // A camera that ignores moves mid-capture.
        Sim s;
        s.applies = false;
        s.tx += 100;
        RoiFollower f;
        f.Arm(s.shownX, s.shownY, s.w, s.h, s.sensorW, s.sensorH);
        int commands = 0;
        for (int i = 0; i < 400 && f.Armed(); ++i) {
            s.Step(0, 0);
            const auto m = f.Update(s.Cx(), s.Cy(), true);
            if (m.move) { s.Command(m.x, m.y); ++commands; }
        }
        Check(!f.Armed() && f.GaveUp(), "a camera that ignores moves stops it");
        Check(commands == RoiFollower::kMaxUnconfirmed, "after three tries");
        Check(f.OffsetX() == 0, "and it does not claim an offset it never got");
    }

    // ── The link ───────────────────────────────────────────────
    {
        RoiFollowLink link;
        int called = 0, sx = 0;
        link.SetMover([&](int x, int) { ++called; sx = x; return true; });
        const auto fr = Disc(640, 480, 500.0f, 240.0f, 30.0f, 8, 200);
        link.OnFrame(fr.data(), 640, 480, 8);
        Check(called == 0, "disarmed, it does nothing");
        link.Arm(1600, 840, 640, 480, 3840, 2160);
        link.OnFrame(fr.data(), 640, 480, 8);
        Check(called == 1 && sx > 1600, "armed, the frame moves the window");
        Check(link.OriginX() == sx && link.OffsetX() == sx - 1600,
              "and the render loop can read where it went");
        link.Disarm();
        Check(!link.Armed(), "it disarms");
        link.Reset();
        Check(!link.GaveUp() && link.OffsetX() == 0, "and a reset forgets the run");

        RoiFollowLink refused;
        refused.SetMover([](int, int) { return false; });
        refused.Arm(1600, 840, 640, 480, 3840, 2160);
        refused.OnFrame(fr.data(), 640, 480, 8);
        Check(refused.OffsetX() == 0, "a move the SDK refuses is not counted");
    }

    // ── A drawn box (2026-12-12) ───────────────────────────────
    {
        // Two discs: the box decides which one, and its centre is the
        // disc's, not the box's.
        auto f = Disc(640, 480, 150.0f, 120.0f, 20.0f, 8, 240);
        const auto g = Disc(640, 480, 470.0f, 330.0f, 25.0f, 8, 180);
        for (size_t i = 0; i < f.size(); ++i) f[i] = (std::max)(f[i], g[i]);
        float x = 0, y = 0;
        Check(FastCentroidIn(f.data(), 640, 480, 8, 2, 380, 250, 200, 160, x, y) &&
              fabs(x - 470) < 2.0f && fabs(y - 330) < 2.0f,
              "a box finds the disc inside it, not the brightest in the frame");
        Check(FastCentroidIn(f.data(), 640, 480, 8, 2, 100, 60, 160, 160, x, y) &&
              fabs(x - 150) < 2.0f && fabs(y - 120) < 2.0f,
              "and the other box the other disc");
        Check(FastCentroidIn(f.data(), 640, 480, 8, 2, 380, 250, 400, 400, x, y) &&
              fabs(x - 470) < 2.0f, "a box past the frame's edge is clipped");
        Check(!FastCentroidIn(f.data(), 640, 480, 8, 2, 250, 0, 120, 100, x, y),
              "an empty box gives no centre, so the box's own centre is used");
        Check(!FastCentroidIn(f.data(), 640, 480, 8, 2, 700, 500, 50, 50, x, y),
              "a box off the frame gives none");
        const auto d16 = Disc(640, 480, 300.0f, 200.0f, 30.0f, 16, 200);
        Check(FastCentroidIn(d16.data(), 640, 480, 16, 2, 251, 151, 100, 100, x, y) &&
              fabs(x - 300) < 2.0f && fabs(y - 200) < 2.0f,
              "RAW16, from an odd corner");
    }

    // ── Following with nobody re-centring ──────────────────────
    {
        // PLANET LOCK off: nothing walks the window home. A mount that
        // cannot keep up near the zenith, as a steady drift, is held by
        // the window alone until the sensor runs out.
        Sim s;
        RoiFollower f;
        f.Arm(s.shownX, s.shownY, s.w, s.h, s.sensorW, s.sensorH);
        bool held = true, warned = false, warnedEarly = false;
        for (int i = 0; i < 1500; ++i) {
            s.Step(-1.0, 0.2);
            held = held && s.InFrame();
            const auto m = f.Update(s.Cx(), s.Cy(), true);
            if (m.move) s.Command(m.x, m.y);
            if ((f.EdgeMask() & kEdgeLeft) && !warned) {
                warned = true;
                warnedEarly = f.OriginX() >= 64;   // travel still left
            }
        }
        Check(held, "a target drifting 1500 px left is held with no mount help");
        Check(warned && warnedEarly, "the left edge is warned of with room still left");
        Check(!(f.EdgeMask() & (kEdgeRight | kEdgeTop)),
              "and no edge it is not heading for");
    }
    {
        // Past the sensor: the window is pinned and the target walks out.
        Sim s;
        s.shownX = 160;
        RoiFollower f;
        f.Arm(s.shownX, s.shownY, s.w, s.h, s.sensorW, s.sensorH);
        s.tx = s.shownX + 320; s.ty = s.shownY + 240;
        for (int i = 0; i < 400; ++i) {
            s.Step(-1.0, 0.0);
            const auto m = f.Update(s.Cx(), s.Cy(), true);
            if (m.move) s.Command(m.x, m.y);
        }
        Check(f.OriginX() == 0, "the window stops at the sensor's edge");
        Check((f.EdgeMask() & kEdgeLeft) != 0, "and says it is pinned there");
    }
    {
        // A full-width crop cannot move across at all.
        RoiFollower f;
        f.Arm(0, 800, 3840, 480, 3840, 2160);
        Check(f.Armed(), "a full-width strip still follows up and down");
        f.Update(1920, 240, true);
        f.Update(1600, 240, true);
        Check((f.EdgeMask() & kEdgeLeft) != 0, "and says a sideways drift needs the mount");
        f.Update(1920, 240, true);
        Check(f.EdgeMask() == 0, "which clears when the target comes back");
        f.Disarm();
        Check(f.EdgeMask() == 0, "disarmed, no edge");
    }
    {
        RoiEdgeWatch w;
        Check(w.Step(kEdgeLeft, 0.0) == kEdgeLeft, "an edge is said the first time");
        Check(w.Step(kEdgeLeft, 1.0) == 0, "not again a second later");
        Check(w.Step(kEdgeLeft | kEdgeTop, 2.0) == kEdgeTop, "a new edge is said at once");
        Check(w.Step(kEdgeLeft, 61.0) == kEdgeLeft, "and an old one after a minute");
        Check(std::string(RoiEdgeWatch::Words(kEdgeTop | kEdgeLeft)) == "top-left",
              "in words");
    }
    {
        // Disarmed, the link adds no offset: the render loop has taken
        // the window's position as the origin, and a stale offset sent
        // PLANET LOCK the wrong error.
        RoiFollowLink link;
        link.SetMover([](int, int) { return true; });
        const auto fr = Disc(640, 480, 500.0f, 240.0f, 30.0f, 8, 200);
        link.Arm(1600, 840, 640, 480, 3840, 2160);
        link.OnFrame(fr.data(), 640, 480, 8);
        const int moved = link.OriginX();
        Check(link.OffsetX() != 0, "armed, the offset is the move");
        link.Disarm();
        Check(link.OffsetX() == 0 && link.OffsetY() == 0, "disarmed, no offset");
        Check(link.OriginX() == moved, "but the window is still where it went");
        Check(link.EdgeMask() == 0, "and no edge is claimed");
    }

    {
        // The warm handoff (2026-12-12): who centres the planet. The
        // weight is what PLANET LOCK multiplies the window's offset by.
        using H = FollowHandoff;
        H::In in; in.armed = true; in.locked = true; in.frameW = 640; in.altDeg = 50.0;

        H c;   // Center, the default: the mount always has it
        for (int i = 0; i <= 600; ++i) { in.nowSec = i; in.offsetPx = 300.f; c.Step(in); }
        Check(c.Weight() == 1.0f && !c.WindowHolds(), "center never hands over");

        H w; w.SetMode(FollowHandoffMode::Window);
        in.offsetPx = 0.f; in.nowSec = 0.0;
        Check(w.Step(in) == H::kToWindow, "window-only hands to the window");
        float prev = 1.0f, biggest = 0.f;
        for (int i = 1; i <= 40; ++i) {   // 4 s at 10 Hz
            in.nowSec = i * 0.1; w.Step(in);
            biggest = (std::max)(biggest, prev - w.Weight()); prev = w.Weight();
        }
        Check(w.Weight() > 0.5f && w.Weight() < 0.7f, "warmly: 4 s in, still part way");
        Check(biggest <= 0.011f, "no step bigger than a tenth of a second's share");
        for (int i = 41; i <= 120; ++i) { in.nowSec = i * 0.1; w.Step(in); }
        Check(w.Weight() == 0.0f, "after the ramp the mount gets no corrections");
        in.edgeMask = kEdgeLeft; in.nowSec = 13.0; w.Step(in);
        Check(w.WindowHolds(), "window-only keeps the window even at an edge");
        in.edgeMask = 0;

        // Auto, high in the sky.
        H a; a.SetMode(FollowHandoffMode::Auto);
        in.altDeg = 50.0; in.offsetPx = 0.f;
        for (int i = 0; i <= 100; ++i) { in.nowSec = i; a.Step(in); }
        Check(!a.WindowHolds() && a.Weight() == 1.0f, "auto starts with the mount, the centre");
        in.altDeg = 65.0; in.nowSec = 101.0;
        Check(a.Step(in) == H::kNone, "65 degrees, where the owner's mount tracked perfectly, stays with the mount");
        in.altDeg = 76.0; in.nowSec = 102.0;
        Check(a.Step(in) == H::kToWindow && a.LastWhy() == H::kWhyHigh, "above 75: the window takes it");
        for (int i = 103; i <= 120; ++i) { in.nowSec = i; a.Step(in); }
        Check(a.Weight() == 0.0f, "and the mount eases off");
        in.altDeg = 72.0; in.nowSec = 121.0; a.Step(in);
        Check(a.WindowHolds(), "a little lower is not enough to hand back");
        in.edgeMask = kEdgeRight; in.nowSec = 122.0;
        Check(a.Step(in) == H::kToMount && a.LastWhy() == H::kWhyEdge, "an edge hands back to the mount");
        in.edgeMask = 0; in.altDeg = 78.0;
        for (int i = 123; i <= 200; ++i) { in.nowSec = i; a.Step(in); }
        Check(!a.WindowHolds(), "and the mount keeps it for a while, high or not");
        for (int i = 201; i <= 260; ++i) { in.nowSec = i; a.Step(in); }
        Check(a.WindowHolds(), "then the window may take it again");
        in.altDeg = 69.0; in.nowSec = 261.0;
        Check(a.Step(in) == H::kToMount && a.LastWhy() == H::kWhyLower, "lower in the sky: back to the centre");
        H b; b.SetMode(FollowHandoffMode::Auto); b.SetHighAltitude(60.0);
        in.altDeg = 62.0; in.nowSec = 0.0;
        Check(b.Step(in) == H::kToWindow, "the band can be moved");
        b.SetHighAltitude(5.0);
        Check(b.HighAltitude() == H::kDefaultHighAltDeg, "but not to nonsense");

        // Auto, a mount that cannot bring the window home.
        H s; s.SetMode(FollowHandoffMode::Auto);
        in.altDeg = -1.0;   // altitude unknown
        int got = 0;
        for (int i = 0; i <= 29; ++i) { in.nowSec = i; in.offsetPx = 200.f; got |= s.Step(in); }
        Check(!got, "29 s away from home is not struggling yet");
        in.nowSec = 30.0; got = s.Step(in);
        Check(got == H::kToWindow && s.LastWhy() == H::kWhyStruggle, "30 s without getting closer is");
        H g; g.SetMode(FollowHandoffMode::Auto); got = 0;
        for (int i = 0; i <= 60; ++i) {   // walking home, a tenth closer every 10 s
            in.nowSec = i; in.offsetPx = 400.f * std::pow(0.88f, (float)(i / 10)); got |= g.Step(in);
        }
        Check(!got, "a mount walking it home keeps it");
        for (int i = 31; i <= 330; ++i) { in.nowSec = i; s.Step(in); }
        Check(!s.WindowHolds() && s.LastWhy() == H::kWhyRetry, "after five minutes the centre is tried again");

        // PLANET LOCK off or FOLLOW disarmed: nothing to hand over.
        H o; o.SetMode(FollowHandoffMode::Auto);
        in.locked = false; in.altDeg = 80.0;
        for (int i = 0; i <= 50; ++i) { in.nowSec = i; o.Step(in); }
        Check(!o.WindowHolds(), "with PLANET LOCK off auto leaves it alone");
        w.Step(H::In{20.0, false});
        Check(w.Weight() == 1.0f && !w.WindowHolds(), "disarmed, at once back to the centre");
        Check(ParseFollowHandoff("auto") == FollowHandoffMode::Auto &&
              ParseFollowHandoff("Window") == FollowHandoffMode::Window &&
              ParseFollowHandoff("") == FollowHandoffMode::Center &&
              ParseFollowHandoff("x") == FollowHandoffMode::Center, "the setting reads back, center by default");
    }

    if (g_fail == 0) printf("PASS\n"); else printf("FAIL: %d\n", g_fail);
    return g_fail == 0 ? 0 : 1;
}
