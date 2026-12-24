# Phase 208: CHASE, LOCATE refined, and GoTos aimed by the last lock

Written 2026-12-20, the night after Saturn left the frame.

## Why

**The night of 2026-12-19** (Saturn at alt 51, az 216; read from the live
log and `telemetry.db` by the StarMachine session): at 20:32:25 the altitude
axis ran away by itself. The planet sped up from 5 to 280 px/s along the
altitude direction while PLANET LOCK was cutting its altitude command toward
-1 "/s; azimuth held at about 20 "/s. At 20:32:34 the app stopped both axes,
and at 20:32:35 guiding was abandoned with the planet 918 px off centre. The
hand control took over and the planet drifted about 6 px/s down-left until
it left through the bottom edge near x 590 at 20:33:40. Re-lock was refused
near the edge, and the search afterwards found nothing (SNR 4 to 6 against
the 10 it needs) and sent no mount command. Earlier the same night: the
altitude axis stalled, wound up and snapped back about 300 px, with
abandons at 20:15:46 and 20:19:18.

The owner, 20:36: "we should build a feature that 'chases' the centoid
down, upon request, after it leaves the frame. we should be able to
predict the trajectory based on what cauised it to leave".

At 20:38 a GoTo to Saturn sent exactly the right alt/az, the hand control
said it arrived, and Saturn was not in the frame: each altitude slip had
added about 0.09 deg between where the hand control thought it pointed and
where the tube pointed, about 0.4 deg by then, and the frame spans only
+-3.7 arcmin in altitude. Offered a GoTo corrected by what every centred
lock measures, and a warning when that jumps: "Add it to CHASE".

Then, 20:46: "CHASE and LOCATE should work together. If I click LOCATE the
application should check if it just recently failed tracking and therefore
should utilize chase. ALSO the LOCATE feature has not located anything in a
long time. That needs to be refined. It is slewing FAR outside of the object
location when it is searching. And never returns to the home. it should
return home after each slew so we can ensure the whole sky is searched".

**What the logs say about LOCATE.** The REPORT logs pushed since 2026-12-06
hold seven LOCATE runs. Three on 2026-12-06 refused every point and ended in
2 ms (fixed that day: a flat 10 degree floor with no horizon set). On
2026-12-11 it "found" Saturn twice, 0.35 deg in azimuth from where the GoTo
put the mount, after 11 and 12 looks; each time the planet sat at the edge
of the full frame (274, 1986 px) and PLANET LOCK's calibration refused to
start so near the edge, so to the owner it found nothing. The 0.35 deg was
the mount-vs-sky offset this phase now measures. The far slews could not be
measured from the logs (the motion plot's figures there repeat, so they are
not a distance); each step is a hand-control GoTo, which approaches its
target its own way. This phase logs every look point, its offset and ring,
so the next night shows exactly where it went.

## How "home" is read

"Return home after each slew" is read as going back to **the search's
starting point** (the target's computed position, aimed by the last lock's
offset; or, in a chase, the predicted position), not the mount's HOME
position from Quick Align, which is a park and would cost minutes per look.
Going back to the start keeps the pattern anchored on the target and looks
there again, which also catches a planet that drifts back in. Asked whether
after each ring or after every look, the owner answered (2026-12-20): "After
every look". So `LocateReturnHome=point` is the default, at about twice the
slews; `ring` goes back only between rings and `off` is the old behaviour.

## 208.0: CHASE inside LOCATE

- **Recorded while PLANET LOCK is on** (any stage): every analysed frame in
  sensor pixels, whether the lock drove the axes then, the lock's last
  calibration (kept here after an abandon discards it), and the hand
  control's RA/Dec every 2 s and on the first frame without the planet.
- **A loss** is a planet seen, then frames for 2 s without it. The bar says
  once what happened and to press LOCATE. Nothing moves by itself.
- **The cause**, from the last 20 s of frames turned through the calibration
  into arcseconds on the sky (`core/ChaseSolve.h` `AnalyseLoss`):
  faster than 15 "/s and abrupt from near standstill along altitude is a
  stick-slip snap; fast along altitude otherwise is a runaway; fast and not
  along altitude is a jolt; slow and steady is a drift, on the hand control
  (mostly not driven) or while locked; slow with jitter far beyond its drift
  is a jolt; under three frames is unknown.
- **Where it is now** (`PredictChase`): a runaway carried on and slowing over
  `ChaseFallTauSec` (3 s), searched along the whole path out to plain
  continuation; a snap half its size past the edge, searched both ways along
  it; a drift carried on in a line at its rate, the ellipse growing with
  time; a drift while locked carried 30 s, wider; a jolt back where it sat;
  unknown round the last sighting.
- **The search** (`ChasePattern`, LocateSearch): look points nearest the
  prediction first in that ellipse, none farther than `ChaseMaxDeg` (1.5 deg)
  from the last sighting; each move aimed at the prediction at the moment of
  the move (so a drift is followed), in the hand control's own frame (its
  position at the loss, moved by the change in alt/az); back to the start
  after every look; the usual guards (horizon or a 10 degree floor, slew bounds,
  cord wrap, the Sun guard in the mount proxy, a refused GoTo skipped); time
  limit `LocateTimeLimitSec`; STOP ends it where it is.
