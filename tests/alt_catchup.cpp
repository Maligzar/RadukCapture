// alt_catchup: the altitude motor that falls behind its command (phase
// 218.0, from the sky night of 2026-12-20).
//
// 03:40:00-03:40:51 that night: Jupiter at 65 deg, half an hour before its
// meridian, locked at 1-2". The app commanded about +7.5 "/s on altitude;
// the mount's own altitude reading slowed from 7 to 5.4 to 3.6 "/s in 51 s,
// the error grew from 1" to 26", the command rose only to 7.8 "/s and the
// runaway watch abandoned the lock at 127 px, discarding the calibration.
// The sky model's altitude rate there was 5.1-5.2 "/s, so the lock ran at
// the edge of the slow axis's shaping (GuideLaw.h reverseGuardMinBase),
// where a calibration that measured a lag steers move-and-wait.
//
// Parts:
//   1. AltCatchup at one poll: when it starts, how far it goes, when it
//      lets go, and that it is off for a slow command or a reversal.
//   2. The runaway watch's wait: bounded, and never near the frame's edge.
//   3. The night replayed: the motor's shortfall grows 0.5 -> 3.9 "/s in
//      50 s and stays. Before: abandoned. Now: held, at fast and slow base
//      rates, with and without move-and-wait.
//   4. The motor lets go (the shortfall vanishes at once): no runaway the
//      other way.
//   5. A tube that lags its motor (the 2026-12-06 stick-slip plant at
//      fast rates, tests/fast_alt_band.cpp): the encoder follows the
//      command, so the catch-up never starts and the result is the law's.
//   6. The meridian: the preload's direction, and the slack taken up at the
//      reversal on a geared plant with 40" and 60" of slack.
//   7. SearchWiden: once per search, only in a small frame, never while
//      recording or while LOCATE owns the frame.
//   8. The fold judged on a smoothed error, so a calm lock's integral moves
//      into the base and the fast band is measured from the true rate.
//   9. The relock after an abandon that kept its calibration: at once,
//      while a run records.
#include "core/GuideLaw.h"
#include "core/AltCatchup.h"
#include "core/RelockPolicy.h"

#include <cmath>
#include <cstdio>
#include <random>
#include <string>

using namespace raduk::core;

static int g_fail = 0;
static void Check(bool ok, const char* what, const std::string& got = "") {
    std::printf("  [%s] %-70s %s\n", ok ? "PASS" : "FAIL", what, got.c_str());
    if (!ok) ++g_fail;
}

