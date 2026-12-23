#pragma once
// ============================================================
// AltCatchup.h -- Phase 218.0: the altitude axis that falls behind its
// command, and what to do about it
// ============================================================
//
// 2026-12-20, 03:40:00-03:40:51 at the scope: Jupiter at 65 deg, about 30
// minutes before its meridian, a good lock at 1-2" for eight minutes. Then,
// in 51 s, the altitude axis fell behind. The app kept commanding about
// +7.5 "/s on altitude; the mount's own altitude reading (the motor's
// encoder, polled every 2 s) slowed from 7 to 5.4 to 3.6 "/s while azimuth
// held 35-37 "/s. The error grew from 1" to 26" along the altitude
// direction in the image, the command rose only to 7.8 "/s, and at 03:40:51
// the runaway watch abandoned the lock ("corrections were making it worse",
// 127 px), discarded the calibration and handed back. The planet was still
// in the 480x360 frame; it drifted out at 3.5 px/s over the next 50 s while
// a recording ran, and the relock waits for the recording to end.
//
// That is not the 2026-12-06 tube lag (GuideLaw.h lagSec), where the
// encoders said the motor moved and the tube hung behind it. Here the
// motor itself did not turn at the rate it was given. Pushing it harder is
// the right answer to that, and is what the fast band (GuideLaw.h
// fastBandFrac) was built to stop for the other case. So the two are told
// apart by the encoder:
//
//   - AltCatchup: once the encoder's altitude rate has fallen short of the
//     average command by more than minShortAs for needPolls polls in a
//     row, the shortfall is added to the command as a feedforward that
//     follows the encoder's own shortfall, clamped to maxAs and to maxFrac
//     of the base rate. The fast band is widened by the same
//     amount, so the image's own correction can grow into it. The moment
//     the encoder runs ahead of the command (the motor has caught up, and
//     is about to carry the planet past) the feedforward drops by
//     releaseKeep; a reversal of the base or the end of the lock clears it.
//   - RunawayDefer: while the catch-up is still climbing (active, not yet
//     at its clamp, or at it for under graceSec), the runaway watch counts
//     no cycles, unless the planet is near the edge of the frame. An
//     abandon that comes while the encoder shows a shortfall keeps the
//     calibration (it did not send the mount the wrong way) and says why.
//
// Pure; CentroidTracker's correction thread holds the state.
// ============================================================

#include <cmath>

