# Phase 175 plan: PLANET LOCK through the meridian (and near the zenith)

Status: PLANNED 2026-11-28. Not started. Owner's request: "We need to solve
for the Meridian Flip. Review the recommendations from Gemini, compare to
the current roadmap, steelman the approach, and then plan this phase."

## The premise, corrected first

There is no meridian *flip* on this rig. A flip is a German equatorial
mount swapping the tube to the other side of the pier; the NexStar 8SE is
a single-arm alt-az mount and never flips. What does happen at the
meridian, and what lost Saturn on 2026-11-24 at 20:32, is that the
target's **altitude rate falls through zero and changes sign** (rising,
then setting) while the azimuth rate peaks. That is the problem this
phase solves.

How close our targets come to the zenith matters for which of Gemini's
points apply. This season Saturn transits at about 56 degrees here (the
2026-11-24 screenshot: az 174, alt 56.5). Jupiter, at opposition in
February 2027, transits higher, around 80 degrees. Nothing on the
current target list passes within 2 degrees of the zenith from this
site, so the true zenith singularity is a guard to have, not the
night-to-night problem.

## What the code does today

- **The axes are driven directly.** Since 2026-11-07 PLANET LOCK switches
  the hand control's tracking off and drives both axes at variable rates
  (`SlewVariable`, the `P 3` command): a base rate plus a correction from
  the image. It does not pulse-guide.
- **The base rate is measured once.** Calibration reads the mount's
  encoder motion under hand-control tracking (`m_baseRateAs`,
  `CentroidTracker.cpp`, the direction check) and holds it. After that
  only the integral absorbs change, and `FoldIntegralIntoBase` (3.3.65)
  moves the integral into the base only after 60 s of calm lock.
- **The base was wrong from the start, not stale.** (Corrected 2026-11-28
  while building 175.0; the first draft said the base went stale through
  the crossing.) At 56 degrees the altitude rate changes by well under
  1 "/s in ten minutes, so a correct base would have held. On 2026-11-24
  calibration measured +1.3 "/s, which agrees with the sky model, and the
  "drift taken out" step, working through a poor response matrix (axes
  74 degrees apart, alt response 59 % of expected), turned it into
  -3.19 "/s. The planet drifted off at 8 "/s. Feed-forward fixes this by
  not depending on that measurement at all.
- **3.3.84 removed the cap that made it fatal.** The never-reverse rule
  no longer applies to an axis slower than 5 "/s
  (`reverseGuardMinBase`), so the loop can now chase the sign change.
  Still owed: checklist item 66, a lock held through a crossing. But it
  still *chases*: the integral and the proportional term carry the whole
  rate change, with a lag that shows as error.
- **The geometry is already right for alt-az.** `RescaleForAltitude`
  scales the azimuth axis's response by cos(altitude), the 1/cos(h) gain
  Gemini describes.
- **FOLLOW (phase 107) already moves the hardware ROI** to hold the
  target with no gears in the loop (`core/RoiFollower.h`).
- **The satellite tracker already does feed-forward.**
  `SatTracker`/`SatDesk` compute each axis's alt/az rate from the
  ephemeris and send them as variable rates. PLANET LOCK does not use
  that path.

## Gemini's recommendations, judged

**1. Software CutOut instead of a small hardware ROI. Steelman: right
about robustness, wrong about cost; partly adopted.**
- **The strong case.** A floating crop on a larger readout survives mount
  hiccups with zero mechanical latency, and that is genuinely how
  FireCapture's CutOut keeps a drifting planet in a tight file.
- **The cost Gemini leaves out.** Frame rate is set by the hardware
  readout, not the file. On this camera the whole sensor ran at 22 fps on
  2026-11-24, several times slower than the 640x480 profile frame, and
  lucky imaging lives on frame count.
- **What we already have.** FOLLOW gives the same decoupling without the
  bandwidth cost, by moving the hardware window itself. AutoStakkert
  aligns frames anyway, so drift inside the frame costs nothing.
- **Adopted.** Verify FOLLOW holds the target through a crossing (175.4).
  A software crop on write is deferred until a run shows FOLLOW cannot
  keep up.

**2. Rotate the calibration by the parallactic angle. Rejected:
mistaken for this architecture.**
- **Why the angle does not move here.** The camera is fixed to the tube,
  and the tube moves on the alt and az axes. A move on the altitude axis
  always shifts the image along the same sensor direction, wherever the
  tube points, and so does a move on the azimuth axis.
- **So the camera-to-axis angle does not rotate.** Only its scale
  changes, by cos(alt) on azimuth, and that is already applied.
- **Where the parallactic angle does matter.** It rotates the *sky*
  relative to the camera (field rotation). That matters to a guider that
  corrects in RA/Dec through ASCOM pulse-guiding, which is the PHD2
  equatorial case. It does not matter to one that drives alt and az
  directly, as this one does.
- **Confidence: high.** The 2026-11-24 calibration and centring worked,
  and the lock failed on the rate, not the angle.

**3. Predict and coast. Adopted, as feed-forward, which is the real
fix.**
- **The strongest part of Gemini's list.** Prediction is the answer, but
  aimed at the mount rather than only the centroid. If the base rate is
  the *computed* sky rate for this target, now, the meridian is a
  non-event: the base itself goes through zero on schedule, and the loop
  only corrects what the model gets wrong (alignment, cone error, a
  little refraction). That is how SatDesk already tracks a satellite
  moving far faster.
