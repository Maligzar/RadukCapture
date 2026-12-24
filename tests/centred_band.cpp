// centred_band: the altitude band applies once the planet is centred, not
// only once LOCKED (Phase 219.0, from the sky night of 2026-12-19).
//
// 20:08-20:15:46 that night: Saturn at 53 deg, the altitude rate -6.2 "/s,
// centred again and again but left in CENTERING for seven minutes, so the
// full centring law ran with no fast band (GuideLaw.h fastBandFrac). In
// the last 12 s the correction climbed to -23.7 "/s while the altitude
// error grew to -27.9": the tube was not following and the motor wound
// the gear train up; the runaway watch abandoned at 164 px.
//
// Sections: when the band is on; the night's own cycles through the law,
// without and with it; the 2026-12-06 stick-slip plant (tests/alt_lag.cpp)
// made gentle (the night's +-6" swings) with one tight spot in the gears
// (the 20:15 stall), under the centring law, 0.5 s loop and two seconds of
// image delay: abandons without the band against with it; and a fresh
// GoTo's 250" before the planet is centred, as before.
#include "core/GuideLaw.h"

#include <cmath>
#include <cstdio>
#include <random>
#include <string>

using namespace raduk::core;

static int g_fail = 0;
static void Check(bool ok, const char* what, const std::string& got = "") {
    std::printf("  [%s] %-68s %s\n", ok ? "PASS" : "FAIL", what, got.c_str());
    if (!ok) ++g_fail;
}

// The plant of tests/alt_lag.cpp and tests/fast_alt_band.cpp: a spring
// between motor and tube, friction higher at rest than moving. Here with
// a tight spot: from tightFrom to tightTo (plant seconds) the static
// friction is tightFs.
struct StickSlip {
    double K = 4.0, Fs = 160.0, Fk = 140.0, vs = 3.0, C = 4.0;
    double tightFrom = -1, tightTo = -1, tightFs = 0;
    double m = 0, g = 0, x = 0, v = 0, clock = 0; bool stuck = true;
    void Step(double cmd, double T) {
        const double h = 0.001;
        for (double t = 0; t < T - 1e-9; t += h) {
            clock += h;
            const double fs = (clock >= tightFrom && clock < tightTo) ? tightFs : Fs;
            m += cmd * h;
            g = m;
            const double f = K * (g - x);
            if (stuck) { if (std::fabs(f) > fs) { stuck = false; v = 0; } else continue; }
            const double s = v > 0 ? 1 : (v < 0 ? -1 : (f > 0 ? 1 : -1));
            const double fr = s * (Fk + (fs - Fk) * std::exp(-std::fabs(v) / vs));
            const double nv = v + (f - fr - C * v) * h;
            if (((v > 0 && nv <= 0) || (v < 0 && nv >= 0)) && std::fabs(f) <= fs) { v = 0; stuck = true; continue; }
            v = nv; x += v * h;
        }
    }
};

struct Rigid {
    double x = 0;
    void Step(double cmd, double T) { x += cmd * T; }
};

struct R { bool abandoned; float rms, peak, settleSec; };

// `minutes` of control on an altitude axis at `base` "/s; start: the
// planet's offset ("). The error reaches the law `delaySec` late with 1"
// of seeing. Abandoned as the app does: the error past its best by 120 px
// (24.4" at 0.2035 "/px) for 6 checks in a row.
template <class Plant>
static R Sim(const GuideLawParams& gp, Plant plant, float base, float start, float minutes, float dt,
             float delaySec, unsigned seed) {
    std::mt19937 rng(seed);
    std::normal_distribution<float> seeing(0.0f, 1.0f);
    GuideAxisState st;
    for (int i = 0; i < 400; ++i) plant.Step(base, 0.05);   // tracking already (20 s)
    double target = plant.x + start;
    const int delaySteps = (int)std::lround(delaySec / dt);
    float hist[64] = {}; int hi = 0; float meas = start, best = 1e9f; int over = 0;
    double sum = 0; int n = 0; float peak = 0, settle = -1.0f;
    for (float t = 0; t < minutes * 60.0f; t += dt) {
        const float c = GuideAxisStep(meas, base, dt, gp, st);
        plant.Step(base + c, dt);
        target += base * dt;
        hist[hi % 64] = (float)(target - plant.x) + seeing(rng); ++hi;
        meas = hi > delaySteps ? hist[(hi - 1 - delaySteps) % 64] : start;
        const float e = std::fabs(meas);
        if (settle < 0.0f && e < 3.0f) settle = t;
        if (e < best) best = e;
        if (e > best + 24.4f) { if (++over >= 6) return { true, 0, 0, settle }; }
        else over = 0;
        if (t > 30.0f) { sum += meas * meas; ++n; peak = std::fmax(peak, e); }
    }
    return { false, n ? (float)std::sqrt(sum / n) : 0.0f, peak, settle };
}

// The centring law as CentroidTracker sets it (GUIDE_KP, no dead band
// before LOCKED), with the band or without.
static GuideLawParams Centring(bool band) {
    GuideLawParams p;
    p.kp = 0.5f; p.ki = 0.05f; p.maxCorr = 30.0f; p.maxInteg = 15.0f;
    p.slowDeadbandAs = 0.0f;
    p.fastBandFrac = band ? 0.5f : 0.0f;   // GUIDE_ALT_FAST_BAND
    return p;
}

