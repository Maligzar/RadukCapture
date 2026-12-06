// meridian_slack: PLANET LOCK at the meridian, with the gears' slack
// (2026-12-06).
//
// 05:02-05:42 that night: Jupiter and Mars at 69 deg, within 25 minutes of
// the meridian, where the altitude rate falls through zero. The lock's
// altitude error swung +-12" growing to +-25" every 25 s and the lock was
// abandoned four times; the calibrations' altitude steps moved the planet
// 128, 6, 85 and 6 px of 196 due.
//
// Two parts. A simulator of an altitude axis whose tube floats in the
// gears' slack, with the image's two seconds of averaging, shows the old
// law swinging as the night did and the new one holding. And the night's
// own calibration numbers through RepairAltResponse.
#include "core/GuideLaw.h"

#include <cmath>
#include <cstdio>
#include <random>
#include <string>

using namespace raduk::core;

static int g_fail = 0;
static void Check(bool ok, const char* what, const std::string& got = "") {
    std::printf("  [%s] %-66s %s\n", ok ? "PASS" : "FAIL", what, got.c_str());
    if (!ok) ++g_fail;
}

struct R { float rms, peak; };
// The altitude rate goes from +1.9 "/s through zero in 12.5 minutes, as
// it did on Jupiter; the base is the sky model's rate. The image error is
// two seconds old when the law sees it (four 0.5 s steps), plus 1" of
// seeing. gainInflate: how much too small the calibration's response was.
static R Sim(GuideLawParams p, float slackAs, float gainInflate, unsigned seed) {
    p.kp = 0.3f;   // GUIDE_KP_LOCKED
    std::mt19937 rng(seed);
    std::normal_distribution<float> seeing(0.0f, 1.0f);
    GuideAxisState st;
    double target = 0, motor = 0, out = 0;
    const float dt = 0.5f, seconds = 1500.0f;
    const int delay = 4;
    float hist[16] = {}; int hi = 0; float measured = 0, sum = 0, peak = 0; int n = 0;
    for (float t = 0; t < seconds; t += dt) {
        const float rate = 1.9f - t * (3.8f / seconds);
        const float corr = GuideAxisStep(measured * gainInflate, rate, dt, p, st);
        motor += (rate + corr) * dt;
        if (motor - out > slackAs * 0.5) out = motor - slackAs * 0.5;   // dragged at one side
        if (out - motor > slackAs * 0.5) out = motor + slackAs * 0.5;   // or the other
        target += rate * dt;
        hist[hi % 16] = (float)(target - out) + seeing(rng); ++hi;
        measured = hi > delay ? hist[(hi - 1 - delay) % 16] : 0.0f;
        if (t > seconds * 0.5f) { sum += measured * measured; ++n; peak = std::fmax(peak, std::fabs(measured)); }
    }
    return { std::sqrt(sum / n), peak };
}