- **The zenith lockout is kept as a guard.** No chasing above a
  configurable altitude, feed-forward plus FOLLOW only, and a warning in
  the night plan when a target will pass close (175.3).
- **The image-side predictor is deferred.** That is the alpha-beta filter
  for a lost centroid. `_HoldRates` already holds base plus integral
  while the image cannot be trusted, and with feed-forward the held base
  is correct, not stale.

**4. Thresholded centroid and a blurred detection frame. Test first,
then decide.**
- **Check it is needed.** The analyser already thresholds before its
  centroid. Whether a background gradient pulls the centroid toward the
  ROI centre near an edge is a measurement, not a given.
- **Test case.** A synthetic disc with a gradient, at 10/50/90% of the
  way to the edge, rotated through 90 degrees for a ringed target.
- **Action.** Adopt the 3-sigma floor and 2x2 detection only if the test
  shows a bias (175.5).

**5. Backlash at the altitude reversal. Adopted, and feed-forward makes
it schedulable.**
- **What already exists.** Anti-windup is in since 3.3.47, and the loop
  has a 0.6" deadband.
- **What is new.** We will know *when* the altitude axis reverses (the
  predicted base crosses zero), so the slack can be taken up on purpose
  at that moment and the integral frozen for the few seconds it takes,
  rather than discovered as error (175.2).
- **Gemini's "zero the integral whenever the error's sign reverses" is
  rejected.** Error changes sign every time the planet crosses the
  centre in seeing, and zeroing then would throw away the integral's
  whole job.

## The phase

**175.0: feed-forward base rates for PLANET LOCK (size M, the core).**
- **Prediction.** Predict each axis's rate every control tick (2 Hz) from
  the target's ephemeris position, the site and the clock, using the
  conversion SatTracker already uses: d(alt)/dt and d(az)/dt in "/s,
  through the calibrated axis signs.
- **Calibration's role.** Calibration still measures the response matrix
  and the signs, and its measured tracking rate becomes a *check*. A
  difference from the prediction larger than a few "/s is logged as the
  alignment or clock being off.
- **The integral.** It carries only the model's residual, and
  `FoldIntegralIntoBase` folds into an *offset* on the prediction rather
  than into a fixed base.
- **Off switch.** `rig.ini` `LockFeedForward=1`; 0 is today's behaviour.
- **Tests.**
  - A pure test of the predictor against a numerical derivative of
    alt/az through a transit at 56 and at 80 degrees.
  - `tracking_emulator` with the emulator's sky carried through a
    transit: the lock holds under 2" with no abandonment. Today's law
    fails it.
- **Owes.** A lock held through Saturn's transit on the sky; this
  supersedes checklist item 66.

**175.1: the hand-back stops what it was driving (size S, needs the
2026-11-24 log first).**
- **The problem.** After the abandonment the mount's Dec readout walked
  6.4' in a few minutes while the panel said TRACKING. The owner judged
  it an app fault, and the 2026-11-24 log with the `[NexStarMount]`
  lines is still owed to settle it.
- **The suspect.** The stop is queued on the motion sender while "tracking
  on" goes out at once, so a queued rate can follow it.
- **The fix.** Cancel the queue, wait for the stop to be sent, then set
  tracking. Then watch RA/Dec for 20 s after any hand-back and warn if
  they move.

**175.2: the altitude reversal, scheduled (size S, after 175.0).**
- **Mechanism.** When the predicted altitude rate will cross zero within
  the next tick, freeze the integral for a configurable window. No mount
  backlash has been measured yet, so the window starts at 3 s and is
  UNVERIFIED.
- **Optional pre-load.** Command the new direction's rate a tick early so
  the gears are engaged when it matters.
- **Test.** A replay with emulated backlash.

**175.3: the zenith guard (size S).**
- **Above the lockout** (`LockZenithLockoutDeg=87`): feed-forward and
  FOLLOW only, no image corrections, and a once-only notice.
- **Planning ahead.** The night plan and GoTo panel warn when a planned
  target will pass within 3 degrees of the zenith during its visit,
  with the time.
- **Test.** A pure test plus a planner test.

**175.4: FOLLOW through the crossing (size S, verification).**
- **Run.** A crossing in the emulator with FOLLOW on and the mount's
  tracking deliberately 5 "/s off. The window must keep the target, and
  the recording must lose no frames to the edge.
- **Owes.** The same on the sky.

**175.5: the centroid under gradient and rotation (size S, test-first).**
- **Test.** The synthetic test from point 4.
- **Fix only if there is a bias.** Then the 3-sigma background floor,
  and a 2x2 detection pass for the centroid only (never the recorded
  frame).

**Not in this phase:**
- A software CutOut on write. Revisit if 175.4 shows FOLLOW cannot hold.
- Parallactic rotation of the guide matrix: wrong here (point 2).
- Field derotation for stacking: WinJUPOS's job, already wired through
  the derotation window and names.

## Order and size

175.0 first: it is the fix, and the rest build on its prediction. Then
175.1 once the log is in, then 175.2 and 175.4 together on the bench, then
175.3, then 175.5. In all, about two M-sized PRs of work. One clear night
with a planet transiting at a sensible hour verifies 175.0 to 175.4
together.

## Docs

- PHASE-STATUS gets row 175.
- ROADMAP-Next's queue gets this phase after the open focus items.
- The Help gets a PLANET LOCK section on the meridian.
- Checklist items, one per "owes" above, superseding 66.
