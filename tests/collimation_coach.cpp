// collimation_coach: phase 187.1. The COLLIMATE tool on a simulated scope:
// the doughnut is found and measured in a whole camera frame (8-bit, 16-bit
// and RGB, with hot pixels), and following the coach's turns brings a set
// offset under 0.05 of the radius within three rounds, with the hands
// turning each screw a little more or less than asked.
#include "app/CollimationController.h"
#include "app/CollimationView.h"
#include "core/CollimationFrame.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <random>
#include <string>
#include <vector>

using namespace raduk::core;
using namespace raduk::app;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

// A camera frame with one defocused star: an annulus of outer radius Ro at
// (cx, cy), its shadow (0.34 Ro) shifted by (hx, hy) times Ro, plus noise,
// a Bayer-like channel pattern and hot pixels at full scale.
struct Frame {
    int w = 640, h = 480, bits = 8;
    bool rgb = false;
    std::vector<uint8_t> bytes;
    CollimationFrameView View() const {
        CollimationFrameView v;
        v.data = bytes.data(); v.width = w; v.height = h; v.bitDepth = bits; v.rgb24 = rgb;
        return v;
    }
};

static Frame MakeFrame(double cx, double cy, double Ro, double hx, double hy, unsigned seed,
                       int bits = 8, bool rgb = false, int hot = 200) {
    Frame f; f.bits = bits; f.rgb = rgb;
    const int chans = rgb ? 3 : 1;
    const double full = bits > 8 ? 65535.0 : 255.0, scale = bits > 8 ? 256.0 : 1.0;
    std::vector<double> img((size_t)f.w * f.h);
    std::mt19937 rng(seed);
    std::normal_distribution<double> g(0, 2.0);
    const double Ri = Ro * 0.34;
    for (int y = 0; y < f.h; ++y)
        for (int x = 0; x < f.w; ++x) {
            double v = 20.0 + g(rng);
            const double r = std::hypot(x - cx, y - cy);
            const double rh = std::hypot(x - cx - hx * Ro, y - cy - hy * Ro);
            double w = (std::min)(Ro + 0.5 - r, rh - (Ri - 0.5));
            if (w > 0) {
                if (w > 1) w = 1;
                const bool eR = (y % 2 == 0), eC = (x % 2 == 0);
                const double chan = (eR && eC) ? 0.7 : (!eR && !eC) ? 0.5 : 1.0;
                v += 90.0 * chan * w;
            }
            img[(size_t)y * f.w + x] = v * scale;
        }
    for (int i = 0; i < hot; ++i) {
        uint32_t hh = (uint32_t)i * 2654435761u + 0x9e3779b9u;
        hh ^= hh >> 15; hh *= 0x85ebca6bu; hh ^= hh >> 13;
        img[(size_t)((hh / f.w) % f.h) * f.w + hh % f.w] = full;
    }
    f.bytes.resize((size_t)f.w * f.h * chans * (bits > 8 ? 2 : 1));
    for (size_t i = 0; i < img.size(); ++i) {
        const double v = (std::max)(0.0, (std::min)(full, img[i]));
        if (bits > 8) {
            const uint16_t u = (uint16_t)v;
            std::memcpy(&f.bytes[i * 2], &u, 2);
        } else {
            for (int c = 0; c < chans; ++c) f.bytes[i * chans + c] = (uint8_t)v;
        }
    }
    return f;
}

// The scope: three screws, each moving the shadow its own way, with a
// little curvature so the first eighth is not the whole truth.
struct Scope {
    double hx = 0, hy = 0;                 // shadow offset, fraction of Ro
    double ang[3] = {80, 205, 320};        // degrees, image x toward image y
    double mag[3] = {0.045, 0.055, 0.050}; // fraction of Ro per eighth turn
    double handErr[3] = {0.12, -0.10, 0.07};
    double cx = 330, cy = 236, Ro = 37;
    int focuser = 168000;
    bool moving = false;
    void Turn(int s, double eighths) {
        const double e = eighths * (1.0 + handErr[s]);
        const double k = mag[s] * (1.0 + 0.15 * std::tanh(e / 4.0));
        const double a = ang[s] * 3.14159265358979323846 / 180.0;
        hx += k * e * std::cos(a); hy += k * e * std::sin(a);
    }
};

