// centroid_bias: phase 175.5. Does a background gradient, or a ringed
// planet turning in the field, pull the centroid off the disc's centre?
// (Gemini's review asked for a 3-sigma floor and a blurred detection frame;
// this measures whether there is a bias to fix first.)
#include "core/RoiFollower.h"
#include <cmath>
#include <cstdio>
#include <vector>

using namespace raduk::core;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

// A disc (and optionally rings, an ellipse tilted by angDeg) on a gradient.
static std::vector<uint8_t> Frame(int W, int H, float cx, float cy, float grad, bool rings, float angDeg) {
    std::vector<uint8_t> f((size_t)W * H);
    const float a = angDeg * 3.14159265f / 180.0f, ca = std::cos(a), sa = std::sin(a);
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            float v = grad * (float)x / (float)W;                 // sky gradient, left to right
            const float dx = x - cx, dy = y - cy;
            if (dx * dx + dy * dy <= 20.0f * 20.0f) v = 200.0f;    // the disc
            if (rings) {
                const float u = dx * ca + dy * sa, w = -dx * sa + dy * ca;
                const float r = std::sqrt(u * u / (45.0f * 45.0f) + w * w / (12.0f * 12.0f));
                if (r > 0.85f && r < 1.0f && v < 150.0f) v = 150.0f;   // a symmetric ring
            }
            f[(size_t)y * W + x] = (uint8_t)(v > 255.0f ? 255.0f : v);
        }
    return f;
}

int main() {
    const int W = 640, H = 480;
    float worst = 0.0f;
    for (float grad : {0.0f, 40.0f, 90.0f})
        for (float frac : {0.1f, 0.5f, 0.9f})
            for (float ang : {0.0f, 30.0f, 60.0f, 90.0f}) {
                const float cx = W * frac, cy = H * 0.5f;
                const auto f = Frame(W, H, cx, cy, grad, true, ang);
                float ox = 0, oy = 0;
                CHECK(FastCentroid(f.data(), W, H, 8, 1, ox, oy));
                const float e = std::hypot(ox - cx, oy - cy);
                if (e > worst) worst = e;
            }
    std::printf("  worst centroid error over gradient 0-90, 10-90%% across, rings 0-90 deg: %.2f px\n", worst);
    CHECK(worst < 1.0f);    // a pixel is ~0.2": no bias worth a fix
    std::printf("centroid_bias: %s (%d failures)\n", fails ? "FAIL" : "PASS", fails);
    return fails ? 1 : 0;
}