int main() {
    std::printf("PLANET LOCK at the meridian, with the gears' slack (2026-12-06)\n");
    char b[128];
    GuideLawParams old; old.slowShaping = false;
    const GuideLawParams now;
    {
        // 20" of slack and a response 1.5 times too small (the 05:06 calibration).
        float worstOld = 1e9f, worstNew = 0, peakNew = 0;
        for (unsigned seed = 1; seed <= 3; ++seed) {
            const R a = Sim(old, 20.0f, 1.5f, seed), c = Sim(now, 20.0f, 1.5f, seed);
            worstOld = std::fmin(worstOld, a.rms); worstNew = std::fmax(worstNew, c.rms); peakNew = std::fmax(peakNew, c.peak);
        }
        std::snprintf(b, sizeof b, "old rms %.1f\" at best", worstOld);
        Check(worstOld > 15.0f, "the old law swings as the night did", b);
        std::snprintf(b, sizeof b, "new rms %.1f\", peak %.1f\" at worst", worstNew, peakNew);
        Check(worstNew < 3.0f && peakNew < 12.0f, "the new law holds it, over three nights of seeing", b);
    }
    {
        bool ok = true; std::string got;
        for (float slack : {10.0f, 20.0f, 40.0f}) {
            const R c = Sim(now, slack, 1.0f, 7);
            if (!(c.rms < 3.0f)) ok = false;
            std::snprintf(b, sizeof b, "%.0f\": %.1f  ", slack, c.rms); got += b;
        }
        Check(ok, "with a right calibration, 10 to 40\" of slack all hold", got);
        const R big = Sim(now, 60.0f, 1.0f, 7), bigOld = Sim(old, 60.0f, 1.0f, 7);
        std::snprintf(b, sizeof b, "new %.1f\", old %.1f\"", big.rms, bigOld.rms);
        Check(big.rms < bigOld.rms, "60\" of slack: better than before, though not held (that needs a jump across it)", b);
    }
    {
        const R a = Sim(now, 20.0f, 2.3f, 1);
        std::snprintf(b, sizeof b, "rms %.1f\"", a.rms);
        Check(a.rms > 15.0f, "a response 2.3 times too small (05:10) beats any law: the repair is needed", b);
    }

    // The night's calibrations: +10 "/s for 4000 ms, 196.6 px due (0.2035 "/px).
    const float due = 40.0f / 0.2035f;
    {
        float nx = -127.6f, ny = 5.0f;                       // 05:06, 65% of due
        const AltRepair r = RepairAltResponse(0.7f, -77.3f, nx, ny, due, 0);
        std::snprintf(b, sizeof b, "(%.1f, %.1f)", nx, ny);
        Check(r.changed && !r.rebuilt && std::fabs(std::hypot(nx, ny) - due) < 0.5f && nx < 0,
              "05:06: short but square to azimuth: given its full size", b);
        Check(CalParity(0.7f, -77.3f, -127.6f, 5.0f) == -1, "and its parity is -1");
    }
    {
        float nx = -3.6f, ny = -5.0f;                        // 05:08, 6 px: the calibration failed
        const AltRepair un = RepairAltResponse(4.7f, -62.6f, nx, ny, due, 0);
        Check(!un.changed && nx == -3.6f, "05:08 with no parity known: left, and the calibration fails as before");
        const AltRepair r = RepairAltResponse(4.7f, -62.6f, nx, ny, due, -1);
        const float ang = std::acos((nx * -127.6f + ny * 5.0f) / (std::hypot(nx, ny) * std::hypot(-127.6f, 5.0f))) * 57.2958f;
        std::snprintf(b, sizeof b, "(%.1f, %.1f), %.0f deg from 05:06's", nx, ny, ang);
        Check(r.rebuilt && ang < 10.0f, "with 05:06's parity: rebuilt from azimuth, where 05:06 found it", b);
    }
    {
        float nx = -81.9f, ny = 21.2f;                       // 05:10: 43%, and 30 deg skewed
        const AltRepair r = RepairAltResponse(20.9f, -73.2f, nx, ny, due, -1);
        std::snprintf(b, sizeof b, "(%.1f, %.1f)", nx, ny);
        Check(r.rebuilt, "05:10: short and skewed: rebuilt rather than trusted", b);
    }
    {
        float nx = -196.0f, ny = 4.0f;
        const AltRepair r = RepairAltResponse(0.7f, -77.3f, nx, ny, due, -1);
        Check(!r.changed && nx == -196.0f, "a full-size response is left as measured");
        float wx = 127.6f, wy = -5.0f;                        // short, square, but the wrong sense
        const AltRepair w = RepairAltResponse(0.7f, -77.3f, wx, wy, due, -1);
        Check(w.rebuilt && wx < 0, "a short one of the wrong sense is rebuilt the rig's way");
    }
    {
        // A fast axis is untouched by the slow-axis rules.
        GuideLawParams a; GuideLawParams o2 = a; o2.slowShaping = false;
        GuideAxisState s1, s2;
        bool same = true;
        for (int i = 0; i < 40; ++i) {
            const float e = 8.0f * std::sin(i * 0.3f);
            if (GuideAxisStep(e, 40.4f, 0.5f, a, s1) != GuideAxisStep(e, 40.4f, 0.5f, o2, s2)) same = false;
        }
        Check(same, "azimuth at 40 \"/s: exactly the law before");
    }
    {
        // CENTERING has no slow dead band (CentroidTracker sets it to 0 until
        // LOCKED): a slow axis 2.7" off, as tracking_emulator was on CI,
        // still comes inside the 10 px threshold (about 2").
        GuideLawParams centring; centring.slowDeadbandAs = 0.0f; centring.kp = 0.5f;
        GuideAxisState st;
        float e = -2.7f;
        for (int i = 0; i < 120; ++i) e -= GuideAxisStep(e, -0.22f, 0.5f, centring, st) * 0.5f;
        std::snprintf(b, sizeof b, "%.2f\"", e);
        Check(std::fabs(e) < 1.0f, "while centring, a slow axis still comes to the centre", b);
        GuideLawParams locked; locked.kp = 0.5f;
        GuideAxisState st2;
        float e2 = -2.7f;
        for (int i = 0; i < 120; ++i) e2 -= GuideAxisStep(e2, -0.22f, 0.5f, locked, st2) * 0.5f;
        Check(std::fabs(e2 + 2.7f) < 1e-4f, "once locked the same 2.7\" is left alone (the dead band)");
    }
    if (g_fail) { std::printf("meridian_slack: %d FAILED\n", g_fail); return 1; }
    std::printf("meridian_slack: all passed\n");
    return 0;
}