struct Run {
    int rounds = 0;
    double first = 0, last = 0;
    bool done = false;
    int focuserEnd = 0;
    std::vector<std::string> log;
};

static Run Coach(double hx0, double hy0, unsigned seed, bool offCentre = false) {
    Scope sc; sc.hx = hx0; sc.hy = hy0;
    if (offCentre) { sc.cx = 430; sc.cy = 300; }
    Run run;
    CollimationHooks h;
    h.focuserPosition = [&](int& p) { p = sc.focuser; return true; };
    h.moveFocuser = [&](int t) { sc.focuser = t; sc.moving = true; return true; };
    h.focuserMoving = [&]() { const bool m = sc.moving; sc.moving = false; return m; };
    h.lastFocus = [&](int& p) { p = 168010; return true; };
    h.recentre = [&](double dx, double dy) { sc.cx += dx; sc.cy += dy; return std::string(); };
    h.hands = [&](int s, double e) { sc.Turn(s, e); };
    h.log = [&](const std::string& s) { run.log.push_back(s); };
    CollimationController c(h);
    double t = 0;
    c.Start(t);
    CHECK(c.FocuserMoved() && sc.focuser == 168010 + 400);
    for (int step = 0; step < 4000 && c.Active(); ++step) {
        t += 0.2;
        c.Tick(t);
        double hxp = 0, hyp = 0, hr = 0;
        const bool hint = c.Hint(hxp, hyp, hr);
        const Frame f = MakeFrame(sc.cx, sc.cy, sc.Ro, sc.hx, sc.hy, seed + step);
        const FrameDonut fd = MeasureDonutInFrame(f.View(), hxp, hyp, hint ? hr : 0);
        c.Feed(fd, f.w, f.h, t);
        if (c.GetStage() == CollimationController::Stage::Turning) {
            const LinesView v = BuildCollimationView(c);
            CHECK(v.Button("NEXT") && v.Button("NEXT")->enabled);
            CHECK(v.Button("STOP") && v.Button("STOP")->enabled);
            c.Next(t);
        }
    }
    run.done = c.GetStage() == CollimationController::Stage::Done;
    run.rounds = c.Round();
    run.first = c.FirstFraction();
    run.last = c.OffsetFraction();
    run.focuserEnd = sc.focuser;
    return run;
}

