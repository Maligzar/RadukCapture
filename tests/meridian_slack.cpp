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
#include "core/RelockPolicy.h"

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

// 2026-12-12, 04:53-04:56 (Phase 202.1): Jupiter at its meridian. The
// planet needed a held +1.9 "/s on altitude with the model's rate near 0
// (falling to -0.5 over four minutes), the calibration measured no lag,
// and after a jump the altitude error swung every 40 s or so and grew
// until the abandon. Here the tube trails what the motor's side of the
// slack does by tubeLagSec (first order), the command is sent in the
// mount's 0.25 "/s steps, and the tube jumps kickAs at 120 s.
static R SimLag(GuideLawParams p, float slackAs, float gainInflate, unsigned seed, float tubeLagSec,
                bool skyReversal, float kickAs) {
    p.kp = 0.3f;
    std::mt19937 rng(seed);
    std::normal_distribution<float> seeing(0.0f, 1.0f);
    const float held = skyReversal ? 0.0f : 1.85f;
    GuideAxisState st; st.integ = held;
    double target = 0, motor = 0, side = -slackAs * 0.5, tube = side;
    const float dt = 0.5f, seconds = skyReversal ? 1500.0f : 900.0f;
    const int delay = 4;
    float hist[16] = {}; int hi = 0; float measured = 0, sum = 0, peak = 0; int n = 0;
    for (float t = 0; t < seconds; t += dt) {
        const float rate = skyReversal ? 1.9f - t * (3.8f / seconds) : 0.08f - t * (0.58f / 240.0f);
        const float corr = GuideAxisStep(measured * gainInflate, rate, dt, p, st);
        motor += std::round((rate + corr) / 0.25f) * 0.25f * dt;
        if (motor - side > slackAs * 0.5) side = motor - slackAs * 0.5;
        if (side - motor > slackAs * 0.5) side = motor + slackAs * 0.5;
        tube += tubeLagSec > 0.0f ? (side - tube) * dt / tubeLagSec : side - tube;
        if (kickAs != 0.0f && std::fabs(t - 120.0f) < 0.01f) { tube += kickAs; side += kickAs; motor += kickAs; }
        target += (rate + held) * dt;
        hist[hi % 16] = (float)(target - tube) + seeing(rng); ++hi;
        measured = hi > delay ? hist[(hi - 1 - delay) % 16] : 0.0f;
        if (t > 60.0f) { sum += measured * measured; ++n; peak = std::fmax(peak, std::fabs(measured)); }
    }
    return { std::sqrt(sum / n), peak };
}