// ── The plant of tests/alt_lag.cpp and fast_alt_band.cpp ──────────────
struct StickSlip {
    double K = 4.0, Fs = 240.0, Fk = 140.0, vs = 3.0, C = 4.0;
    double backlash = 0.0;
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

static constexpr float kScale = 0.2035f;      // "/px, the rig's plate scale
static constexpr float kGrowthPx = 120.0f;    // CentroidTracker RUNAWAY_GROWTH_PX
static constexpr int   kCycles = 6;           // RUNAWAY_CYCLES, one per 0.25 s loop when LOCKED
static constexpr float kHalfFramePx = 180.0f; // 480x360: the night's frame, the shorter half

// ── 3 and 4: the motor short of its command ──────────────────────────
struct Shortfall {
    float d0 = 0.5f, d1 = 3.9f, startSec = 60.0f, rampSec = 50.0f;
    float endSec = 1e9f;     // the shortfall vanishes at once here (the motor lets go)
    bool  fractional = false; // delivered = cmd x (1 - d/7.5) instead of cmd - d
    float At(float t) const {
        if (t >= endSec) return 0.0f;
        if (t < startSec) return d0;
        if (t < startSec + rampSec) return d0 + (d1 - d0) * (t - startSec) / rampSec;
        return d1;
    }
};

struct Out { bool abandoned = false; float tAbandon = 0; bool motorBehind = false;
             float peak = 0, rmsAfter = 0, maxFf = 0; };

// One axis, LOCKED, for `secs`. The planet needs `base` "/s (the model
// right); the motor turns at the command less the shortfall. The error
// reaches the law 2 s late with 1" of seeing; the encoder is read every
// 2 s, as the guide thread does.
static Out Night(bool cuOn, float base, float lagSec, const Shortfall& sf, unsigned seed, float secs = 400.0f,
                 float rateErr = 0.0f) {
    GuideLawParams p;
    p.kp = 0.3f; p.ki = 0.05f; p.maxCorr = 30.0f; p.maxInteg = 15.0f;
    p.fastBandFrac = 0.5f; p.lagSec = lagSec;
    AltCatchupParams cp; cp.on = cuOn;
    AltCatchupState cu;
    GuideAxisState st;
    st.integ = rateErr;          // a lock that has been holding the model's error in its integral
    std::mt19937 rng(seed);
    std::normal_distribution<float> seeing(0.0f, 1.0f);
    double motor = 0.0, target = 0.0;
    float hist[16] = {}; int hi = 0; float meas = 0.0f;
    double cmdInt = 0.0; float cmdSec = 0.0f, pollT = 0.0f; double motorAtPoll = 0.0;
    float best = 1e9f; int over = 0;
    Out o; double sum = 0; int n = 0;
    const float dt = 0.25f;
    for (float t = 0.0f; t < secs; t += dt) {
        p.bandExtraAs = cu.ff;
        const float c = GuideAxisStep(meas, base, dt, p, st);
        AltCatchupTick(base, dt, cp, cu);
        const float cmd = base + c + cu.ff;
        const float d = sf.At(t);
        float delivered;
        if (sf.fractional) delivered = cmd * (1.0f - d / 7.5f);
        else delivered = std::fabs(cmd) > d ? cmd - (cmd > 0 ? d : -d) : 0.0f;
        motor += delivered * dt;
        target += (base + rateErr) * dt;
        cmdInt += cmd * dt; cmdSec += dt;
        if (t - pollT >= 2.0f - 1e-4f) {
            const float enc = (float)((motor - motorAtPoll) / (t - pollT));
            AltCatchupPoll((float)(cmdInt / cmdSec), enc, base, cp, cu);
            motorAtPoll = motor; pollT = t; cmdInt = 0.0; cmdSec = 0.0f;
        }
        if (std::fabs(cu.ff) > o.maxFf) o.maxFf = std::fabs(cu.ff);
        hist[hi % 16] = (float)(target - motor) + seeing(rng); ++hi;
        meas = hi > 8 ? hist[(hi - 9) % 16] : 0.0f;
        const float errPx = std::fabs(meas) / kScale;
        if (t > 20.0f) {
            if (errPx < best) best = errPx;
            const float growth = lagSec > 0.0f ? 2.0f * kGrowthPx : kGrowthPx;
            if (errPx > best + growth) {
                if (RunawayDeferred(cu, cp, errPx / kHalfFramePx, dt)) over = 0;
                else if (++over >= kCycles) {
                    o.abandoned = true; o.tAbandon = t;
                    o.motorBehind = cu.everActive || cu.lastShort > cp.minShortAs;
                    return o;
                }
            } else { over = 0; cu.deferSec = 0.0f; }
        }
        if (t > sf.startSec) { o.peak = std::fmax(o.peak, std::fabs(meas)); }
        if (t > sf.startSec + sf.rampSec + 60.0f) { sum += meas * meas; ++n; }
    }
    o.rmsAfter = n ? (float)std::sqrt(sum / n) : 0.0f;
    return o;
}

// ── 5: the tube that lags its motor; the encoder reads the motor ──────
static Out TubeLag(bool cuOn, StickSlip plant, float base, float kick, unsigned seed) {
    GuideLawParams p; p.kp = 0.3f; p.fastBandFrac = 0.5f;
    AltCatchupParams cp; cp.on = cuOn;
    AltCatchupState cu; GuideAxisState st;
    std::mt19937 rng(seed);
    std::normal_distribution<float> seeing(0.0f, 1.0f);
    for (int i = 0; i < 400; ++i) plant.Step(base, 0.05);
    double target = plant.x;
    float hist[32] = {}; int hi = 0; float meas = 0, best = 1e9f; int over = 0;
    double cmdInt = 0.0; float cmdSec = 0.0f, pollT = 0.0f; double mAtPoll = plant.m;
    Out o; double sum = 0; int n = 0;
    const float dt = 0.25f;
    for (float t = 0; t < 900.0f; t += dt) {
        p.bandExtraAs = cu.ff;
        const float c = GuideAxisStep(meas, base, dt, p, st);
        AltCatchupTick(base, dt, cp, cu);
        const float cmd = base + c + cu.ff;
        plant.Step(cmd, dt);
        cmdInt += cmd * dt; cmdSec += dt;
        if (t - pollT >= 2.0f - 1e-4f) {
            AltCatchupPoll((float)(cmdInt / cmdSec), (float)((plant.m - mAtPoll) / (t - pollT)), base, cp, cu);
            mAtPoll = plant.m; pollT = t; cmdInt = 0.0; cmdSec = 0.0f;
        }
        if (std::fabs(cu.ff) > o.maxFf) o.maxFf = std::fabs(cu.ff);
        target += base * dt;
        if (kick != 0.0f && std::fabs(t - 60.0f) < 1e-3f) target += kick;
        hist[hi % 32] = (float)(target - plant.x) + seeing(rng); ++hi;
        meas = hi > 8 ? hist[(hi - 9) % 32] : 0.0f;
        const float e = std::fabs(meas);
        if (t > 20.0f) {
            if (e < best) best = e;
            if (e > best + 24.4f) {
                if (RunawayDeferred(cu, cp, (e / kScale) / 1080.0f, dt)) over = 0;
                else if (++over >= 12) { o.abandoned = true; return o; }
            } else { over = 0; cu.deferSec = 0.0f; }
        }
        if (t > 60.0f) { sum += meas * meas; ++n; o.peak = std::fmax(o.peak, e); }
    }
    o.rmsAfter = (float)std::sqrt(sum / n);
    return o;
}

// ── 6: through the meridian on a geared plant ─────────────────────────
// The altitude rate falls linearly through zero (base +3 -> -3 "/s over
// 20 minutes, about what Jupiter does at 69 deg); the plant is the
// stick-slip tube behind `slack` arcseconds of backlash. The law is the
// app's slow-axis law (swing watch, move-and-wait once caught), the
// integral held 3 s at the reversal as phase 175.2 does. Returns the
// worst error in the four minutes after the reversal.
static float Meridian(float takeUpAs, double slack, unsigned seed, bool* abandoned) {
    GuideLawParams p; p.kp = 0.3f; p.fastBandFrac = 0.5f;
    StickSlip pl; pl.backlash = slack; pl.Fs = 200.0; pl.Fk = 120.0;
    GuideAxisState st; SlackTakeUp tu;
    std::mt19937 rng(seed);
    std::normal_distribution<float> seeing(0.0f, 1.0f);
    const float T = 1200.0f, r0 = 3.0f;
    auto rate = [&](float t) { return r0 - 2.0f * r0 * t / T; };
    for (int i = 0; i < 400; ++i) pl.Step(r0, 0.05);
    double target = pl.x;
    float hist[16] = {}; int hi = 0; float meas = 0, best = 1e9f; int over = 0;
    float prevBase = r0, holdLeft = 0.0f, worst = 0.0f;
    const float dt = 0.25f, tRev = T * 0.5f;
    *abandoned = false;
    for (float t = 0; t < T; t += dt) {
        const float base = rate(t);
        GuideLawParams q = p;
        if ((base > 0.0f) != (prevBase > 0.0f)) {
            holdLeft = 3.0f;
            if (takeUpAs > 0.0f) tu.Start(takeUpAs, base > 0.0f ? 1 : -1);
        }
        prevBase = base;
        if (holdLeft > 0.0f) { q.ki = 0.0f; holdLeft -= dt; }
        const float c = GuideAxisStep(meas, base, dt, q, st);
        const float extra = tu.Step(dt, 30.0f);
        pl.Step(base + c + extra, dt);
        target += base * dt;
        hist[hi % 16] = (float)(target - pl.x) + seeing(rng); ++hi;
        meas = hi > 8 ? hist[(hi - 9) % 16] : 0.0f;
        const float e = std::fabs(meas);
        if (t > 60.0f) {
            if (e < best) best = e;
            if (e > best + 2.0f * 24.4f) { if (++over >= kCycles) { *abandoned = true; return 999.0f; } }
            else over = 0;
        }
        if (t > tRev && t < tRev + 240.0f) worst = std::fmax(worst, e);
    }
    return worst;
}

int main() {
    char b[200];

    std::printf("1. AltCatchup at one poll\n");
    {
        AltCatchupParams p; AltCatchupState s;
        AltCatchupPoll(7.5f, 7.0f, 7.5f, p, s);
        Check(!s.Active(), "0.5 \"/s short (the good lock that night): nothing", std::to_string(s.ff));
        AltCatchupPoll(7.5f, 5.4f, 7.5f, p, s);
        Check(!s.Active(), "2.1 short once: not yet (two polls in a row)", std::to_string(s.ff));
        AltCatchupPoll(7.6f, 5.0f, 7.5f, p, s);
        std::snprintf(b, sizeof b, "feedforward %+.2f \"/s", s.ff);
        Check(s.Active() && s.ff > 1.5f && s.ff < 2.0f, "2.6 short again: adds 0.7 of it", b);
        for (int i = 0; i < 10; ++i) AltCatchupPoll(7.5f + s.ff, 3.6f, 7.5f, p, s);
        std::snprintf(b, sizeof b, "feedforward %+.2f \"/s", s.ff);
        Check(std::fabs(s.ff - 7.5f) < 1e-3f, "a motor that stays behind: up to the base rate (double speed), no more", b);
        AltCatchupTick(7.5f, 0.25f, p, s);
        Check(s.atCapSec > 0.0f, "at the clamp, the clamp time counts", "");
        AltCatchupPoll(15.0f, 17.5f, 7.5f, p, s);
        std::snprintf(b, sizeof b, "feedforward %+.2f \"/s", s.ff);
        Check(std::fabs(s.ff - 2.25f) < 1e-3f, "the motor runs ahead: let go to 0.3 at once", b);
        AltCatchupPoll(-7.5f, -7.5f, -7.5f, p, s);
        Check(!s.Active(), "the base reversed: a new load, nothing carried over", std::to_string(s.ff));
        AltCatchupState s2;
        for (int i = 0; i < 5; ++i) AltCatchupPoll(2.0f, 0.5f, 2.0f, p, s2);
        Check(!s2.Active(), "a command under 3 \"/s is the slow axis's: nothing", std::to_string(s2.ff));
        AltCatchupState s3;
        for (int i = 0; i < 5; ++i) AltCatchupPoll(-9.0f, -6.0f, -9.0f, p, s3);
        std::snprintf(b, sizeof b, "feedforward %+.2f \"/s", s3.ff);
        Check(s3.ff < -2.0f && s3.ff >= -8.0f - 1e-3f, "a falling axis: pushed further down, capped at 8 \"/s", b);
        AltCatchupParams off; off.on = false; AltCatchupState s4;
        for (int i = 0; i < 5; ++i) AltCatchupPoll(7.5f, 3.0f, 7.5f, off, s4);
        Check(!s4.Active(), "off: the law before", "");
        // The band in the law grows by the feedforward, only with the band on.
        GuideLawParams g; g.kp = 0.3f; g.fastBandFrac = 0.5f;
        GuideAxisState a1, a2;
        const float c0 = GuideAxisStep(30.0f, 7.5f, 0.25f, g, a1);
        g.bandExtraAs = 4.0f;
        const float c1 = GuideAxisStep(30.0f, 7.5f, 0.25f, g, a2);
        std::snprintf(b, sizeof b, "correction %+.2f -> %+.2f \"/s", c0, c1);
        Check(std::fabs(c0 - 3.75f) < 1e-3f && std::fabs(c1 - 7.75f) < 1e-3f, "the fast band widens by the catch-up", b);
        GuideLawParams g2; g2.kp = 0.3f; GuideAxisState a3, a4;
        const float d0 = GuideAxisStep(30.0f, 7.5f, 0.25f, g2, a3);
        g2.bandExtraAs = 4.0f;
        const float d1 = GuideAxisStep(30.0f, 7.5f, 0.25f, g2, a4);
        Check(d0 == d1, "with the band off, the extra changes nothing", "");
    }

    std::printf("2. The runaway watch's wait\n");
    {
        AltCatchupParams p; AltCatchupState s;
        Check(!RunawayDeferred(s, p, 0.3f, 0.25f), "no catch-up: no wait", "");
        s.ff = 3.0f;
        float waited = 0.0f;
        while (RunawayDeferred(s, p, 0.3f, 0.25f) && waited < 1000.0f) waited += 0.25f;
        std::snprintf(b, sizeof b, "waited %.1f s", waited);
        Check(std::fabs(waited - 2.0f * p.graceSec) < 0.3f, "climbing: waits, but never past 40 s for one growth", b);
        AltCatchupState e; e.ff = 3.0f;
        Check(!RunawayDeferred(e, p, 0.75f, 0.25f), "the planet near the edge (0.75 of the half-frame): no wait", "");
        AltCatchupState c; c.ff = 7.5f; c.atCapSec = 21.0f;
        Check(!RunawayDeferred(c, p, 0.3f, 0.25f), "at the clamp for over 20 s: no wait", "");
    }

    std::printf("3. The night replayed: 0.5 -> 3.9 \"/s short in 50 s, and staying\n");
    {
        // The night as the log reads: the command at 7.5 "/s with the
        // model's 5.17, so the integral held +2.3 of the fast band's 2.6
        // and the correction could rise by 0.3 (7.5 -> 7.8, as logged).
        struct Case { const char* name; float base, lag, rateErr; bool frac; };
        const Case cases[] = {
            { "the night: model 5.17, integral +2.3, the band nearly spent", 5.17f, 0.0f, 2.33f, false },
            { "fast axis, the base at 7.5 (folded)", 7.5f, 0.0f, 0.0f, false },
            { "fast axis, the motor a fraction of its command", 7.5f, 0.0f, 0.0f, true },
        };
        for (const Case& k : cases) {
            Shortfall sf; sf.fractional = k.frac;
            int abBefore = 0, abNow = 0, keptBehind = 0; float worstRms = 0, worstPeak = 0, tFirst = 1e9f;
            for (unsigned seed = 1; seed <= 4; ++seed) {
                const Out o = Night(false, k.base, k.lag, sf, seed, 400.0f, k.rateErr);
                const Out w = Night(true,  k.base, k.lag, sf, seed, 400.0f, k.rateErr);
                if (o.abandoned) tFirst = std::fmin(tFirst, o.tAbandon - sf.startSec);
                abBefore += o.abandoned; abNow += w.abandoned;
                if (w.abandoned && w.motorBehind) ++keptBehind;
                if (!w.abandoned) { worstRms = std::fmax(worstRms, w.rmsAfter); worstPeak = std::fmax(worstPeak, w.peak); }
            }
            std::snprintf(b, sizeof b, "abandoned before %d of 4 (first %.0f s in), now %d; now %.1f\" rms, peak %.0f\"",
                          abBefore, tFirst, abNow, worstRms, worstPeak);
            Check(abBefore == 4 && abNow == 0 && worstRms < 3.0f && worstPeak < 30.0f, k.name, b);
        }
        {
            // Move-and-wait on a slow axis (a calibration that measured a
            // lag): it held before, and still does, no worse.
            Shortfall sf; float rmsB = 0, rmsN = 0; int ab = 0;
            for (unsigned seed = 1; seed <= 4; ++seed) {
                const Out o = Night(false, 4.6f, 3.0f, sf, seed);
                const Out w = Night(true,  4.6f, 3.0f, sf, seed);
                ab += o.abandoned + w.abandoned;
                rmsB = std::fmax(rmsB, o.peak); rmsN = std::fmax(rmsN, w.peak);
            }
            std::snprintf(b, sizeof b, "abandoned %d; peak %.0f\" before, %.0f\" now", ab, rmsB, rmsN);
            Check(ab == 0 && rmsN <= rmsB + 1.0f, "slow axis (4.6) with move-and-wait: held before, held now, no worse", b);
        }
        // A shortfall bigger than the clamp: still lost, but it says the
        // motor fell behind, so the calibration is kept.
        Shortfall big; big.d1 = 6.5f; big.fractional = true;   // the motor turns at 13% of its command
        const Out w = Night(true, 7.5f, 0.0f, big, 1);
        std::snprintf(b, sizeof b, "abandoned %d at %.0f s, motor behind %d", w.abandoned, w.tAbandon, w.motorBehind);
        Check(w.abandoned && w.motorBehind, "a near-stalled motor, past the clamp: lost, and said why (calibration kept)", b);
    }

    std::printf("4. The motor lets go\n");
    {
        float worst = 0; int ab = 0;
        for (float end : {130.0f, 200.0f, 300.0f})
            for (unsigned seed = 1; seed <= 3; ++seed) {
                Shortfall sf; sf.endSec = end;
                const Out w = Night(true, 7.5f, 0.0f, sf, seed);
                ab += w.abandoned;
                if (!w.abandoned) worst = std::fmax(worst, w.peak);
            }
        std::snprintf(b, sizeof b, "abandoned %d of 9, worst peak %.0f\"", ab, worst);
        Check(ab == 0 && worst < 30.0f, "3.9 \"/s short, then none at once: no runaway the other way", b);
    }

    std::printf("5. A tube that lags its motor (fast_alt_band's plant)\n");
    {
        int abBefore = 0, abNow = 0, runs = 0, started = 0; float worstD = 0;
        for (float base : {5.5f, 8.0f, 12.0f})
            for (float sign : {1.0f, -1.0f})
                for (float Fs : {200.0f, 300.0f})
                    for (float kick : {0.0f, 10.0f})
                        for (unsigned seed = 1; seed <= 2; ++seed) {
                            StickSlip pl; pl.Fs = Fs;
                            const Out o = TubeLag(false, pl, sign * base, kick, seed);
                            const Out w = TubeLag(true,  pl, sign * base, kick, seed);
                            ++runs; abBefore += o.abandoned; abNow += w.abandoned;
                            if (w.maxFf > 0.0f) ++started;
                            if (!o.abandoned && !w.abandoned) worstD = std::fmax(worstD, std::fabs(w.rmsAfter - o.rmsAfter));
                        }
        std::snprintf(b, sizeof b, "abandoned before %d, now %d of %d; catch-up started in %d; rms moved %.2f\" at most",
                      abBefore, abNow, runs, started, worstD);
        Check(abNow <= abBefore && started == 0 && worstD < 0.01f, "the encoder follows the command: the catch-up stays out of it", b);
    }

    std::printf("6. The meridian\n");
    {
        Check(AltPreloadSign(7.5f, true, 5.2f, 5.0f) == 1, "rising, no reversal ahead: loaded upward", "");
        Check(AltPreloadSign(-9.6f, true, -9.6f, -9.7f) == -1, "falling: loaded downward", "");
        Check(AltPreloadSign(0.8f, true, 0.4f, -0.3f) == 0, "the rate changes sign within the minute: none", "");
        Check(AltPreloadSign(1.2f, true, -0.2f, -0.6f) == 0, "the hand control rising, the model falling, slow: none", "");
        Check(AltPreloadSign(12.5f, false, 0.0f, 0.0f) == 1, "no model: the hand control's direction", "");
        Check(AltPreloadSign(0.1f, false, 0.0f, 0.0f) == 0, "not turning: none", "");
        SlackTakeUp tu; tu.Start(20.0f, -1);
        float moved = 0.0f, fastest = 0.0f;
        for (int i = 0; i < 20; ++i) { const float v = tu.Step(0.25f, 30.0f); moved += v * 0.25f; fastest = std::fmax(fastest, std::fabs(v)); }
        std::snprintf(b, sizeof b, "moved %.2f\", fastest %.0f \"/s, done %d", moved, fastest, !tu.Active());
        Check(std::fabs(moved + 20.0f) < 1e-3f && fastest <= 30.0f + 1e-3f && !tu.Active(), "the take-up delivers exactly 20\" the new way at 30 \"/s", b);
        // Twelve nights each: the worst error in the four minutes after
        // the reversal, averaged. The take-up helps a little at every
        // slack tried; at 60" one night in twelve came out a few
        // arcseconds worse, so it is a modest help, not a cure.
        for (double slack : {20.0, 40.0, 60.0}) {
            float sum0 = 0, sum20 = 0; int ab0 = 0, ab20 = 0;
            for (unsigned seed = 1; seed <= 12; ++seed) {
                bool a0 = false, a20 = false;
                sum0 += Meridian(0.0f, slack, seed, &a0);
                sum20 += Meridian(20.0f, slack, seed, &a20);
                ab0 += a0; ab20 += a20;
            }
            std::snprintf(b, sizeof b, "%.0f\" slack: after the reversal %.1f\" -> %.1f\" on average; abandoned %d -> %d of 12",
                          slack, sum0 / 12.0f, sum20 / 12.0f, ab0, ab20);
            Check(ab0 == 0 && ab20 == 0 && sum20 < sum0, "slack taken up at the reversal: no worse on average, never lost", b);
        }
        // No slack at all: 20" of take-up pushes the tube 20" and the lock
        // pulls it back without a runaway.
        {
            float worst = 0; int ab = 0;
            for (unsigned seed = 1; seed <= 4; ++seed) { bool a = false; const float w = Meridian(20.0f, 0.0, seed, &a); ab += a; if (!a) worst = std::fmax(worst, w); }
            std::snprintf(b, sizeof b, "abandoned %d of 4, worst %.1f\"", ab, worst);
            Check(ab == 0 && worst < 30.0f, "no slack: the take-up overshoots and is pulled back", b);
        }
    }

    std::printf("7. SearchWiden\n");
    {
        SearchWiden w;
        bool fired = false;
        for (double t = 0.0; t < 9.9; t += 0.5) fired = fired || w.Decide(t, true, false, true, false, false);
        Check(!fired, "under 10 s of nothing: the frame stays", "");
        Check(w.Decide(10.0, true, false, true, false, false), "10 s of nothing in a small frame: open the full sensor", "");
        Check(!w.Decide(30.0, true, false, true, false, false), "once per search", "");
        w.Decide(31.0, false, false, true, false, false);
        bool again = false;
        for (double t = 32.0; t < 43.0; t += 0.5) again = again || w.Decide(t, true, false, true, false, false);
        Check(again, "a new search may widen again", "");
        SearchWiden r; bool any = false;
        for (double t = 0.0; t < 60.0; t += 0.5) any = any || r.Decide(t, true, false, true, true, false);
        Check(!any, "never while recording", "");
        SearchWiden l; any = false;
        for (double t = 0.0; t < 60.0; t += 0.5) any = any || l.Decide(t, true, false, true, false, true);
        Check(!any, "never while LOCATE owns the frame", "");
        SearchWiden f; any = false;
        for (double t = 0.0; t < 60.0; t += 0.5) any = any || f.Decide(t, true, false, false, false, false);
        Check(!any, "already the full sensor: nothing to do", "");
        SearchWiden g; any = false;
        for (double t = 0.0; t < 60.0; t += 0.5) any = any || g.Decide(t, true, std::fmod(t, 8.0) < 0.5, true, false, false);
        Check(!any, "the planet seen now and then: the 10 s start again each time", "");
        // CI on 062e3c8 (the view-layout scenario): the search began on the
        // full frame after a GoTo and the owner pressed 640; the widen undid
        // their choice 10 s later. A frame changed by hand is theirs.
        SearchWiden h; any = false;
        for (double t = 0.0; t < 60.0; t += 0.5) any = any || h.Decide(t, true, false, t >= 5.0, false, false, t < 5.0 ? 1 : 2);
        Check(!any, "a frame made small by hand during the search: left alone", "");
        SearchWiden k; any = false;
        for (double t = 0.0; t < 20.0; t += 0.5) any = any || k.Decide(t, true, false, true, false, false, 7);
        Check(any, "a small frame the search began in: widened", "");
    }

    std::printf("8. The fold on a calm lock with ordinary seeing\n");
    {
        // The 03:32-03:40 lock: errors with a median of about 1.3" and a
        // peak of 4-7" in every 20 s, the integral holding the model's
        // +2.3 "/s. The fold (GuideLaw.h FoldIntegralIntoBase) judged by
        // the raw error, then by the error smoothed over 10 s.
        int foldsRaw = 0, foldsEma = 0; float tFirst = -1.0f;
        for (int mode = 0; mode < 2; ++mode) {
            std::mt19937 rng(7);
            std::normal_distribution<float> n(0.0f, 1.0f);
            float base = 5.17f, integ = 2.33f, ema = 1e9f;
            RateFoldState fs;
            for (float t = 0.0f; t < 480.0f; t += 0.25f) {
                const float e = std::fabs(n(rng)) * 1.6f + (std::fmod(t, 20.0f) < 0.25f ? 4.0f : 0.0f);
                ema = ema > 1e8f ? e : ema + (e - ema) * (0.25f / 10.0f);
                if (FoldIntegralIntoBase(mode ? ema : e, true, 0.25f, base, integ, fs)) {
                    if (mode) { ++foldsEma; if (tFirst < 0.0f) tFirst = t; } else ++foldsRaw;
                }
            }
            if (mode) {
                std::snprintf(b, sizeof b, "raw: %d folds in 8 min; smoothed: %d, the first at %.0f s, base now %.2f",
                              foldsRaw, foldsEma, tFirst, base);
                Check(foldsRaw == 0 && foldsEma >= 1 && tFirst < 120.0f && std::fabs(base - 7.5f) < 0.01f,
                      "the model's 2.3 \"/s moves into the base within two minutes", b);
            }
        }
    }

    std::printf("9. The relock after an abandon that kept its calibration\n");
    {
        RelockState r;
        RelockInputs in; in.searching = true; in.planetSeen = true; in.recording = true;
        r.OnAbandon(0.0, true);
        in.now = 1.0;
        Check(r.Decide(in) == RelockStep::Wait, "1 s after: waits for the hand-back to settle", "");
        in.now = 2.5;
        const RelockStep st = r.Decide(in);
        Check(st == RelockStep::Resume && r.tries == 1, "2.5 s after, a run recording: resumes on the kept calibration (try 1)", RelockStepName(st));
        Check(r.Decide(in) == RelockStep::Idle, "once", "");
        RelockState f; f.OnAbandon(0.0, true);
        in.now = 3.0;
        f.Decide(in);
        f.OnResumeFailed();
        in.now = 10.0;
        Check(f.Decide(in) == RelockStep::Wait, "the resume failed: the ordinary wait, for the run to end", "");
        in.recording = false; in.now = 25.0;
        Check(f.Decide(in) == RelockStep::Go && f.tries == 2, "then a calibrated relock, as before (try 2)", "");
        RelockState g; g.OnAbandon(0.0, true);
        RelockInputs gi; gi.searching = true; gi.planetSeen = false; gi.now = 30.0;
        Check(g.Decide(gi) == RelockStep::Wait, "the planet not in the frame: waits (the frame widens meanwhile)", "");
        gi.planetSeen = true; gi.altRateAs = 1.0;
        Check(g.Decide(gi) == RelockStep::Resume, "seen again, even at a slow altitude rate: resumes (nothing to calibrate)", "");
    }

    std::printf("10. Calibration takes up the slack until the planet moves\n");
    {
        // 2026-12-21 19:05: 15" pushes at 0.2"/px are due 75 px each.
        CalSlackTakeUp t;
        Check(t.Feed(4.0f, 75.0f), "push 1 moved 4 of 75 px: still in the slack, push again");
        Check(t.Feed(9.0f, 75.0f), "push 2 moved 9 px: push again");
        Check(!t.Feed(48.0f, 75.0f) && t.engaged && t.pushes == 3 && t.spentAs == 45.0f,
              "push 3 moved 48 px (64%): engaged after 45\" (the old fixed 30\" stopped short)");
        CalSlackTakeUp s;
        Check(!s.Feed(70.0f, 75.0f) && s.engaged && s.pushes == 1, "engaged at once: one push, as before");
        CalSlackTakeUp c;
        int n = 0;
        while (c.Feed(1.0f, 75.0f)) ++n;
        Check(!c.engaged && c.spentAs <= c.capAs && c.pushes == 8, "never moves: stops at the 120\" cap (8 pushes)");
        CalSlackTakeUp z; z.capAs = z.pushAs;
        Check(!z.Feed(0.0f, 0.0f) && z.pushes == 1, "no plate scale: one push, as before");
    }

    std::printf(g_fail ? "FAILED: %d\n" : "all passed\n", g_fail);
    return g_fail ? 1 : 0;
}