int main() {
    // 1. The measure in a whole frame, through hot pixels, in three formats.
    {
        const Frame z = MakeFrame(330, 236, 37, 0, 0, 1);
        const FrameDonut a = MeasureDonutInFrame(z.View());
        CHECK(a.d.valid);
        CHECK(std::fabs(a.d.ringX - 330) < 1.5 && std::fabs(a.d.ringY - 236) < 1.5);
        CHECK(std::fabs(a.d.radiusPx - 37) < 4.0);
        CHECK(a.d.offsetFraction < 0.02);
        std::printf("  centred: offset %.3f R, radius %.1f px\n", a.d.offsetFraction, a.d.radiusPx);

        const double hx = 0.15, hy = -0.08;
        for (int kind = 0; kind < 3; ++kind) {
            const Frame f = MakeFrame(330, 236, 37, hx, hy, 2, kind == 1 ? 16 : 8, kind == 2);
            const FrameDonut d = MeasureDonutInFrame(f.View());
            CHECK(d.d.valid);
            // The shadow points the way it was moved, by about as much.
            const double dot = (d.d.offsetX * hx + d.d.offsetY * hy) / (std::hypot(hx, hy) * std::hypot(d.d.offsetX, d.d.offsetY) + 1e-9);
            CHECK(dot > 0.98);
            CHECK(d.d.offsetFraction > 0.12 && d.d.offsetFraction < 0.30);
            std::printf("  format %d: offset %.3f R toward %d o'clock\n", kind, d.d.offsetFraction,
                        CollimationClockHour(d.d.offsetX, d.d.offsetY));
        }
        // The hint finds the same ring.
        const Frame f = MakeFrame(330, 236, 37, hx, hy, 3);
        const FrameDonut d = MeasureDonutInFrame(f.View(), 332, 238, 37);
        CHECK(d.d.valid && std::fabs(d.d.ringX - 330) < 1.5);
    }
    // 2. Refusals: no star; a ring off the edge; a star in focus.
    {
        const Frame empty = MakeFrame(-500, -500, 37, 0, 0, 4);
        const FrameDonut a = MeasureDonutInFrame(empty.View());
        CHECK(!a.d.valid && a.why.find("no star") != std::string::npos);
        const Frame edge = MakeFrame(20, 240, 37, 0, 0, 5);
        const FrameDonut b = MeasureDonutInFrame(edge.View());
        CHECK(!b.d.valid && b.why.find("off the frame") != std::string::npos);
        const Frame sharp = MakeFrame(330, 236, 5, 0, 0, 6);
        const FrameDonut c = MeasureDonutInFrame(sharp.View());
        CHECK(!c.d.valid);
        std::printf("  refusals: \"%s\", \"%s\", \"%s\"\n", a.why.c_str(), b.why.c_str(), c.why.c_str());
    }
    // 3. The acceptance: following the coach brings a set offset under 0.05
    //    of the radius within three rounds, from several starting offsets.
    {
        const double starts[][2] = {{0.25, -0.10}, {-0.18, 0.22}, {0.05, 0.30}, {-0.30, -0.20}, {0.12, 0.08}};
        unsigned seed = 100;
        for (const auto& s : starts) {
            const Run r = Coach(s[0], s[1], seed += 97);
            CHECK(r.done);
            CHECK(r.rounds <= 3);
            CHECK(r.last < 0.05);
            CHECK(r.focuserEnd == 168000);   // back where it was
            std::printf("  start (%.2f, %.2f): %.3f -> %.3f R in %d round(s)\n", s[0], s[1], r.first, r.last, r.rounds);
        }
        // Off centre: the ring is brought to the middle before it is used.
        const Run r = Coach(0.2, 0.1, 999, true);
        CHECK(r.done && r.rounds <= 3);
        bool recentred = false;
        for (const auto& l : r.log) if (l.find("recentring") != std::string::npos) recentred = true;
        CHECK(recentred);
    }
    // 4. Already collimated: done after the first measure, no learning.
    {
        const Run r = Coach(0.01, -0.01, 7);
        CHECK(r.done && r.rounds == 0 && r.focuserEnd == 168000);
    }
    // 5. STOP puts the focuser back; no focuser still measures.
    {
        int pos = 150000; bool moving = false;
        CollimationHooks h;
        h.focuserPosition = [&](int& p) { p = pos; return true; };
        h.moveFocuser = [&](int t) { pos = t; moving = true; return true; };
        h.focuserMoving = [&]() { return moving; };
        CollimationController c(h);
        c.Start(0);
        CHECK(pos == 150400 && c.GetStage() == CollimationController::Stage::Moving);
        CHECK(BuildCollimationView(c).Button("START")->enabled == false);
        c.Stop(1);
        CHECK(pos == 150000 && c.GetStage() == CollimationController::Stage::Idle);
        CHECK(BuildCollimationView(c).Button("START")->enabled);

        CollimationController n(CollimationHooks{});
        n.Start(0);
        CHECK(n.GetStage() == CollimationController::Stage::Settling);
        CHECK(n.Note().find("No focuser") != std::string::npos);
    }
    // 6. The clock: 12 up, 3 right, 6 down, 9 left (image rows run down).
    {
        CHECK(CollimationClockHour(0, -1) == 12);
        CHECK(CollimationClockHour(1, 0) == 3);
        CHECK(CollimationClockHour(0, 1) == 6);
        CHECK(CollimationClockHour(-1, 0) == 9);
    }

    if (fails) { std::printf("collimation_coach: %d failure(s)\n", fails); return 1; }
    std::printf("collimation_coach: all passed\n");
    return 0;
}