static void TrailingTube() {
    std::printf("A tube that trails its motor, and a held rate (2026-12-12, Phase 202.1)\n");
    char b[160];
    const GuideLawParams now;
    GuideLawParams before = now; before.swingHalves = 0; before.mwRateGain = 0.0f;
    // At worst over slack 10-40" and a calibration right or 1.5 times
    // small. The abandon is 155 px, 31.5" at 0.2035 "/px; once a swing is caught
    // the runaway watch allows twice the growth, as with a measured lag.
    for (int sky = 0; sky <= 1; ++sky) {
        for (float lag : {3.0f, 6.0f}) {
            float worstOld = 0, worstNew = 0, peakNew = 0;
            for (float slack : {10.0f, 20.0f, 40.0f})
                for (float g : {1.0f, 1.5f})
                    for (unsigned seed = 1; seed <= 2; ++seed) {
                        const R o = SimLag(before, slack, g, seed, lag, sky, sky ? 0.0f : -8.0f);
                        const R w = SimLag(now, slack, g, seed, lag, sky, sky ? 0.0f : -8.0f);
                        worstOld = std::fmax(worstOld, o.rms);
                        worstNew = std::fmax(worstNew, w.rms); peakNew = std::fmax(peakNew, w.peak);
                    }
            std::snprintf(b, sizeof b, "before %.0f\" rms, now %.1f\" rms, peak %.0f\", at worst", worstOld, worstNew, peakNew);
            std::string what = std::string(sky ? "12-06 sky reversal" : "12-12 held rate") + ", tube " +
                               std::to_string((int)lag) + " s behind: swings before, held now";
            Check(worstOld > 30.0f && worstNew < 4.0f && peakNew < 31.5f, what.c_str(), b);
        }
    }
    {
        // Longer lags: held in the end, but the swing can grow past the
        // plain abandon before it is caught (the doubled allowance holds it).
        float worst = 0, peak = 0;
        for (float slack : {10.0f, 20.0f, 40.0f})
            for (unsigned seed = 1; seed <= 2; ++seed) {
                const R w = SimLag(now, slack, 1.0f, seed, 8.0f, false, -8.0f);
                worst = std::fmax(worst, w.rms); peak = std::fmax(peak, w.peak);
            }
        std::snprintf(b, sizeof b, "rms %.1f\", peak %.0f\"", worst, peak);
        Check(worst < 6.0f && peak < 49.0f, "tube 8 s behind: held, inside the doubled runaway allowance", b);
    }
    {
        // No tube lag: the continuous law did fine and still does.
        float worst = 0;
        for (float slack : {10.0f, 20.0f, 40.0f})
            for (unsigned seed = 1; seed <= 2; ++seed)
                worst = std::fmax(worst, SimLag(now, slack, 1.0f, seed, 0.0f, false, -8.0f).rms);
        std::snprintf(b, sizeof b, "rms %.1f\"", worst);
        Check(worst < 4.0f, "no tube lag, the held rate and a jump: still held", b);
    }
    {
        // Under swingMinAs nothing is caught: exactly the law before.
        GuideAxisState s1, s2;
        bool same = true;
        for (int i = 0; i < 400; ++i) {
            const float e = 4.5f * std::sin(i * 0.08f);
            if (GuideAxisStep(e, 0.3f, 0.5f, now, s1) != GuideAxisStep(e, 0.3f, 0.5f, before, s2)) same = false;
        }
        Check(same && !s1.swingCaught, "a swing under 5\" each way: never caught, the law before");
        // Out past 5" one way, the other, and back, each within 40 s: caught,
        // and the integral goes back to its calm value.
        GuideAxisState st;
        for (int i = 0; i < 40; ++i) GuideAxisStep(0.5f, 0.3f, 0.5f, now, st);   // 20 s calm
        st.integ = 1.9f;
        for (int i = 0; i < 30; ++i) GuideAxisStep(0.5f, 0.3f, 0.5f, now, st);   // calm with the rate
        const float calm = st.integ;
        for (float e : {6.0f, 6.0f, -7.0f, -7.0f}) for (int i = 0; i < 20; ++i) GuideAxisStep(e, 0.3f, 0.5f, now, st);
        const bool notYet = !st.swingCaught;
        for (int i = 0; i < 4; ++i) GuideAxisStep(8.0f, 0.3f, 0.5f, now, st);
        std::snprintf(b, sizeof b, "integral %.2f, calm %.2f", st.integ, calm);
        Check(notYet && st.swingCaught && std::fabs(st.integ - calm) < 0.2f,
              "+6, -7, +8 within 40 s each: caught on the third, integral back to calm", b);
        // A fast axis clears it.
        GuideAxisStep(1.0f, 40.0f, 0.5f, now, st);
        Check(!st.swingCaught, "and the axis turning fast clears it");
    }
}