int main() {
    char b[200];
    std::printf("When the band is on\n");
    {
        Check(AltFastBandOn(true, false, false), "LOCKED: on, as before", "");
        Check(!AltFastBandOn(false, true, false), "centring a fresh GoTo (not yet centred): off, the full 30 \"/s", "");
        Check(AltFastBandOn(false, true, true), "centring once the planet has been centred: on", "");
        Check(!AltFastBandOn(false, false, true), "neither (calibrating, searching): off", "");
    }

    std::printf("The night's cycles, 20:15:33-45 (base -6.24 \"/s, integral -1.0)\n");
    {
        const float errs[] = { -2.5f, -7.5f, -16.3f, -27.9f };
        float worstOff = 0.0f, worstOn = 0.0f;
        GuideAxisState s0, s1; s0.integ = s1.integ = -1.0f;
        for (float e : errs) {
            worstOff = std::fmin(worstOff, GuideAxisStep(e, -6.24f, 2.0f, Centring(false), s0));
            worstOn  = std::fmin(worstOn,  GuideAxisStep(e, -6.24f, 2.0f, Centring(true), s1));
        }
        std::snprintf(b, sizeof b, "without the band down to %+.1f \"/s, with it %+.1f", worstOff, worstOn);
        Check(worstOff < -12.0f, "without the band the correction ran to several times the rate", b);
        Check(worstOn >= -3.12f - 1e-3f, "with it, at most half the rate harder (3.12 \"/s)", b);
    }

    std::printf("A gear train with one tight spot, under the centring law (0.5 s loop, 2 s delay)\n");
    int offAll = 0, onAll = 0, runs = 0, offSoft = 0, onSoft = 0;
    {
        // The plant without its tight spot swings a few arcseconds, as the
        // night did for seven minutes before 20:15:33.
        {
            int ab = 0; float rms = 0;
            for (unsigned seed = 1; seed <= 20; ++seed) {
                const R r = Sim(Centring(false), StickSlip{}, -6.2f, 0.0f, 5.0f, 0.5f, 2.0f, seed);
                if (r.abandoned) ++ab; else rms = std::fmax(rms, r.rms);
            }
            std::snprintf(b, sizeof b, "abandoned %d of 20, rms up to %.1f\"", ab, rms);
            Check(ab == 0 && rms < 10.0f, "the gentle tube alone is held, swinging a few arcseconds", b);
        }
        for (float base : { -6.2f, 8.0f }) {
            for (double tightFs : { 200.0, 250.0, 300.0, 400.0 }) {
                for (double dur : { 4.0, 8.0, 15.0 }) {
                    int off = 0, on = 0;
                    const bool stiffest = tightFs >= 400.0 && dur >= 8.0;   // lost with or without
                    for (unsigned seed = 1; seed <= 10; ++seed) {
                        StickSlip pl; pl.tightFrom = 80.0; pl.tightTo = 80.0 + dur; pl.tightFs = tightFs;
                        off += Sim(Centring(false), pl, base, 0.0f, 3.0f, 0.5f, 2.0f, seed).abandoned ? 1 : 0;
                        on  += Sim(Centring(true),  pl, base, 0.0f, 3.0f, 0.5f, 2.0f, seed).abandoned ? 1 : 0;
                        runs += 1;
                    }
                    offAll += off; onAll += on;
                    if (!stiffest) { offSoft += off; onSoft += on; }
                    std::printf("    base %+5.1f, tight spot %3.0f for %4.1f s: abandoned %2d -> %2d of 10\n",
                                base, tightFs, dur, off, on);
                    if (on > off) {
                        std::snprintf(b, sizeof b, "base %+.1f, tight %.0f for %.0f s: %d -> %d", base, tightFs, dur, off, on);
                        Check(false, "never more abandons with the band", b);
                    }
                }
            }
        }
        std::snprintf(b, sizeof b, "%d -> %d of %d", offAll, onAll, runs);
        Check(onAll * 3 <= offAll, "two thirds of the abandons are gone", b);
        std::snprintf(b, sizeof b, "%d -> %d", offSoft, onSoft);
        Check(onSoft == 0 && offSoft > 0, "none at all outside the stiffest, longest stalls (400 for 8 s or more)", b);
    }

    std::printf("A fresh GoTo, before the planet is centred\n");
    {
        const R r = Sim(Centring(false), Rigid{}, -6.2f, 250.0f, 2.0f, 0.5f, 2.0f, 1);
        std::snprintf(b, sizeof b, "within 3\" after %.1f s", r.settleSec);
        Check(!r.abandoned && r.settleSec > 0.0f && r.settleSec < 60.0f, "250\" pulled in at the full rate", b);
        const R slow = Sim(Centring(true), Rigid{}, -6.2f, 250.0f, 2.0f, 0.5f, 2.0f, 1);
        std::snprintf(b, sizeof b, "with the band it would take %.1f s", slow.settleSec);
        Check(slow.settleSec > r.settleSec * 1.4f, "which is why the band waits for the first centring", b);
    }

    std::printf("%s\n", g_fail ? "FAILURES" : "ALL PASS");
    return g_fail ? 1 : 0;
}
