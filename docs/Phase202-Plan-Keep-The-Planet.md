# Phase 202: keep the planet on the crop through the meridian

Status: 202.0, 202.1 and 202.2 `GATED (bench)` 2026-12-12. **Not sky
tested.**

## Why

The owner's REPORT of 2026-12-12, 05:02 (`report/20261212_050221`):
"After 37 runs tracking off when we hit 69 degrees." And: "This is where
our ROI box and other point tracking solutions need to come into play so we
don't lose out on the prime imaging."

What the log shows, 04:52 to 05:02:

- 69.5 deg was Jupiter's meridian altitude. The altitude rate the guider
  drives went through zero at 04:53:20 ("the altitude axis reverses here").
- From 04:54 the altitude error swung back and forth every 40 s or so,
  growing: about 2", then 8", 11", 15". The altitude command crossed zero
  each half swing, so every swing crossed the gears' slack.
- 04:56:36 to 04:56:40 the error jumped from 3.7" to 29" (133 px): the
  slack let go. At 155 px the runaway check abandoned the lock, stopped both
  axes and handed tracking back to the hand control.
- The hand control then held (2" in the first minute), with a slow drift.
  The app stayed in SEARCHING and did not lock again. `RoiFollow=0` in
  rig.ini, and following ran only while LOCKED in any case, so nothing kept
  the planet on the crop: run 37 started 298 px from its spot.

This is the same symptom as 2026-12-06 at the same altitude (items 66,
79 and 81, all still unverified). The guide law's slow-axis rules did not
hold it tonight.

## 202.0: ROI following without the lock (built)

`core/RoiFollower.h`: `FollowWanted` decides whether the window follows:

| Tracker | Following |
|---|---|
| LOCKED | with the mount, as phase 107 (the tracker walks the window home) |
| SEARCHING, OFF, after a hand-back | **free**: the window alone holds the planet |
| CALIBRATING, CENTERING | never (they measure how the image moves) |
| a GoTo in flight | never free (it would chase a streak to the edge) |

Free following is limited by room on the sensor. `FollowEdgeRoomPx` and
`FollowEdgeWatch` warn once (log, session log, bar) when the window comes
within 64 px of an edge, and again only after it has had 160 px back. On
the ASI678MC (3840x2160) a 640x480 crop centred on the sensor has 840 px
of vertical and 1600 px of horizontal room: tonight's drift after the
hand-back, about 1 px/s, is about 25 minutes of free following.

What it cannot do: move the mount. If the mount stops tracking altogether
the planet crosses the sensor at the sidereal rate (minutes), and only the
mount can bring it back. Free following needs `[FOLLOW]` on.

Proof: `tests/roi_follower.cpp`, the decision table, the edge room and its
warning, and a simulated half hour of tonight's 1 px/s drift after a
hand-back: held within 49 px of centre until the edge, warned at 26.4
minutes with the planet still in frame.

## 202.1: the guider at the meridian (built)

The log, every 6 s from 04:52:45: the altitude command was the model's rate
(0.08 falling to -0.5 "/s) plus a correction of +1.8 to +1.95 "/s, almost
all integral: the planet needed a held rate of about 1.9 "/s. The error sat
within 3" until 04:54:07 (+4.5"), then went -6.5, +6.8, -7.1, +8.0, -10.0,
+15.0, each half swing about 20 s, and the net command crossed zero each
time. The calibration had measured no lag, so the continuous law ran.

The bench (`tests/meridian_slack.cpp`, `SimLag`): the slack of before, the
mount's 0.25 "/s steps, the image 2 s late, a tube that trails the motor's
side of the slack by 3 to 8 s, the held 1.85 "/s and an 8" jump at 120 s.
With the tube 3 s or more behind, the continuous law swings and grows as
the night did (54 to 83" rms at worst); with no tube lag it holds (2.6").
Turning the gains down made it worse (the integral then drives the swing).
Move-and-wait holds every case, but only once it rides on the held rate:
before, its command left the integral out, and the planet slid 1.85 "/s
between moves (14 to 25" rms).

So, `core/GuideLaw.h`:

- **The swing watch.** On a slow axis with no lag measured, the raw error
  going out past `swingMinAs` (5") one way, then the other, then back, each
  within `swingMaxHalfSec` (40 s), catches a swing. From then the axis moves
  and waits for `slowLagSec` (6 s) until it turns fast again or a new
  acquisition starts. Tonight's would have been caught at 04:55:04, at 7".
- **The held rate.** On catching, the integral goes back to what it held
  the last time the axis sat inside the dead band for 10 s (or its 60 s
  average when there was no such time): the swing's own integral is the
  swing's. Move-and-wait's command now includes the integral, and each move
  adds `mwRateGain` (0.03) of the error it starts on, per second of its
  wait, to it, only for errors under 20" (centring and jumps teach no rate)
  and not while the integral is held for the axis's reversal.
- **The runaway watch** allows twice the growth once a swing is caught, as
  with a measured lag (`CentroidTracker.cpp`), and the fold of the integral
  into the base rate moves the watch's saved integrals with it.

Bench, at worst over slack 10 to 40" and a calibration right or 1.5 times
small: tube 3 s behind, 2.5" rms (11" peak); 6 s, 3.1" (25"); 8 s, 4.3"
(44", inside the doubled allowance of 49"). The 12-06 sky reversal: 1.9 and
2.6". No tube lag: 1.8". `tests/alt_lag.cpp`'s stick-slip tube with no lag
measured: caught and held, 9 to 20" rms where the law before was 8 to 48".
Swings under 5" never trigger it, and then the law is exactly as before.

What it cannot do: a tube that trails by much more than 8 s, or a swing
that jumps straight past the abandon (tonight's last jump was 29" in 4 s),
can still end a lock before the watch acts. 202.0 then keeps the planet on
the crop and 202.2 is the way back.

## 202.2: lock again after a hand-back (built)

After 04:56:41 the app sat in SEARCHING until the owner looked, with the
hand control tracking and the runs going on. `core/RelockPolicy.h`: after an
abandon, `main.cpp` promotes SEARCHING back to auto-acquire (a fresh
calibration, CENTERING, LOCKED, as PLANET LOCK) once 20 s have passed, the
planet is seen, no run is recording and no GoTo is moving. The runs
sequence already waits while an auto-acquire runs (phase 157.0c), so no run
records through the calibration. At most two tries in 20 minutes; a third
loss is said once and left to PLANET LOCK. Anything that takes the tracker
out of SEARCHING first (STOP, PLANET LOCK, a GoTo's lock) ends the wait.

At the meridian the new calibration may now measure the lag (and turn on
move-and-wait from the start), and 202.1's swing watch starts afresh.

Tests: `tests/meridian_slack.cpp` (the waits, one try per abandon, two in
20 minutes, the give-up said once, the count starting again after the
window, the wait ended by leaving SEARCHING). The wiring in `main.cpp` is
not on the bench.

## Sky test

Clear-night items 88 (202.0), 89 (202.1) and 90 (202.2).
