#pragma once
// ============================================================
// GuideLaw.h -- one step of the rate guider's control law
// ============================================================
//
// PLANET LOCK drives both axes at the measured tracking rate plus a
// correction: proportional for the error now, integral for a tracking rate
// that is a little off, both clamped, and clamped again so an axis never
// reverses (a reversal is backlash, a move that does not happen).
//
// 2026-11-22, 22:53 at the scope: integral windup. Centring from 480 px
// off (the full frame), both corrections sat at the never-reverse limit
// for ten seconds while the integral summed the large error to its own
// clamp (15 "/s). At the centre (2.4") the corrections were still near
// full - az -14.21, alt +6.32, which is 0.5 x -2.6 + 15 clipped - so the
// planet overshot to 146 px and the runaway check abandoned the lock.
//
// The fix is the textbook one, conditional integration: an axis whose
// output is pinned at a limit, by the error's own sign, does not
// integrate. Near centre, unpinned, it integrates as before; that is what
// absorbs a tracking rate gone stale over a long lock (+9 "/s at 19:47
// the same night).
//
// Pure; the caller (CentroidTracker's correction thread) holds the state.
// ============================================================

#include <cmath>

namespace raduk::core {

struct GuideLawParams {
    float kp      = 0.5f;    // "/s of correction per " of error
    float ki      = 0.05f;   // 1/s^2
    float maxCorr = 30.0f;   // "/s either way
    float maxInteg = 15.0f;  // the integral's own clamp
    bool  antiWindup = true; // false: the law before 2026-11-22, for the test's comparison
    // 2026-11-24, 20:32 at the scope: the never-reverse rule holds only
    // while the axis's tracking rate is at least this fast. Saturn was
    // about 15 minutes from the meridian, where its altitude rate falls
    // through zero and changes sign. The base was -3.19 "/s, so the
    // correction was capped at +2.19 (the command could not rise above
    // -1 "/s), the planet drifted up 8 "/s against the cap, and the lock
    // was abandoned as "corrections were making it worse". Near zero the
    // sky itself reverses the axis, so the backlash of a reversal is a
    // cost that has to be paid; losing the lock is not.
    // UNVERIFIED(item 66): a lock held through a meridian crossing on the alt-az mount
    float reverseGuardMinBase = 5.0f;   // "/s; 0 guards always (the law before)
    // 2026-12-06, 05:02-05:42 at the scope: Jupiter and Mars at 69 deg,
    // within 25 minutes of the meridian, where the altitude rate was 0.7
    // to 1.9 "/s. Below reverseGuardMinBase nothing stopped a correction
    // reversing the motor, and every reversal crossed the gears' slack:
    // the altitude error swung +-12" growing to +-25" every 25 s, and the
    // lock was abandoned four times. So, on a slow axis only:
    //   - a slower integral: one fighting slack at full rate is what turns
    //     the dead time into a growing swing; it still absorbs a stale
    //     rate (2026-11-24, Saturn: 10 "/s), only more slowly;
    //   - a 3" dead band on this axis's error, under the seeing
    //     (tests/meridian_slack.cpp: 40" of slack held to 2" rms with 3,
    //     6" with 2; 60" is about 11" with any setting). Only once LOCKED:
    //     CENTERING's threshold (10 px, about 2") is narrower, and the
    //     caller sets it to 0 until then;
    //   - the motor command may change sign at most once per
    //     slowMinFlipSec; inside that it stops instead (a stop crosses no
    //     slack, a reversal does).
    // A fast axis (the planet away from the meridian) is as before.
    // UNVERIFIED(item 79): a lock held through a meridian crossing at 69 deg
    bool  slowShaping     = true;   // false: the law before 2026-12-06, for the test's comparison
    float slowDeadbandAs  = 3.0f;
    float slowKiScale     = 0.25f;
    float slowSustainSec  = 15.0f;  // an error one side this long is a rate, not a swing: full integral
    float slowMinFlipSec  = 4.0f;
    // 2026-12-06, second look at the same night (tests/alt_lag.cpp): the
    // tube does not follow the altitude motor at low speed. It lags, then
    // lets go: at 05:15 a 40" altitude step moved the planet 6 of 196 px
    // with no reversal; after every calibration that passed the planet
    // kept moving 2-3 "/s the step's way once the motor had stopped (the
    // azimuth steps never did); at 05:42 the tube hung about 6 s behind a
    // 28 "/s move, then coasted 27" at about 23 "/s with the motor
    // stopped. A continuous law reads the lag as "not enough" and winds
    // up more motor travel than the error, and the release carries the
    // planet past centre (the "corrections were making it worse" abandon).
    // So, when calibration measured a lag (lagSec > 0) on a slow axis:
    // move-and-wait. The error, times lagGain, is owed as motor travel
    // and delivered at up to maxCorr; then the correction stops for
    // lagSec plus lagImageSec (the image's own delay) and the tube is
    // given time to arrive before the error is read again. The motor is
    // never asked for more travel than the error it saw.
    // UNVERIFIED(item 81): a lock held at the meridian with the altitude lag
    float lagSec        = 0.0f;   // from the calibration; 0 = off (the law before)
    float lagGain       = 0.8f;   // share of the error owed per move
    float lagImageSec   = 1.5f;   // added to the wait: the image is this old
    float lagMaxWaitSec = 10.0f;
    float lagMinErrAs   = 1.0f;   // smaller errors start no move
    // 2026-12-12, 04:53-04:56 at the scope (Phase 202.1): Jupiter at its
    // meridian, 69.5 deg. The calibration measured no lag, so the
    // continuous law ran. The planet needed a held +1.9 "/s on altitude
    // with the model's rate near 0, and the lock held 2" for a minute and
    // a half; then the altitude error swung every 40 s or so, out past
    // 6", 7", 10", 15", the command reversing each half swing, until a
    // 29" jump at 04:56:40 and the abandon at 155 px. On the bench
    // (tests/meridian_slack.cpp) a tube that trails its motor by 3 s or
    // more swings the continuous law like that and the swing grows, at
    // any slack; move-and-wait holds it. A lag too short for calibration
    // to measure is no proof there is none. So on a slow axis a swing is
    // now watched for: once the error has gone out past swingMinAs one
    // way, then the other, then back (swingHalves crossings, each within
    // swingMaxHalfSec), the axis moves and waits for slowLagSec, until the
    // axis is fast again or the lock ends. The integral is put back to
    // what it held the last time the axis was calm (the swing's own
    // integral is the swing's), so the held rate survives.
    // UNVERIFIED(item 92): a meridian swing caught and calmed by move-and-wait
    int   swingHalves     = 2;      // 0 = never (the law before)
    float swingMinAs      = 5.0f;
    float swingMaxHalfSec = 40.0f;
    float calmNeedSec     = 10.0f;  // within the dead band this long: the integral is a rate
    float slowLagSec      = 6.0f;   // move-and-wait's lag once a swing is caught
    // And move-and-wait now rides on the held rate. Before, its command
    // left the integral out, so a rate the planet needed (that night's
    // 1.9 "/s) drifted it away between moves. Each move adds mwRateGain
    // of the error it starts on, per second of its wait, to the held
    // rate: slowly, because a tube that has not yet followed looks just
    // like a rate that is wrong (tests/alt_lag.cpp).
    float mwRateGain      = 0.03f;  // 0 = no held rate in move-and-wait (the law before)
    float mwRateMaxErrAs  = 20.0f;  // a larger error (centring, a jump) teaches no rate
    float avgIntegSec     = 60.0f;
    // 2026-12-17, 05:24-06:13 at the scope: Jupiter 31 minutes past its
    // meridian, 67 deg falling to 60, the altitude rate -6 to -10 "/s, so
    // a fast axis and none of the slow axis's shaping. The lock was lost
    // nine times in 50 minutes, every time the same way: an altitude error
    // of a few arcseconds, a correction that grew with it, and the error
    // growing faster still until the abandon. In five of the nine the
    // command sat on the never-reverse floor, the motor asked for 1 "/s
    // against a base of -7 to -10, while the planet ran away at 12 to
    // 29 "/s the way a stopped motor cannot move it; in the other three
    // the command reached 2 to 2.6 times the base and the planet ran the
    // other way. The tube was not following the motor (the 2026-12-06
    // lag: it hangs, then lets go), and the law, reading the lag as "not
    // enough", drove the motor further from the base each time.
    // So on a fast axis the correction is held to fastBandFrac of the
    // base's speed either way: at -9.6 "/s the motor turns between -4.8
    // and -14.4, never near a stop, never at double speed. That still
    // leaves 4.8 "/s of correction, and an integral up to the band
    // absorbs a stale rate (06:13's was 3.3 "/s).
    // tests/fast_alt_band.cpp: the 12-06 stick-slip tube at 5.5-16 "/s,
    // abandoned in 42 of 216 runs before, none now. It still swings: the
    // tube does, and no law removes that; the band keeps the lock.
    // UNVERIFIED(item 136): a lock held past the meridian with the altitude rate at 6-10 "/s
    float fastBandFrac    = 0.0f;   // 0 = off (the law before); the caller sets it for altitude
    // 2026-12-20 (AltCatchup.h): when the encoder shows the altitude motor
    // turning slower than its command, the band is widened by the
    // catch-up's feedforward, so the image's correction can grow into it.
    // Only with the band on; a tube that lags its motor keeps the band.
    float bandExtraAs     = 0.0f;   // "/s; 0 = the band as above
};

// ── Phase 219.0: the band once centred, not only once LOCKED ────────
//
// 2026-12-19, 20:08-20:15:46 at the scope: Saturn at 53 deg, the altitude
// rate -6.2 "/s. The planet was centred ("planet is centred", logged again
// and again) but the lock stayed in CENTERING for seven minutes: LOCKED
// comes only from auto-acquire or the button, and this centring was
// neither. So the full centring law ran, without the fast band above: the
// altitude error swung +-6" every 8 s, then in 12 s went -2.5, -7.5,
// -16.3, -27.9" while the correction went -2.6, -6.0, -13.1, -23.7 "/s.
// The tube was not following, the motor wound the gear train up to five
// times its rate, the runaway watch abandoned at 164 px, and the planet
// snapped back about 300 px when the tube let go (the Phase 208 plan).
//
// The band is that windup's brake: a stalled tube is driven at most half
// its rate harder, so less is stored in the gears to snap back. It now
// applies from the moment the planet is first centred in a centring
// (the dwell met), until the lock starts again; a fresh GoTo's 250" is
// still pulled in at the full 30 "/s before that. On the bench
// (tests/centred_band.cpp) a gear train with a tight spot under the
// centring law: abandoned in 134 of 240 runs before, 39 with the band,
// all 39 in the stiffest, longest stalls, which are lost with or without.
// A brake on the travel wound into the gears was tried first and made it
// worse: cutting the push leaves a stuck tube stuck longer.
// UNVERIFIED(item 175): a long centred CENTERING at the scope holds without the 20:15 runaway
inline bool AltFastBandOn(bool locked, bool centring, bool centredOnce) {
    return locked || (centring && centredOnce);
}

struct GuideAxisState {
    float integ = 0.0f;
    float lastCmd = 0.0f;       // the last motor command, base + correction ("/s)
    float sinceFlip = 1e9f;     // seconds since it last changed sign
    float oneSideSec = 0.0f;    // seconds the error has kept one sign
    float lastErr = 0.0f;
    float owedAs = 0.0f;        // move-and-wait: motor travel still to deliver (")
    float waitLeft = 0.0f;      // move-and-wait: seconds before the error is read again
    // 202.1: the swing watch.
    bool  swingCaught = false;  // a swing was caught: move-and-wait until the axis is fast
    int   swingSign = 0;        // which side the error was last out past swingMinAs
    int   swingCount = 0;       // crossings, each within swingMaxHalfSec
    float halfSec = 0.0f;       // seconds since the last crossing
    float calmSec = 0.0f;
    float calmInteg = 0.0f;
    bool  haveCalm = false;
    float avgInteg = 0.0f;      // the integral, averaged over avgIntegSec: a swing's mean
    bool  avgSeeded = false;
    bool  integBandExtra = false; // 2026-12-20: the band was widened since the integral was last clipped
};

// err: axis arcseconds to the centre (the solve's output; positive asks
// for a positive correction). base: the axis's tracking rate. dt: seconds.
// Returns the correction in "/s and updates the integral.
inline float GuideAxisStep(float err, float base, float dt, const GuideLawParams& p,
                           GuideAxisState& st) {
    auto clampf = [](float v, float m) { return v > m ? m : (v < -m ? -m : v); };
    const bool guard = !(p.reverseGuardMinBase > 0.0f) ||
                       base >= p.reverseGuardMinBase || base <= -p.reverseGuardMinBase;
    const float band = (guard && p.fastBandFrac > 0.0f)
                     ? p.fastBandFrac * std::fabs(base) + std::fabs(p.bandExtraAs) : 0.0f;
    auto reverseClamp = [base, guard, band](float c) {
        if (!guard) return c;   // a slow axis may cross zero (2026-11-24)
        if (band > 0.0f) {      // 2026-12-17: a fast axis stays near its rate
            if (c >  band) c =  band;
            if (c < -band) c = -band;
        }
        if (base > 1.0f && base + c < 1.0f)   return 1.0f - base;
        if (base < -1.0f && base + c > -1.0f) return -1.0f - base;
        return c;
    };
    // 2026-12-20 (AltCatchup.h): the integral never holds more than the
    // band. While the catch-up widens the band the integral grows into it;
    // when the motor catches up and the band shrinks back, a larger integral
    // would keep driving the motor past the planet while it unwound.
    if (band > 0.0f && p.bandExtraAs != 0.0f) st.integ = clampf(st.integ, band);
    if (band > 0.0f && p.bandExtraAs == 0.0f && st.integBandExtra) {
        st.integ = clampf(st.integ, band);
        st.integBandExtra = false;
    }
    if (p.bandExtraAs != 0.0f) st.integBandExtra = true;
    const bool slow = p.slowShaping && !guard;   // 2026-12-06: the slow axis, shaped
    if (!slow) { st.swingCaught = false; st.swingCount = 0; st.swingSign = 0; }
    if (slow && !(p.lagSec > 0.0f) && !st.swingCaught && p.swingHalves > 0) {
        // 202.1: watch for a swing (the raw error, before the dead band).
        if (!st.avgSeeded) { st.avgInteg = st.integ; st.avgSeeded = true; }
        st.avgInteg += (st.integ - st.avgInteg) * (dt / p.avgIntegSec);
        if (err < p.slowDeadbandAs + 1.0f && err > -(p.slowDeadbandAs + 1.0f)) {
            st.calmSec += dt;
            if (st.calmSec >= p.calmNeedSec) { st.calmInteg = st.integ; st.haveCalm = true; }
        } else {
            st.calmSec = 0.0f;
        }
        st.halfSec += dt;
        const int sg = err >= p.swingMinAs ? 1 : (err <= -p.swingMinAs ? -1 : 0);
        if (sg != 0 && sg != st.swingSign) {
            st.swingCount = (st.swingSign != 0 && st.halfSec <= p.swingMaxHalfSec) ? st.swingCount + 1 : 0;
            st.swingSign = sg;
            st.halfSec = 0.0f;
        }
        if (st.halfSec > p.swingMaxHalfSec) st.swingCount = 0;
        if (st.swingCount >= p.swingHalves) {
            st.swingCaught = true;
            st.integ = st.haveCalm ? st.calmInteg : st.avgInteg;
            st.owedAs = 0.0f; st.waitLeft = 0.0f;
        }
    }
    const float lag = p.lagSec > 0.0f ? p.lagSec : (st.swingCaught ? p.slowLagSec : 0.0f);
    if (slow && lag > 0.0f) {
        // Move-and-wait (2026-12-06, second look; 2026-12-12, on the held
        // rate, and after a caught swing).
        float out = 0.0f;
        float wait = lag + p.lagImageSec;
        if (wait > p.lagMaxWaitSec) wait = p.lagMaxWaitSec;
        if (st.owedAs == 0.0f && st.waitLeft > 0.0f) {
            st.waitLeft -= dt;
            if (st.waitLeft < 0.0f) st.waitLeft = 0.0f;
        } else {
            if (st.owedAs == 0.0f && (err >= p.lagMinErrAs || err <= -p.lagMinErrAs)) {
                st.owedAs = p.lagGain * err;
                if (p.ki > 0.0f && err < p.mwRateMaxErrAs && err > -p.mwRateMaxErrAs)   // a big error is a transient
                    st.integ = clampf(st.integ + p.mwRateGain * err / wait, p.maxInteg);
            }
            if (st.owedAs != 0.0f) {
                out = clampf(st.owedAs / dt, p.maxCorr);
                st.owedAs -= out * dt;
                if (st.owedAs * out <= 0.0f || std::fabs(st.owedAs) < 1e-3f) {
                    st.owedAs = 0.0f;
                    st.waitLeft = wait;
                }
            }
        }
        st.lastErr = err;
        if (p.mwRateGain > 0.0f) out = clampf(out + st.integ, p.maxCorr);   // 202.1: on the held rate
        const float cmd = base + out;
        if (cmd != 0.0f) st.lastCmd = cmd;
        return out;
    }
    if (slow && err < p.slowDeadbandAs && err > -p.slowDeadbandAs) err = 0.0f;
    if (err != 0.0f && (err > 0.0f) == (st.lastErr > 0.0f) && st.lastErr != 0.0f) st.oneSideSec += dt;
    else st.oneSideSec = 0.0f;
    st.lastErr = err;
    const float kiScale = !slow ? 1.0f : (st.oneSideSec >= p.slowSustainSec ? 1.0f : p.slowKiScale);
    // What the output would be with the integral as it stands.
    const float want  = p.kp * err + st.integ;
    const float outNow = reverseClamp(clampf(want, p.maxCorr));
    // Pinned: the limits cut the output, and the error pushes further into them.
    const bool pinned = (outNow != want) && ((want - outNow) * err > 0.0f);
    if (!p.antiWindup || !pinned)
        st.integ = clampf(st.integ + kiScale * p.ki * err * dt, p.maxInteg);
    float out = reverseClamp(clampf(p.kp * err + st.integ, p.maxCorr));
    st.sinceFlip += dt;
    if (slow) {
        const float cmd = base + out;
        const bool flips = (cmd > 0.0f && st.lastCmd < 0.0f) || (cmd < 0.0f && st.lastCmd > 0.0f);
        if (flips && st.sinceFlip < p.slowMinFlipSec) out = -base;   // stop, do not reverse yet
    }
    const float cmd = base + out;
    if ((cmd > 0.0f && st.lastCmd < 0.0f) || (cmd < 0.0f && st.lastCmd > 0.0f)) st.sinceFlip = 0.0f;
    if (cmd != 0.0f) st.lastCmd = cmd;   // a stop keeps the direction it last turned
    return out;
}

// ── Phase 172 finding 4: the base rate follows a long lock ──────────
//
// 2026-11-22 19:47: the guider was adding +8 to +9 "/s on azimuth to a
// 15.64 "/s base measured 80 minutes earlier. Alt-az rates change as the
// target moves, and the integral was carrying the whole change. It held
// 1.5", but a jump then started from a large integral, and a longer lock
// would have hit the integral's 15 "/s clamp, after which the proportional
// term carries the rest and the planet sits off centre by the shortfall
// over kp (tests/rate_fold.cpp: 17", about 80 px, two hours in).
//
// At steady state the integral IS the rate error, so when the lock has
// been calm for a while the integral moves into the base rate: base +=
// integ, integ = 0. The motor command does not change by a step (the
// correction loses exactly what the base gains); the integral starts
// again with its whole headroom, and the base stays the true rate.
//
// Not while centring, not while the error is large (the integral then
// holds a transient, not a rate), and never across zero: a base that
// would change sign, or fall inside the never-reverse band, is left.
struct RateFoldState { float calmSec = 0.0f; };

struct RateFoldParams {
    float calmAs  = 2.0f;    // error under this counts as calm
    float holdSec = 60.0f;   // calm this long before a fold
    float minInteg = 0.5f;   // a smaller integral is noise, not a rate
};

inline bool FoldIntegralIntoBase(float errAs, bool locked, float dt, float& base, float& integ,
                                 RateFoldState& st, const RateFoldParams& p = {}) {
    if (!locked || !(errAs <= p.calmAs)) { st.calmSec = 0.0f; return false; }
    st.calmSec += dt;
    if (st.calmSec < p.holdSec) return false;
    if (integ < p.minInteg && integ > -p.minInteg) return false;
    const float nb = base + integ;
    if ((nb > 0.0f) != (base > 0.0f) || (nb < 1.0f && nb > -1.0f)) return false;
    base = nb;
    integ = 0.0f;
    st.calmSec = 0.0f;
    return true;
}

// ── 2026-12-06: an altitude calibration eaten by slack ──────────────
//
// Near the meridian the altitude gears float in their slack, and a
// calibration's +10 "/s altitude step moved the planet 128, 6, 85 and 6 px
// where 196 were due (the encoders said the motor moved; the azimuth steps
// came out right, 77, 63, 76, 55 of about 70). The guider divides by that
// response: one 2.3 times too small makes the loop 2.3 times too fierce,
// and with the slack no law holds it (tests/meridian_slack.cpp). A 6 px
// one failed the calibration outright.
//
// The altitude axis moves the image at right angles to azimuth, by an
// amount the plate scale fixes; only its sense depends on the optics (the
// parity, the sign of az x alt, which does not change for a rig). So:
//   - a response at least kCalAltMinShare of the expected size, roughly at
//     right angles to azimuth (within 20 degrees), keeps its direction and gets the expected
//     size (never smaller: the loop is never fiercer than designed);
//   - one smaller or skewed is rebuilt from azimuth turned 90 degrees, by
//     the parity of an earlier good calibration, if there was one;
//   - with no parity known yet it is left, and the caller's checks decide.
inline constexpr float kCalAltMinShare = 0.3f;
inline constexpr float kCalAltFullShare = 0.8f;
inline int CalParity(float ex, float ey, float nx, float ny) {
    const float c = ex * ny - ey * nx;
    return c > 0.0f ? 1 : (c < 0.0f ? -1 : 0);
}
struct AltRepair { bool changed = false; bool rebuilt = false; float share = 1.0f; };
// e: azimuth response, n: altitude response (px per ms, either unit as
// long as both match); expectAltPx: what n's length should be in that unit.
// parity: +1 or -1 from an earlier good calibration, 0 unknown.
inline AltRepair RepairAltResponse(float ex, float ey, float& nx, float& ny, float expectAltPx, int parity) {
    AltRepair r;
    const float eM = std::sqrt(ex * ex + ey * ey), nM = std::sqrt(nx * nx + ny * ny);
    if (!(expectAltPx > 0.0f) || !(eM > 0.0f)) return r;
    r.share = nM / expectAltPx;
    if (r.share >= kCalAltFullShare) return r;                    // as measured
    const float sinAng = nM > 0.0f ? std::fabs(ex * ny - ey * nx) / (eM * nM) : 0.0f;
    const bool senseOk = parity == 0 || CalParity(ex, ey, nx, ny) == parity;
    if (r.share >= kCalAltMinShare && sinAng >= 0.94f && senseOk) {   // right direction, short
        nx *= expectAltPx / nM; ny *= expectAltPx / nM;
        r.changed = true;
        return r;
    }
    // 2026-12-06, second look: under kCalAltMinShare, measured after the
    // planet stopped moving (StepSettle), the tube did not follow the
    // motor at all. A response rebuilt from azimuth would steer an axis
    // that is not answering; the caller refuses it instead.
    if (r.share < kCalAltMinShare) return r;
    if (parity == 0) return r;                                    // nothing to rebuild from
    // n = parity * (e turned 90 degrees), so that e x n has the parity's sign.
    const float ux = -ey / eM, uy = ex / eM;                      // e turned +90: e x u > 0
    nx = (float)parity * ux * expectAltPx;
    ny = (float)parity * uy * expectAltPx;
    r.changed = r.rebuilt = true;
    return r;
}

// ── 2026-12-06, second look: a calibration step is measured once the
//    planet has stopped moving ───────────────────────────────────────
//
// The altitude tube lags its motor at low speed (see GuideLawParams
// lagSec). Calibration read the planet 0.7 s after the step and took the
// drift just after it as the background drift, so a tube still arriving
// at 6-15 px/s was subtracted rather than counted: 43-70% of the step in
// the six calibrations that passed that night, and a -3.9 "/s "drift"
// folded into the altitude rate. Instead the planet is sampled until its
// motion is back to the drift before the step (within tolPxS, needQuiet
// intervals running), and the time that took is the axis's lag. A late
// tube keeps going the step's way, so motion along the step (stepUx,
// stepUy) counts from tolPxS; seeing scatters every way, so motion across
// it counts only from twice that.
// Feed it samples with t in seconds since the motor went back to its rate.
struct StepSettle {
    float baseVx = 0.0f, baseVy = 0.0f;   // drift before the step, px/s
    float stepUx = 0.0f, stepUy = 0.0f;   // unit vector of the step; 0,0 = any direction
    float tolPxS = 3.0f;
    int   needQuiet = 2;
    bool  settled = false;
    float lagSec = 0.0f;                  // when the quiet run began
    bool  have = false;
    float lt = 0.0f, lx = 0.0f, ly = 0.0f, quietFrom = 0.0f;
    int   quiet = 0;
    bool Feed(float t, float x, float y) {
        if (have && t > lt) {
            const float vx = (x - lx) / (t - lt) - baseVx, vy = (y - ly) / (t - lt) - baseVy;
            const float along = vx * stepUx + vy * stepUy;
            const bool hasDir = stepUx != 0.0f || stepUy != 0.0f;
            const float mag = std::sqrt(vx * vx + vy * vy);
            if (hasDir ? (along <= tolPxS && mag <= 2.0f * tolPxS) : mag <= tolPxS) {
                if (quiet == 0) quietFrom = lt;
                if (++quiet >= needQuiet && !settled) { settled = true; lagSec = quietFrom; }
            } else {
                quiet = 0;
            }
        }
        have = true; lt = t; lx = x; ly = y;
        return settled;
    }
};
// A lag at least this long switches the guider to move-and-wait on that
// axis; a step that settles sooner (azimuth: the first sample) is normal.
inline constexpr float kCalLagMinSec = 2.0f;

} // namespace raduk::core
