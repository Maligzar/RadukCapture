// alt_lag: an altitude tube that lags its motor (2026-12-06, second look
// at the night of 2026-12-05/06).
//
// What the night's logs show, across the eight tracking reports:
//   - every failed lock was where the altitude rate was 0.7-3.8 "/s (near
//     the meridian); every good lock that night was at 6-12 "/s;
//   - 05:15, Mars: a 40" altitude step moved the planet 6 of 196 px with no
//     motor reversal, after four minutes tracking the same way; the
//     encoders said the motor turned;
//   - after each of the six calibrations that passed, the planet kept
//     moving the altitude step's way at 6-15 px/s once the motor was back
//     at its rate; the azimuth steps never did (so not the camera);
//   - 05:42: the tube hung about 6 s behind a 28 "/s altitude move, then
//     coasted 27" at about 23 "/s with the motor nearly stopped, and the
//     lock was abandoned.
// Gear slack cannot move the tube faster than the motor, or eat a step
// that did not reverse. A tube that sticks, winds up, and lets go does all
// four (inferred: the logs cannot say where in the drive it happens).
//
// Three parts. A stick-slip simulator (a spring between motor and tube,
// friction that is higher at rest than moving, Stribeck) with the image's
// two seconds of delay: the law before move-and-wait swings tens of
// arcseconds, move-and-wait holds it. The calibration's settle detector
// against the night's numbers. And RepairAltResponse no longer rebuilds an
// altitude response that never came.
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

// Arcseconds and seconds. Breakaway windup Fs/K, sliding windup Fk/K; the
// damping C makes sliding steady above about 6 "/s and stick-slip below,
// as the night's good (6-12 "/s) and bad (0.7-3.8 "/s) locks split.
struct StickSlip {
    double K = 4.0, Fs = 240.0, Fk = 140.0, vs = 3.0, C = 4.0;
    double backlash = 0.0;   // slack between motor and spring, either way
    double m = 0, g = 0, x = 0, v = 0; bool stuck = true;
    void Step(double cmd, double T) {
        const double h = 0.001;
        for (double t = 0; t < T - 1e-9; t += h) {
            m += cmd * h;
            if (m - g > backlash * 0.5) g = m - backlash * 0.5;
            if (g - m > backlash * 0.5) g = m + backlash * 0.5;
            const double f = K * (g - x);
            if (stuck) { if (std::fabs(f) > Fs) { stuck = false; v = 0; } else continue; }
            const double s = v > 0 ? 1 : (v < 0 ? -1 : (f > 0 ? 1 : -1));
            const double fr = s * (Fk + (Fs - Fk) * std::exp(-std::fabs(v) / vs));
            const double nv = v + (f - fr - C * v) * h;
            if (((v > 0 && nv <= 0) || (v < 0 && nv >= 0)) && std::fabs(f) <= Fs) { v = 0; stuck = true; continue; }
            v = nv; x += v * h;
        }
    }
};

struct R { float rms, peak, peakIn; };
// Ten minutes on a slow altitude axis (1.4 "/s through zero, as Mars at
// 69 deg), starting 100" off as a lock does after calibration. The law
// gets the error two seconds late plus 1" of seeing; kp and the dead band
// follow CENTERING then LOCKED as the app sets them.
static R Sim(float lagSec, StickSlip plant, unsigned seed, float startOff = 100.0f, bool before202 = false) {
    GuideLawParams p; p.lagSec = lagSec;
    if (before202) { p.swingHalves = 0; p.mwRateGain = 0.0f; }   // the law before Phase 202.1
    std::mt19937 rng(seed);
    std::normal_distribution<float> seeing(0.0f, 1.0f);
    GuideAxisState st;
    for (int i = 0; i < 200; ++i) plant.Step(1.4, 0.05);
    double target = plant.x + startOff;
    float hist[16] = {}; int hi = 0; float meas = 0; double sum = 0; int n = 0; float peak = 0, peakIn = 0;
    const float dt = 0.5f, seconds = 600.0f;
    for (float t = 0; t < seconds; t += dt) {
        const float rate = 1.4f - t * (2.8f / seconds);
        const bool locked = std::fabs(meas) < 4.0f;
        p.kp = locked ? 0.3f : 0.5f;
        p.slowDeadbandAs = locked ? 3.0f : 0.0f;
        const float c = GuideAxisStep(meas, rate, dt, p, st);
        plant.Step(rate + c, dt);
        target += rate * dt;
        hist[hi % 16] = (float)(target - plant.x) + seeing(rng); ++hi;
        meas = hi > 4 ? hist[(hi - 5) % 16] : 0.0f;
        if (t > 60.0f) peakIn = std::fmax(peakIn, std::fabs(meas));
        if (t > seconds * 0.5f) { sum += meas * meas; ++n; peak = std::fmax(peak, std::fabs(meas)); }
    }
    return { (float)std::sqrt(sum / n), peak, peakIn };
}

