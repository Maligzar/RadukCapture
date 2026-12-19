// fast_alt_band: the altitude correction held near the rate on a fast
// axis (2026-12-19, from the sky night of 2026-12-17).
//
// 05:24-06:13 that night: Jupiter past its meridian, 67 deg falling to 60,
// the altitude rate -6 to -10 "/s. The lock was lost nine times, each the
// same way: a few arcseconds of altitude error, a correction growing with
// it, the error growing faster. In five the command sat on the
// never-reverse floor (1 "/s against a base of -7 to -10) while the planet
// ran away at 12-29 "/s; in three it reached 2-2.6 times the base and the
// planet ran the other way. The tube was not following the motor.
//
// Three parts. The law at one step: a fast axis's correction stays within
// half the base either way, a slow axis is as before, and with the band
// off the law is the law before. The night's own numbers at 06:06. And the
// 2026-12-06 stick-slip tube (tests/alt_lag.cpp), now at fast rates, with
// the app's 0.25 s loop and two seconds of image delay: abandoned in about
// a fifth of runs before, none now. It still swings (about 15" rms at
// worst): that is the tube, which no law removes; the band keeps the lock.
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

// The plant of tests/alt_lag.cpp, unchanged: a spring between motor and
// tube, friction higher at rest than moving.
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


struct R { bool abandoned; float rms, peak; };
// Fifteen minutes LOCKED on an altitude axis at `base` "/s. The planet's
// true rate is base + rateErr (a model a little off). The error reaches the
// law two seconds late (eight 0.25 s steps) with 1" of seeing; `kick` jumps
// the planet at one minute. Abandoned as the app does: the error past its
// best by 120 px (24.4" at 0.2035 "/px) for 6 of its 0.5 s checks.
static R Sim(GuideLawParams p, StickSlip plant, float base, float rateErr, float kick, unsigned seed) {
    p.kp = 0.3f;                 // GUIDE_KP_LOCKED
    std::mt19937 rng(seed);
    std::normal_distribution<float> seeing(0.0f, 1.0f);
    GuideAxisState st;
    for (int i = 0; i < 400; ++i) plant.Step(base + rateErr, 0.05);   // tracking already
    double target = plant.x;
    float hist[32] = {}; int hi = 0; float meas = 0, best = 1e9f; int over = 0;
    double sum = 0; int n = 0; float peak = 0;
    const float dt = 0.25f;
    for (float t = 0; t < 900.0f; t += dt) {
        const float c = GuideAxisStep(meas, base, dt, p, st);
        plant.Step(base + c, dt);
        target += (base + rateErr) * dt;
        if (kick != 0.0f && std::fabs(t - 60.0f) < 1e-3f) target += kick;
        hist[hi % 32] = (float)(target - plant.x) + seeing(rng); ++hi;
        meas = hi > 8 ? hist[(hi - 9) % 32] : 0.0f;
        const float e = std::fabs(meas);
        if (t > 20.0f) {
            if (e < best) best = e;
            if (e > best + 24.4f) { if (++over >= 12) return { true, 0, 0 }; }
            else over = 0;
        }
        if (t > 60.0f) { sum += meas * meas; ++n; peak = std::fmax(peak, e); }
    }
    return { false, (float)std::sqrt(sum / n), peak };
}