- **Seen mid-move** (the owner, 2026-12-20, LOCATE on Jupiter 03:54-03:59: "I
  saw Jupiter pass through a couple times on Locate which is why I stopped
  it"): every frame is watched while the mount slews, not only at the looks.
  A frame with the planet cancels the move; the search goes back to where the
  hand control says it points then, plus the planet's place in that frame by
  the calibration, and looks there and at its eight neighbours before the
  pattern goes on (three times at most, so a hot pixel cannot hold it). Each
  look's hand-control position and every look frame, with its SNR and peak,
  are logged.
- **Found**: off the middle quarter of the frame, one GoTo by the
  calibration brings it to the middle; then PLANET LOCK.
- **One button**: LOCATE chases a fresh loss (no older than
  `ChaseMaxAgeSec`, 900 s) and otherwise searches round the GoTo's target. A
  new GoTo or HOME forgets the loss.

## 208.1: the hand control against the sky

Every 30 s of a held, centred lock (guide error under 5") on a named
target: the hand control's alt/az minus the target's computed alt/az
(`core/PointingOffset.h`). The next GoTo is aimed by the newest one when the
alt-az model is not applied (`GoToLockOffset=1`, offsets no older than
`GoToLockOffsetMaxMin`, 45 min, and no larger than 2 deg), and so is
LOCATE's centre. The StarMachine session's reading of the good Saturn lock
(21:18-21:49) found the azimuth offset creeping about -0.015 deg a minute all
evening, apart from the slips: a GoTo an hour after a sync misses ~0.9 deg.
So the creep is fitted from the measurements on one target since the last step
(over at least 5 minutes) and carried forward up to an hour when aiming, and
LOCATE's rings are stretched along azimuth. A new measurement more than
0.05 deg from where the creep puts it is a slip: the log and the bar say so and
ask for an ALIGN on a star. A sync or an ALIGN starts it again, even when the
sync's reply reads as refused (21:16: a garbled reply was logged as refused,
and the sync had been applied).

Not in this phase: the planet ALIGN's double precession found the same night
(`ComputePlanets` in `MountController.h`), offered separately; the altitude
axis's own brake (anti-windup) in the guide law.

## 208.2: a find at the edge, with no lock calibration

On 2026-12-11 LOCATE found Saturn twice at the edge of the full frame and
PLANET LOCK refused to calibrate there. 208.0 centres a find by the session's
last lock calibration; before the first lock there is none. `core/ProbeCentre.h`:

- **Probe 1, altitude**: half the way to the nearest edge, 30" to 90"; the sign
  `CameraZenithAngleDeg` says moves it toward the middle (a jog up moves a
  target away from the zenith). Lost: back, and the other way, once.
- **Probe 2, azimuth**: the same size; its sign assumes no mirror, and the
  measurement settles it (`mirrored` = the two directions turn the other way).
- **Centre**: the two unit directions at the plate scale give the move. Only
  directions come from the probes, because a small hand-control GoTo can lose
  part of itself in the gears' slack (item 170).
- **Again**: more than a tenth of the half frame off after it, the centring
  move's larger axis gives that axis's direction again, and it centres again,
  twice at most. A find cut off by the edge has its centroid pulled in, which
  skews probe 1 (the emulator: 20 deg from square, 476, 405 px off after the
  first centring, 17, 13 px after the second).
- **Gives up** (PLANET LOCK where the planet is, as before): an axis that moved
  it under a quarter of the ask; lost both ways; the two directions more than
  45 deg from square.
- Each probe settles 2 s after the mount stops (60 s at most); three frames
  without the planet say it is gone, as a LOCATE look.

Found on the way: the analyser's full-frame surface test (phase 126/211,
`FrameIsFilled`) compares the frame's edge with the peak, not with the sky. Over
the emulator's 42 DN sky with Saturn peaking at 119, the whole edge cleared a
third of the peak, the frame was called filled, and the planet's centroid was
replaced by a surface patch that found nothing. `DiscInSky` (TargetFinder.h): an
extended target (over 30 cells) on under a tenth of the frame's border at SNR 50
or more is a disc in the sky, and the frame is not filled. An even mare at 40%
of a crater rim's peak looks like that sky to the edge test, so the finder
decides, not the test.

Emulator fault `edge-step` (300" azimuth and 150" altitude of slip at once) and
scenario `locate-edge` (Saturn, `LocateFrom=target`; needs Saturn up, December
evenings).

## Tests

- `tests/chase.cpp`: the calibration's map; the fits; seven losses on a
  simulated sky (a camera turned -30 deg and mirrored, 0.203 "/px): the
  night's runaway, hand-back and drift (it leaves the bottom near x 574 and
  is found in two looks), a runaway out of a 640 crop, one that keeps going
  15 s past the edge, a stick-slip snap, a drift on the hand control (also
  pressed 300 s later), a drift while locked, a jolt; no calibration; the
  pattern's bounds; LocateSearch's legs (ring, point, off), the return when
  not found or stopped, a planet that drifts back to the start; the loss
  rule; the pointing offset (tonight's 0.09 deg steps, other targets, too
  big, wrap, age, reset).
- Emulator (NexStar mode) faults: `alt-fall`, `alt-stick`, `alt-drift`,
  `gust`, `alt-step`; scenarios `chase-alt-fall`, `chase-stick-slip`,
  `chase-drift`, `chase-gust`, `locate-miss` (`tests\run-scenarios.ps1
  chase`, `... locate`). Written in the cloud; not yet run on StarMachine.

- `tests/probe_centre.cpp` (208.2): a simulated sky turned, mirrored, with
  slack, an axis that does not follow, a find at the edge, lost both ways, the
  bounds, every camera angle, and a find cut off by the edge at every angle.
  `tests/surface_lock.cpp`: a planet over a bright sky is a disc in the sky;
  a surface, a mare and a limb are not.

## Owes

Clear-night item 145 (a real loss chased back, and LOCATE after a missed
GoTo), item 146 (a GoTo aimed by the lock's offset lands the planet in the
frame; a slip is reported), item 174 (208.2: a find at the edge before the
first lock is probed and centred).