// Phase 202.2: after the abandon (04:56:41), lock again by itself.
static void Relock() {
    std::printf("Locking again after a hand-back (2026-12-12, Phase 202.2)\n");
    RelockState r;
    RelockInputs in; in.searching = true; in.planetSeen = true;
    in.now = 100.0;
    Check(r.Decide(in) == RelockStep::Idle, "nothing abandoned: idle");
    r.OnAbandon(100.0);
    in.now = 110.0;
    Check(r.Decide(in) == RelockStep::Wait, "10 s after the abandon: waits for the hand control to settle");
    in.now = 125.0; in.recording = true;
    Check(r.Decide(in) == RelockStep::Wait, "a run recording: waits (a calibration moves the mount)");
    in.recording = false; in.slewing = true;
    Check(r.Decide(in) == RelockStep::Wait, "a GoTo moving: waits");
    Check(GoToInFlight(120.0, 0.0, 125.0), "a GoTo started 5 s ago and not arrived counts as moving");
    Check(!GoToInFlight(120.0, 124.0, 125.0), "a GoTo that has arrived does not");
    Check(!GoToInFlight(120.0, 0.0, 120.0 + kGoToMaxSec), "a GoTo that never reports arrival stops counting after kGoToMaxSec");
    in.slewing = false; in.planetSeen = false;
    Check(r.Decide(in) == RelockStep::Wait, "the planet not seen: waits");
    in.planetSeen = true;
    Check(r.Decide(in) == RelockStep::Go && r.tries == 1, "then goes, once (try 1)");
    Check(r.Decide(in) == RelockStep::Idle, "and does not go twice for one abandon");
    // Lost again 5 minutes later: one more try.
    r.OnAbandon(425.0); in.now = 450.0;
    Check(r.Decide(in) == RelockStep::Go && r.tries == 2, "lost again 5 minutes later: try 2");
    // A third abandon inside 20 minutes: given up, once.
    r.OnAbandon(700.0); in.now = 730.0;
    Check(r.Decide(in) == RelockStep::GiveUp, "a third loss inside 20 minutes: left to PLANET LOCK");
    Check(r.Decide(in) == RelockStep::Idle, "said once");
    // After the window, it tries again.
    r.OnAbandon(1400.0); in.now = 1425.0;
    Check(r.Decide(in) == RelockStep::Go && r.tries == 1, "21 minutes on: the count starts again");
    // STOP, PLANET LOCK or a GoTo's own lock takes it out of SEARCHING: the wait ends.
    r.OnAbandon(2000.0); in.now = 2005.0; in.searching = false;
    Check(r.Decide(in) == RelockStep::Idle && !r.pending, "the tracker taken out of SEARCHING: no try");

    // 2026-12-12, 05:07: Jupiter's altitude rate was -1.14 "/s at the meridian and calibration failed
    // in the gears' slack. A relock waits for the altitude axis to speed up, and the wait costs no try.
    Check(kRelockMinAltRateAs == (double)GuideLawParams{}.reverseGuardMinBase,
          "the altitude wait uses the guide law's own slow-axis line");
    RelockState s;
    RelockInputs si; si.searching = true; si.planetSeen = true; si.altRateAs = 1.14;
    s.OnAbandon(3000.0); si.now = 3025.0;
    Check(s.Decide(si) == RelockStep::SlowAlt && s.tries == 0, "1.14 \"/s at the meridian: says it waits, no try");
    si.now = 3600.0;
    Check(s.Decide(si) == RelockStep::Wait && s.pending, "still slow ten minutes on: waits quietly");
    si.altRateAs = 5.2; si.now = 4800.0;
    Check(s.Decide(si) == RelockStep::Go && s.tries == 1, "the axis past 5 \"/s: goes (try 1)");
    si.altRateAs = kRelockRateUnknown; s.OnAbandon(5000.0); si.now = 5025.0;
    Check(s.Decide(si) == RelockStep::Go, "no sky model or mount position: no altitude wait, as before");
    si.altRateAs = 0.5; s.OnAbandon(6000.0); si.now = 6010.0;
    Check(s.Decide(si) == RelockStep::Wait, "the settle wait comes first");
    si.now = 6025.0;
    Check(s.Decide(si) == RelockStep::SlowAlt, "then the altitude wait is said, once per abandon");
}

int main() {
    TrailingTube();
    Relock();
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
        // 2026-12-12 (Phase 202.1): this one the swing watch now catches,
        // so the repair below is no longer all that stands between it and
        // an abandon; it is still made, because a right calibration is
        // what CENTERING steers by.
        GuideLawParams before = now; before.swingHalves = 0; before.mwRateGain = 0.0f;
        const R a = Sim(before, 20.0f, 2.3f, 1), c = Sim(now, 20.0f, 2.3f, 1);
        std::snprintf(b, sizeof b, "before 202.1 rms %.1f\", now %.1f\"", a.rms, c.rms);
        Check(a.rms > 15.0f && c.rms < 5.0f, "a response 2.3 times too small (05:10): lost before, caught and held now", b);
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
        // 2026-12-06, second look (tests/alt_lag.cpp): under 30% of due,
        // measured after the planet stopped, the tube did not follow; it
        // is no longer rebuilt but refused by the caller.
        const AltRepair r = RepairAltResponse(4.7f, -62.6f, nx, ny, due, -1);
        Check(!r.changed && nx == -3.6f, "with 05:06's parity: not rebuilt (alt_lag: refused instead)");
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