int main() {
    char b[160];
    std::printf("The law at one step\n");
    {
        GuideLawParams p; p.kp = 0.3f; p.fastBandFrac = 0.5f;
        GuideAxisState s1; s1.integ = 0.45f;
        const float up = GuideAxisStep(23.7f, -9.64f, 0.25f, p, s1);
        std::snprintf(b, sizeof b, "correction %+.2f, command %.2f \"/s", up, -9.64f + up);
        Check(up <= 4.82f + 1e-4f && -9.64f + up <= -4.82f + 1e-4f, "base -9.64, error +23.7\": the motor stays at half its rate or more", b);
        GuideAxisState s2;
        const float dn = GuideAxisStep(-26.5f, -9.94f, 0.25f, p, s2);
        std::snprintf(b, sizeof b, "correction %+.2f, command %.2f \"/s", dn, -9.94f + dn);
        Check(dn >= -4.97f - 1e-4f, "base -9.94, error -26.5\": at most one and a half times its rate", b);
        GuideAxisState s3;
        const float pos = GuideAxisStep(-30.0f, 8.0f, 0.25f, p, s3);
        Check(pos >= -4.0f - 1e-4f, "a rising axis is held the same way", std::to_string(pos));
        GuideAxisState s4; GuideLawParams q = p;
        const float slow = GuideAxisStep(20.0f, 2.0f, 0.25f, q, s4);
        GuideLawParams q0 = q; q0.fastBandFrac = 0.0f; GuideAxisState s5;
        const float slow0 = GuideAxisStep(20.0f, 2.0f, 0.25f, q0, s5);
        Check(slow == slow0, "a slow axis (under 5 \"/s) is as before", std::to_string(slow));
        GuideAxisState s6; GuideLawParams off; off.kp = 0.3f; GuideAxisState s7; GuideLawParams off2 = off; off2.fastBandFrac = 0.0f;
        bool same = true;
        for (float e : {3.0f, 12.0f, 40.0f, -40.0f, -3.0f, 0.0f})
            same = same && GuideAxisStep(e, -9.0f, 0.25f, off, s6) == GuideAxisStep(e, -9.0f, 0.25f, off2, s7);
        Check(same, "with the band off, the law before", "");
    }

    std::printf("The night's own numbers, 06:06:39-45 (base -9.64, integral +0.45)\n");
    {
        // The errors the log shows, two seconds apart, fed every 0.25 s.
        const float errs[] = { 4.9f, 13.1f, 23.7f, 47.7f };
        for (int band = 0; band <= 1; ++band) {
            GuideLawParams p; p.kp = 0.3f; p.fastBandFrac = band ? 0.5f : 0.0f;
            GuideAxisState st; st.integ = 0.45f;
            float slowest = -9.64f;
            for (float e : errs)
                for (int k = 0; k < 8; ++k) {
                    const float c = GuideAxisStep(e, -9.64f, 0.25f, p, st);
                    slowest = std::fmax(slowest, -9.64f + c);
                }
            std::snprintf(b, sizeof b, "slowest command %.2f \"/s", slowest);
            if (!band) Check(slowest > -1.01f, "before: the motor went down to the 1 \"/s floor, as logged", b);
            else       Check(slowest <= -4.81f, "now: it never turns slower than 4.82 \"/s", b);
        }
    }

    std::printf("The stick-slip tube at fast rates (2026-12-06 plant, 2026-12-17 rates)\n");
    {
        GuideLawParams before; GuideLawParams now; now.fastBandFrac = 0.5f;
        int abBefore = 0, abNow = 0, runs = 0; float worstNow = 0, peakNow = 0;
        for (float base : {5.5f, 7.0f, 8.0f, 10.0f, 12.0f, 16.0f})
            for (float sign : {1.0f, -1.0f})
                for (float Fs : {200.0f, 240.0f, 300.0f})
                    for (float kick : {0.0f, 10.0f, -10.0f})
                        for (unsigned seed = 1; seed <= 2; ++seed) {
                            StickSlip pl; pl.Fs = Fs;
                            const R o = Sim(before, pl, sign * base, 0.0f, kick, seed);
                            const R w = Sim(now,    pl, sign * base, 0.0f, kick, seed);
                            ++runs; abBefore += o.abandoned; abNow += w.abandoned;
                            if (!w.abandoned) { worstNow = std::fmax(worstNow, w.rms); peakNow = std::fmax(peakNow, w.peak); }
                        }
        std::snprintf(b, sizeof b, "abandoned before %d of %d, now %d; now worst %.1f\" rms, peak %.0f\"",
                      abBefore, runs, abNow, worstNow, peakNow);
        Check(abBefore >= runs / 8 && abNow == 0 && peakNow < 45.0f, "stick-slip at 5.5-16 \"/s either way: abandoned before, held now", b);
    }
    {
        // A tube that follows its motor: the band costs nothing.
        GuideLawParams now; now.fastBandFrac = 0.5f;
        float worst = 0;
        for (float base : {5.5f, 9.6f, 16.0f})
            for (float kick : {0.0f, 20.0f, -20.0f})
                for (unsigned seed = 1; seed <= 2; ++seed) {
                    StickSlip ideal; ideal.Fs = 0; ideal.Fk = 0; ideal.C = 0;
                    const R w = Sim(now, ideal, -base, 0.0f, kick, seed);
                    worst = std::fmax(worst, w.abandoned ? 99.0f : w.rms);
                }
        std::snprintf(b, sizeof b, "worst %.1f\" rms", worst);
        Check(worst < 2.5f, "a tube that follows its motor: still held to seeing", b);
    }
    {
        // A model off by 3.3 "/s, as the integral held at 06:13: absorbed
        // within the band.
        GuideLawParams now; now.fastBandFrac = 0.5f;
        float worst = 0;
        for (float off : {3.3f, -3.3f})
            for (unsigned seed = 1; seed <= 2; ++seed) {
                StickSlip ideal; ideal.Fs = 0; ideal.Fk = 0; ideal.C = 0;
                const R w = Sim(now, ideal, -9.9f, off, 0.0f, seed);
                worst = std::fmax(worst, w.abandoned ? 99.0f : w.rms);
            }
        std::snprintf(b, sizeof b, "worst %.1f\" rms", worst);
        Check(worst < 2.0f, "a rate 3.3 \"/s off the model: the integral takes it", b);
    }

    std::printf(g_fail ? "FAILED: %d\n" : "all passed\n", g_fail);
    return g_fail ? 1 : 0;
}
