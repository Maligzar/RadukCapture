// follow_crossing: phase 175.4. FOLLOW (core/RoiFollower.h) through a
// meridian crossing: the mount's tracking 5 "/s off and reversing, seeing
// jitter, the backlash jump at the altitude reversal, and the camera taking
// three frames to apply a window move. The target must stay in the window.
#include "core/RoiFollower.h"
#include <cmath>
#include <cstdio>
#include <deque>

using namespace raduk::core;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

int main() {
    const int SW = 3840, SH = 2160, W = 640, H = 480;
    const double fps = 100.0, T = 120.0, pxPerSec = 5.0 / 0.2;   // 5 "/s at 0.2 "/px
    RoiFollower f;
    int ox = (SW - W) / 2 / 8 * 8, oy = (SH - H) / 2 / 2 * 2;      // the window's origin on the sensor
    f.Arm(ox, oy, W, H, SW, SH);
    double tx = ox + W / 2.0, ty = oy + H / 2.0;                   // the target on the sensor
    std::deque<std::pair<int, std::pair<int, int>>> pending;       // moves landing after a delay
    unsigned seed = 12345;
    auto jitter = [&]() { seed = seed * 1103515245u + 12345u; return ((seed >> 16) % 600) / 100.0 - 3.0; };
    double worstEdge = 1e9; int lost = 0, frames = 0;
    for (double t = 0; t < T; t += 1.0 / fps, ++frames) {
        // The residual drift reverses through the crossing; at the reversal
        // the gears' slack shows as one 15 px jump in y.
        const double v = pxPerSec * std::cos(3.14159265 * t / T);
        tx += v * 0.6 / fps; ty += v * 0.8 / fps;
        if (std::fabs(t - T / 2) < 0.5 / fps) ty += 15.0;
        while (!pending.empty() && pending.front().first <= frames) {
            ox = pending.front().second.first; oy = pending.front().second.second;
            pending.pop_front();
        }
        const double cx = tx - ox + jitter(), cy = ty - oy + jitter();
        const bool inside = cx >= 0 && cy >= 0 && cx < W && cy < H;
        if (!inside) { ++lost; continue; }
        worstEdge = std::fmin(worstEdge, std::fmin(std::fmin(cx, W - cx), std::fmin(cy, H - cy)));
        const RoiFollower::Move m = f.Update((float)cx, (float)cy, true);
        if (m.move) pending.push_back({frames + 3, {m.x, m.y}});
    }
    std::printf("  %d frames, %d moves, %d landed, target lost %d, closest to an edge %.0f px\n",
                frames, f.Moves(), f.Landed(), lost, worstEdge);
    CHECK(lost == 0);
    CHECK(worstEdge > 100.0);       // comfortably inside a 640x480 window
    CHECK(!f.GaveUp() && f.Moves() > 0 && f.Landed() == f.Moves() - (f.Waiting() ? 1 : 0));
    std::printf("follow_crossing: %s (%d failures)\n", fails ? "FAIL" : "PASS", fails);
    return fails ? 1 : 0;
}