int main() {
    std::printf("An altitude tube that lags its motor (2026-12-06, second look)\n");
    char b[160];
    {
        // The plant itself: smooth at 8 "/s, stick-slip at 1.4 "/s.
        StickSlip a, c;
        double lo8 = 1e9, hi8 = -1e9, lo1 = 1e9, hi1 = -1e9;
        for (int i = 0; i < 1200; ++i) {
            a.Step(8.0, 0.05); c.Step(1.4, 0.05);
            if (i > 400) {
                lo8 = std::fmin(lo8, a.m - a.x); hi8 = std::fmax(hi8, a.m - a.x);
                lo1 = std::fmin(lo1, c.m - c.x); hi1 = std::fmax(hi1, c.m - c.x);
            }
        }
        std::snprintf(b, sizeof b, "8\"/s: %.1f\" of play, 1.4\"/s: %.1f\"", hi8 - lo8, hi1 - lo1);
        Check(hi8 - lo8 < 1.0 && hi1 - lo1 > 20.0, "simulator: steady at 8 \"/s, sticks and jumps at 1.4 \"/s", b);
    }
    struct Case { const char* name; StickSlip p; float before, after, peakIn; };
    StickSlip moderate, severe, withSlack;
    severe.Fs = 300.0;
    withSlack.backlash = 20.0;
    const Case cases[] = {
        { "stick-slip",            moderate,  40.0f, 12.0f, 45.0f },
        { "stronger stick-slip",   severe,    40.0f, 22.0f, 49.0f },
        { "stick-slip and 20\" of slack", withSlack, 40.0f, 15.0f, 49.0f },
    };
    for (const Case& k : cases) {
        float worstOld = 1e9f, worstNew = 0, peakIn = 0, worstCaught = 0;
        for (unsigned seed = 1; seed <= 3; ++seed) {
            const R o = Sim(0.0f, k.p, seed, 100.0f, true), w = Sim(4.0f, k.p, seed);
            worstOld = std::fmin(worstOld, o.rms);
            worstNew = std::fmax(worstNew, w.rms);
            peakIn = std::fmax(peakIn, w.peakIn);
            worstCaught = std::fmax(worstCaught, Sim(0.0f, k.p, seed).rms);
        }
        std::snprintf(b, sizeof b, "before: rms %.0f\" at best; move-and-wait: %.1f\" at worst", worstOld, worstNew);
        std::string what = std::string(k.name) + ": the law before swings, move-and-wait holds";
        Check(worstOld > k.before && worstNew < k.after, what.c_str(), b);
        // The runaway watch allows 240 px (49" at 0.2035 "/px) with a lag.
        std::snprintf(b, sizeof b, "peak %.1f\" after the first minute", peakIn);
        what = std::string(k.name) + ": never past the runaway watch's 49\"";
        Check(peakIn < k.peakIn, what.c_str(), b);
        // Phase 202.1: with no lag measured, the swing watch catches it.
        std::snprintf(b, sizeof b, "rms %.1f\" at worst", worstCaught);
        what = std::string(k.name) + ", no lag measured: the swing is caught and held";
        Check(worstCaught < k.after, what.c_str(), b);
    }
    {
        // The measured lag need not be exact.
        bool ok = true; std::string got;
        for (float lag : {2.0f, 4.0f, 6.0f, 8.0f}) {
            float w = 0;
            for (unsigned seed = 1; seed <= 3; ++seed) w = std::fmax(w, Sim(lag, moderate, seed).rms);
            if (!(w < 12.0f)) ok = false;
            std::snprintf(b, sizeof b, "%.0fs: %.1f  ", lag, w); got += b;
        }
        Check(ok, "a lag measured 2 to 8 s all hold", got);
    }
    {
        // A slack-only axis that calibration happened to call lagged still holds.
        StickSlip slackOnly; slackOnly.K = 400.0; slackOnly.Fs = 0.0; slackOnly.Fk = 0.0; slackOnly.C = 40.0;
        slackOnly.backlash = 20.0;
        float w = 0;
        for (unsigned seed = 1; seed <= 3; ++seed) w = std::fmax(w, Sim(4.0f, slackOnly, seed).rms);
        std::snprintf(b, sizeof b, "rms %.1f\"", w);
        Check(w < 6.0f, "slack only, with move-and-wait on: still held", b);
    }
    {
        // A fast axis, or no lag measured: exactly the law before.
        GuideLawParams lag; lag.lagSec = 5.0f; const GuideLawParams none;
        GuideAxisState s1, s2, s3, s4;
        bool fastSame = true, noneSame = true;
        for (int i = 0; i < 60; ++i) {
            const float e = 8.0f * std::sin(i * 0.3f);
            if (GuideAxisStep(e, 40.4f, 0.5f, lag, s1) != GuideAxisStep(e, 40.4f, 0.5f, none, s2)) fastSame = false;
            // Under the swing watch's 5": nothing caught (Phase 202.1).
            GuideLawParams z = none; z.swingHalves = 0;
            const float small = 4.0f * std::sin(i * 0.3f);
            if (GuideAxisStep(small, 1.2f, 0.5f, z, s3) != GuideAxisStep(small, 1.2f, 0.5f, none, s4)) noneSame = false;
        }
        Check(fastSame, "azimuth at 40 \"/s with a lag set: the law before");
        Check(noneSame, "a slow axis with no lag measured and no swing: the law before (PR 311's)");
    }
    {
        // Move-and-wait never asks for more travel than the error.
        GuideLawParams p; p.lagSec = 3.0f;
        GuideAxisState st;
        double travel = 0;
        for (int i = 0; i < 40; ++i) travel += GuideAxisStep(50.0f, 1.0f, 0.5f, p, st) * 0.5;
        std::snprintf(b, sizeof b, "%.1f\" in 20 s for a 50\" error held there", travel);
        // 0.8 x 50 per move, moves 4.5 s (wait) + 1.5 s (delivery) apart: 4 moves at most.
        Check(travel <= 4 * 40.0 + 0.1 && travel >= 40.0, "each move owes 0.8 of the error, then waits", b);
    }

    // The calibration's settle detector, from the night's numbers.
    {
        // 05:42 alt step: drift before (-0.7, -0.6) px/s; after, the planet
        // kept moving 13.4 px/s the step's way. Modelled as that speed
        // decaying over 5 s, sampled each 2.3 s from 0.9 s.
        StepSettle ss; ss.baseVx = -0.7f; ss.baseVy = -0.6f; ss.tolPxS = 4.0f; ss.stepUx = -1.0f;
        float x = 0, t = 0.9f;
        ss.Feed(t, x, 0);
        while (!ss.settled && t < 12.0f) {
            const float t2 = t + 2.3f;
            auto speed = [](float s) { return s < 5.0f ? -13.4f * (1.0f - s / 5.0f) : 0.0f; };
            x += 0.5f * (speed(t) + speed(t2)) * 2.3f - 0.7f * 2.3f;
            t = t2;
            ss.Feed(t, x, -0.6f * t);
        }
        std::snprintf(b, sizeof b, "lag %.1f s", ss.lagSec);
        Check(ss.settled && ss.lagSec >= 3.0f && ss.lagSec <= 8.0f, "05:42 altitude step: waits for the planet, lag measured", b);
        Check(ss.lagSec >= kCalLagMinSec, "and that lag turns on move-and-wait");
    }
    {
        // 05:42 az step: drift before (-1.2, 0.6), after (-0.7, -0.6): it stopped with the motor.
        StepSettle ss; ss.baseVx = -1.2f; ss.baseVy = 0.6f; ss.tolPxS = 4.0f;
        float t = 0.9f;
        ss.Feed(t, 0, 0);
        for (int i = 1; i <= 2; ++i) ss.Feed(t + 2.3f * i, -0.7f * 2.3f * i, -0.6f * 2.3f * i);
        std::snprintf(b, sizeof b, "lag %.1f s", ss.lagSec);
        Check(ss.settled && ss.lagSec < kCalLagMinSec, "05:42 azimuth step: settled at once, no lag", b);
    }
    {
        // Seeing: a step that stopped at once, sampled with 3 px of scatter
        // (the night's), settles quickly most of the time; checked over 200 tries.
        std::mt19937 rng(11); std::normal_distribution<float> sc(0.0f, 3.0f);
        int quick = 0;
        for (int k = 0; k < 200; ++k) {
            StepSettle ss; ss.tolPxS = 4.0f; ss.stepUx = 0.0f; ss.stepUy = -1.0f;
            for (int i = 0; i < 6 && !ss.settled; ++i) ss.Feed(0.9f + 2.3f * i, sc(rng), sc(rng));
            if (ss.settled && ss.lagSec < kCalLagMinSec) ++quick;
        }
        std::snprintf(b, sizeof b, "%d of 200 with no lag", quick);
        Check(quick >= 185, "seeing scatter alone rarely reads as a lag", b);
    }
    {
        // A planet that never stops (05:15's 5-7 px/s against a 1.4 "/s base) is never "settled".
        StepSettle ss; ss.baseVx = 0.0f; ss.baseVy = 0.0f; ss.tolPxS = 4.0f; ss.stepUx = 1.0f;
        for (int i = 0; i < 6; ++i) ss.Feed(0.9f + 2.3f * i, 7.0f * 2.3f * i, 0);
        Check(!ss.settled, "7 px/s faster than before the step, still: not settled (refused at 12 s)");
    }

    // 05:08: 6 px of 196 due. PR 311 rebuilt it from azimuth by the rig's
    // parity; now, measured after the planet stopped, it is refused.
    {
        const float due = 40.0f / 0.2035f;
        float nx = -3.6f, ny = -5.0f;
        const AltRepair r = RepairAltResponse(4.7f, -62.6f, nx, ny, due, -1);
        Check(!r.changed && r.share < kCalAltMinShare, "05:08 altitude 6 px of 196: not rebuilt, refused by the caller");
        float sx = -127.6f, sy = 5.0f;   // 05:06, 65%: still given its full size
        const AltRepair s = RepairAltResponse(0.7f, -77.3f, sx, sy, due, -1);
        Check(s.changed && !s.rebuilt, "05:06 altitude 65%: still given its full size");
    }
    if (g_fail) { std::printf("alt_lag: %d FAILED\n", g_fail); return 1; }
    std::printf("alt_lag: all passed\n");
    return 0;
}