namespace raduk::core {

// UNVERIFIED(item 166): a lock held through a real altitude motor shortfall at the scope
struct AltCatchupParams {
    bool  on          = true;    // false: the law before 2026-12-20, for the tests' comparison
    float minCmdAs    = 3.0f;    // a slower command is the slow axis's business (stops, flips)
    float minShortAs  = 1.0f;    // "/s; the night's good lock read 0.5 short
    int   needPolls   = 2;       // in a row (the poll is 2 s)
    float gain        = 0.7f;    // how far the feedforward moves toward the shortfall per poll
    float maxAs       = 8.0f;    // "/s of feedforward at most
    float maxFrac     = 1.0f;    // and at most this times |base|: never more than double speed
    float releaseKeep = 0.3f;    // the share kept when the encoder runs ahead
    float graceSec    = 20.0f;   // the runaway watch waits this long at the clamp
};

struct AltCatchupState {
    float ff = 0.0f;             // the feedforward, "/s, signed like the command
    int   shortPolls = 0;
    float lastShort = 0.0f;      // the last poll's shortfall, "/s (positive: behind)
    float atCapSec = 0.0f;       // seconds the feedforward has sat at its clamp
    float baseSign = 0.0f;
    bool  everActive = false;    // since the lock began: for the abandon's message
    float peakShort = 0.0f;
    float deferSec = 0.0f;       // the runaway watch has waited this long, this growth
    bool  Active() const { return ff != 0.0f; }
};

inline float AltCatchupCap(float base, const AltCatchupParams& p) {
    const float byFrac = p.maxFrac * std::fabs(base);
    return byFrac < p.maxAs ? byFrac : p.maxAs;
}

// One encoder poll. cmdAvg: the altitude command averaged over the poll's
// interval ("/s, signed, sky sense); meas: the encoder's altitude rate over
// the same interval; base: the axis's tracking rate now. Returns true when
// the feedforward changed. Once started it follows the shortfall each poll
// until that has gone (back under minShortAs, it decays to nothing).
inline bool AltCatchupPoll(float cmdAvg, float meas, float base, const AltCatchupParams& p,
                           AltCatchupState& st) {
    if (!p.on) { st.ff = 0.0f; return false; }
    const float was = st.ff;
    const float bs = base > 0.0f ? 1.0f : (base < 0.0f ? -1.0f : 0.0f);
    if (bs != st.baseSign) {                 // the axis reversed: the load is a new one
        st.baseSign = bs; st.ff = 0.0f; st.shortPolls = 0; st.atCapSec = 0.0f;
    }
    if (std::fabs(cmdAvg) < p.minCmdAs || (cmdAvg > 0.0f) != (base > 0.0f)) {
        st.shortPolls = 0; st.lastShort = 0.0f; st.ff = 0.0f;
        return st.ff != was;
    }
    const float sg = cmdAvg > 0.0f ? 1.0f : -1.0f;
    const float shortAs = (cmdAvg - meas) * sg;   // positive: the motor is behind its command
    st.lastShort = shortAs;
    if (shortAs > st.peakShort) st.peakShort = shortAs;
    st.shortPolls = shortAs > p.minShortAs ? st.shortPolls + 1 : 0;
    if (st.ff == 0.0f && st.shortPolls < p.needPolls) return false;   // not started
    if (shortAs < -p.minShortAs) {
        st.ff *= p.releaseKeep;                  // running ahead: let go before it overshoots
    } else {
        // The feedforward follows the shortfall itself (a first-order
        // follow, gain per poll), not its integral: a motor that loses a
        // steady 3.9 "/s under load keeps losing it however hard it is
        // pushed, so the push it needs is the 3.9. For a motor that turns a
        // fraction of its command the shortfall grows with the push, and
        // the follow converges on the push that makes up the difference.
        const float want = shortAs > 0.0f ? sg * shortAs : 0.0f;
        st.ff += p.gain * (want - st.ff);
    }
    const float cap = AltCatchupCap(base, p);
    if (st.ff * sg > cap) st.ff = sg * cap;
    if (st.ff * sg < 0.05f) st.ff = 0.0f;
    if (st.ff != 0.0f) st.everActive = true;
    return st.ff != was;
}

// Every control cycle: how long the feedforward has been at its clamp.
inline void AltCatchupTick(float base, float dt, const AltCatchupParams& p, AltCatchupState& st) {
    const float cap = AltCatchupCap(base, p);
    if (st.ff != 0.0f && std::fabs(st.ff) >= cap - 1e-3f) st.atCapSec += dt;
    else st.atCapSec = 0.0f;
}

inline void AltCatchupReset(AltCatchupState& st) { st = AltCatchupState{}; }

// The runaway watch's question, each cycle the planet is past its best by
// the watch's growth: may it skip counting this cycle? edgeFrac: how far
// out the planet is, as the larger of |dx|/(w/2) and |dy|/(h/2). It waits
// while the catch-up climbs and for graceSec at its clamp, never past
// 2 x graceSec in all for one growth, and never with the planet near the
// edge. The caller sets deferSec to 0 when the planet comes back.
inline bool RunawayDeferred(AltCatchupState& st, const AltCatchupParams& p, float edgeFrac, float dt) {
    if (!p.on || !st.Active()) return false;
    if (edgeFrac > 0.7f) return false;           // about to leave the frame: the watch decides
    if (st.atCapSec >= p.graceSec || st.deferSec >= 2.0f * p.graceSec) return false;
    st.deferSec += dt;
    return true;
}

// ── The meridian: which way to load the altitude gears ──────────────
//
// The setup measurement's moves and the lock's slow-axis rules both run
// against gears in their slack when the altitude rate is near zero, and
// the side of the slack the motor drives on flips with the rate's sign.
// Before a calibration the altitude axis is now preloaded in the direction
// it is turning (a short push the same way), so the gear teeth are in
// contact on the driving side when the measurement starts. On 2026-12-20
// setup failed twice with "the altitude axis kept moving long after the
// motor stopped" and only tracked once about 20 up-jogs had loaded the
// gears. Where the sky model says the altitude rate changes sign during
// the measurement (the next minute), the load would be crossed back at
// once, so there is no preload: the lock takes up the slack at the
// reversal instead (SlackTakeUp). Returns +1 or -1, or 0 for none.
inline int AltPreloadSign(float handRate, bool haveModel, float modelNow, float modelAhead) {
    if (haveModel && ((modelNow > 0.0f) != (modelAhead > 0.0f))) return 0;   // reverses meanwhile
    if (haveModel && ((modelAhead > 0.0f) != (handRate > 0.0f)) && std::fabs(handRate) < 5.0f) return 0;
    if (std::fabs(handRate) < 0.3f) return 0;                              // not turning: no side to load
    return handRate > 0.0f ? 1 : -1;
}

// And during a lock, at the moment the model says the altitude rate changes
// sign: the motor is driven takeUpAs the new way at takeUpRateAs, so it
// crosses the slack in a second instead of creeping across it at the new
// rate's fraction of an arcsecond per second while the tube stands still.
// A take-up short of the slack costs a little of the benefit; one past it
// pushes the tube by the excess, which the lock then pulls back. Off by
// default (rig.ini LockAltSlackTakeUpAs=0): on the emulated mount, which has
// no slack, 20" carried the planet 90 px off in tracking_transit, and the
// bench's gain with slack was small (alt_catchup section 6).
// UNVERIFIED(item 167): the slack take-up at a real meridian crossing on the alt-az mount
struct SlackTakeUp {
    float owedAs = 0.0f;         // still to deliver, signed
    void Start(float takeUpAs, int newSign) { owedAs = takeUpAs * (float)newSign; }
    bool Active() const { return owedAs != 0.0f; }
    // The extra "/s for this cycle.
    float Step(float dt, float rateAs) {
        if (owedAs == 0.0f || !(dt > 0.0f)) return 0.0f;
        float v = owedAs / dt;
        if (v > rateAs) v = rateAs;
        if (v < -rateAs) v = -rateAs;
        owedAs -= v * dt;
        if (std::fabs(owedAs) < 1e-3f) owedAs = 0.0f;
        return v;
    }
};

// ── Phase 218.0: a search that finds nothing in a small frame widens ──
//
// 2026-12-19 and 2026-12-20: a Jupiter GoTo landed about 2.9' off with a
// 480x360 (1.6' x 1.2') frame up, and after the 03:40:51 loss the planet
// drifted out of the same frame; searching then reported "nothing found"
// every 5 s for minutes with the whole 3840x2160 sensor unused. Now, once
// a search has found nothing for widenAfterSec running in a frame smaller
// than the sensor, with no recording and no LOCATE owning the frame, the
// full sensor opens (once per search; the owner's frame comes back when
// the lock locks, as after LOCATE).
// UNVERIFIED(item 168): a search in a small frame widens and finds the planet at the scope
// A frame changed by hand during the search is the owner's choice and is
// left alone for the rest of that search (frameKey: any number that
// changes with the frame, such as width x 65536 + height; 0 = not given).
struct SearchWiden {
    float widenAfterSec = 10.0f;
    bool  armed = true;          // once per search episode
    double emptySince = -1.0;
    long long startKey = -1;
    // Returns true once, when the frame should open to the full sensor.
    bool Decide(double now, bool searching, bool found, bool smallFrame, bool recording, bool locateOwns,
                long long frameKey = 0) {
        if (!searching) { armed = true; emptySince = -1.0; startKey = -1; return false; }
        if (startKey < 0) startKey = frameKey;
        else if (frameKey != startKey) armed = false;   // changed by hand: theirs
        if (found || !smallFrame || recording || locateOwns) { emptySince = -1.0; return false; }
        if (emptySince < 0.0) emptySince = now;
        if (armed && now - emptySince >= widenAfterSec) { armed = false; return true; }
        return false;
    }
};

// ── 2026-12-23: calibration takes up the slack until the planet moves ──
//
// 2026-12-21 19:04-19:05, Saturn at about 57 deg near the meridian (alt
// rate -0.39"/s): 15" of preload and 15" more of take-up, both fixed,
// then the -40" step moved the planet 20 of 197 px and calibration failed
// ("the altitude axis did not follow its motor"). Half an hour later, at
// -3.76"/s, the same steps moved it 162 px. The slack near the meridian is
// more than 30". Now the take-up goes on in short pushes, each read in the
// image, until a push moves the planet by minShare of what it is due (the
// gears are engaged), or capAs has been spent without that (then the
// step is measured anyway, and its own check decides).
// UNVERIFIED(item 170): the take-up engages the altitude gears at the scope near the meridian
struct CalSlackTakeUp {
    float pushAs   = 15.0f;   // one push: GUIDE_OFFSET_AS x the push time
    float capAs    = 120.0f;  // most to spend
    float minShare = 0.4f;    // of the push's due image motion
    float spentAs  = 0.0f;
    int   pushes   = 0;
    bool  engaged  = false;
    float lastShare = 0.0f;
    // After each push: the image motion it made with the drift taken out
    // (px), and what a push is due (px). Returns true to push again.
    bool Feed(float movedPx, float duePx) {
        spentAs += pushAs; ++pushes;
        lastShare = duePx > 0.0f ? movedPx / duePx : 1.0f;
        if (lastShare >= minShare) { engaged = true; return false; }
        return spentAs + pushAs <= capAs + 1e-3f;
    }
};

} // namespace raduk::core
