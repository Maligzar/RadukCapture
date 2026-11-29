# Phase 176 plan: GoTo that is still right two hours later

Status: WRITTEN 2026-11-28, 3.3.94 to 3.3.99. Owes the sky: checklist items 68, 69 and 70.

## The owner's report

"When I slew to an object, and align, if I slew away for a couple hours
and try to slew back, the telescope will be off by several degrees and I
will have to search for the object."

## What the code does today

- **The hand control does the pointing.** A GoTo sends the target's
  RA/Dec to the NexStar hand control, which turns it into motor positions
  through *its* alignment model and *its* clock and site. The app does
  not compute motor positions itself.
- **The rig uses Quick Align,** which assumes the tube was level and
  pointing north at power-on. It is the crudest of the hand control's
  alignments: no star is measured.
- **ALIGN in the app syncs the hand control** on the target (`SyncRADec`).
  A NexStar sync corrects its model near that point.
- **The app's pointing map** (`sky/PointingModel.h`, phase 123) records
  "where the mount said it was" against "where it really was" (plate
  solves) in RA/Dec, and pre-corrects later GoTos by the nearest
  recorded error.
- **Epoch.** The catalogue is J2000 and the mount works in the equinox of
  date. `GoToPanel.h` notes the two are about 0.36 degrees apart in 2026.
  Whether a GoTo precesses before sending is to be confirmed in 176.0.

## Why several degrees, two hours later (inferred; 176.0 proves it)

Quick Align plus a sync is a model that is right **at the synced point
and nowhere else**. The mount's real errors live in its own frame:
- the base not level,
- the tube not square to the altitude axis (cone error),
- the azimuth zero a few degrees off.

In two hours the sky turns 30 degrees, so the same object sits at a
different altitude and azimuth, where those errors are different. The
sync no longer applies there, and a degree or two of tilt becomes
several degrees of miss.

A wrong latitude or longitude in the hand control does the same: a sync
absorbs it locally, and the error grows as the sky turns. Phase 64
deliberately stopped pushing the site and clock to a mount that is
already aligned, so the hand control's own site and clock are never
checked.

The app's pointing map cannot rescue this, for two reasons. It is keyed
by RA/Dec, but the errors belong to alt/az, so a correction recorded at
an RA/Dec is applied two hours later where that RA/Dec no longer is. And
it is built only from plate solves.

## Gemini's recommendations, judged

**1. Precess J2000 to the date. Adopted, but it is not the cause.**
- **Gemini is right** that catalogue and mount must agree on the epoch,
  and a mismatch is a real error.
- **It is not this error.** It is about 0.36 degrees and almost the same
  over two hours, not several degrees that grow. Fixing it removes a
  third of a degree from every GoTo (176.1).

**2. Audit UTC, LST and longitude. Adopted, aimed at the hand control.**
- **The app's own clock maths is sound.** `SkyMath.h` uses system UTC in
  milliseconds and the configured longitude, and the sky map and feed-
  forward rates agree with the mount (175.0's model matched calibration's
  measured az rate to 0.1 "/s).
- **What is never checked is the hand control's clock, date and site,**
  and those drive every GoTo. 176.0 reads them back at connect and logs
  any difference, and 176.3 warns on one that matters.

**3. A multi-point model instead of a single sync. Adopted, as the core
fix, in the mount's frame.**
- **This is the strongest point in Gemini's list,** and it describes the
  real failure: one sync is a local patch.
- **The model.** Gemini's generic 3-D rotation/affine fit is replaced by
  the standard alt-az pointing terms that telescope-pointing software
  (TPoint and its descendants) has used for decades: azimuth and
  altitude zero offsets, the two tilts of the azimuth axis, collimation
  (cone), and the axes not being square.
- **Why those terms.** Each is a physical error with a known signature, so
  6 parameters fit from a handful of well-spread points and extrapolate
  sensibly. A generic affine fit has no such guarantee away from its
  points.
- **Where the points come from.** Every time the app knows both where the
  tube really points and where the mount says it points:
  - an ALIGN on a named object,
  - a plate solve,
  - a PLANET LOCK that has centred a known target (the target's computed
    position is the truth, the mount's readout the claim).
  Points are stored with their alt/az, time and power-cycle stamp
  (176.2).
- **Kept distinct, as Gemini says.** The current target's sync is a local
  refinement; the model is global. The model expires when the hand
  control is re-aligned or power-cycled.

**4. Units, azimuth wrap, tracking state. Mostly already covered; not a
separate item.**
- **Units and wrap.** The app sends RA/Dec to the hand control rather than
  motor counts, and azimuth wrap is handled once in `SkyMath.h`
  (`ShortestTurnDeg`).
- **Tracking after a slew back.** That is 175.1's hand-back watch.

**The fast diagnostic Gemini closes with: adopted as 176.0, first.** It is
the cheapest way to turn "inferred" into "measured" before building the
model.

## The phase

**176.0: a pointing record on every GoTo, sync and arrival (size S,
first).**
- **One line each**, in the log and in `data/pointing_log.csv`, with:
  UTC, the app's LST, site, the target's RA/Dec in J2000 and of date, the
  app's computed alt/az, the RA/Dec and alt/az the mount reports, and
  the hand control's own time and site (read once at connect).
- **On arrival,** when a centroid or a plate solve says where the target
  really is, the miss in alt and az.
- **Outcome.** One night of slewing away and back gives the numbers that
  confirm or refute the cause above.

**176.1: precess before GoTo and sync (size S).**
- **The change.** J2000 to the date (precession plus nutation, the same
  form the planets use) for every catalogue GoTo, and the same for the
  RA/Dec handed to `SyncRADec`.
- **Test.** Against published apparent positions, which are held in a
  fixture.
- **As built (3.3.95).** Precession only, in the NexStar driver: GoTo and
  SYNC are precessed to the date before sending, and `GetRADec` converts
  the mount's reply back, so the app stays J2000 end to end. Nutation
  (under 20") and aberration (under 21") are left out: both are well inside
  a GoTo's scatter on this mount, and the planets are already handled by
  `SkyObject.h`. Tested against Meeus 21.b and by a round trip.

**176.2: the alt-az pointing model (size M, the fix).**
- **The fit.** The six terms, by least squares, from the points 176.0
  records, in mount alt/az. With fewer than 3 points it fits the two
  zero offsets only; it never extrapolates terms it cannot determine.
- **Applying it.** A GoTo asks the model for the alt/az correction at
  where the target will be at that moment. It converts the corrected
  alt/az back to the RA/Dec the hand control expects at that time, and
  sends that.
- **The current map is replaced, not added to.** The RA/Dec-keyed
  correction is what gets the frame wrong, so it goes.
- **Tests.**
  - Recover known terms from synthetic points to arcminutes.
  - A replay of a target slewed away from and back to two hours later:
    the miss stays under 0.25 degrees where a single sync misses by
    degrees.
- **Owes.** A night of six or more well-spread aligns, then a slew back
  two hours later.
- **As built (3.3.98).**
  - **Syncs stop while the model is on.** A hand-control sync changes the
    hand control's model, so a point measured before it no longer means
    what it did. With `AltAzModel=1` an ALIGN or a plate solve is kept as
    a point and the hand control is not synced; it keeps its Quick Align
    as a fixed frame. One point gives the two zero points, which behaves
    like a sync locally.
  - **The "mount" side of a point** is the hand control's own alt/az
    (`z`), read at the moment of the align, solve or lock. That a GoTo to
    the RA/Dec the app computes from the corrected alt/az lands at that
    alt/az in `z` depends on the hand control's clock and site agreeing
    with the app's (176.3 checks them).
  - **Fallbacks.** Under three points, two terms; when the points are too
    bunched to separate six terms (the elimination's pivot falls below
    1e-6 of the matrix's scale), four, then two. At most the newest 40
    points are kept.
  - **The map is not deleted.** `sky/PointingModel.h` still records and
    scores solves; it is simply never applied while the alt-az model has
    points.
  - **The sky map still shows the hand control's position;** 176.4.

**176.3: the hand control's clock and site, checked (size S).**
- **Check.** At connect, compare the hand control's date, time and site
  with the app's.
- **Warn.** On more than 2 minutes of time, any wrong date, or more than
  0.1 degrees of site, with the figures.
- **No silent fix.** Pushing the site to an aligned mount is what phase
  64 stopped doing, because it can upset the alignment. The warning says
  to re-align after correcting it.
- **As built (3.3.96).** Only on an aligned mount: an unaligned one is
  given the PC's clock and site anyway (phase 62). A difference of 12
  hours or more is reported as a wrong date rather than a slow clock. The
  log line carries the differences, not the coordinates.
- **Revised 3.3.100 (the owner, 2026-11-28).** "The computer will always
  be more correct": the PC clock is now pushed on every connect, aligned
  or not, and the alignment is read back afterwards. The site stays
  read-only on an aligned mount. Whether a clock push ever costs this
  hand control its alignment is UNVERIFIED; phase 64's October loss
  followed a push of both site and clock, and which one did it was not
  separated. The read-back answers it on the first connect.

**176.4: the sky map shows the model (size S).**
- **Display.** The map marks the points the model was fitted from, with
  each one's residual, and says how many points and how old they are.
- **Advice.** When the next target is far from every point, it says so
  and suggests an ALIGN on a bright star near it.
- **As built (3.3.99).** Also the crosshair: the map polls the hand
  control's RA/Dec, and with the model active that is corrected to where
  the tube really points, so 176.2's "the map still shows the hand
  control's position" is gone. "Far" is more than 30 degrees from the
  nearest point; the star is the nearest of the ALIGN popup's list that is
  above 20 degrees now.

**176.5: LOCATE, a search for a target that missed (size M, the owner's
addition, 2026-11-28).**
- **The request.** A button on the MOUNT panel, enabled only when a map
  target is selected and there is neither a centroid nor a lock. It
  starts a medium-speed S-pattern search for the object.
- **Adopted, with one change of pattern: an outward square spiral, not
  an S.**
  - **The case for an S raster.** It covers a box with no gaps, and it is
    simple to drive.
  - **Why the spiral wins here.** A GoTo miss is most likely small and
    least likely large. A spiral starts at the expected position and
    searches nearest-first, so a 0.3-degree miss is found in a few
    steps. An S raster sweeps a whole box row by row, and finds it only
    when its row comes up.
  - **Bounds.** The spiral needs no box chosen in advance: it stops at a
    radius instead.
- **Always at FULL resolution (the owner, 2026-11-28).** Pressing LOCATE
  switches the camera to the whole sensor, the same as the toolbar's FULL,
  whatever `AcquireWideMaxW`/`AcquireWideMaxH` would otherwise cap
  acquisition's wide frame at.
  - **Why.** Each look then covers the largest field the camera has,
    which sets the step size and so how fast the search finds anything.
  - **Afterwards.** The frame the owner had comes back when the search
    ends, for any reason. On a find, the frame comes back once PLANET
    LOCK has the target, as acquisition already does.
- **Step and look, not a continuous sweep.** A planet blurs into a streak
  while the mount moves at search speed and the centroid will not find
  it. So each step moves, settles about 1 s, takes two or three frames,
  and looks.
- **Step size.** About 80% of the full-resolution field, from the plate
  scale in `rig.ini`, so neighbouring looks overlap.
- **Speed.** Each move is a short slew at a medium rate: NexStar rate 6,
  chosen to stay well under the hand control's GoTo speed, is a starting
  figure and UNVERIFIED.
- **When it stops:**
  - it finds a centroid that holds for two looks: it stops there and
    hands to PLANET LOCK, or to CENTROID if lock is off;
  - it reaches its radius limit (`LocateMaxDeg`, 3 degrees): it says the
    target was not found and returns to the starting point;
  - it reaches a time limit;
  - STOP, the emergency stop, or a GoTo.
- **Safety: the usual guards.** The altitude floor, cord wrap, and sun
  avoidance. A step that would cross one is skipped, not taken.
- **It feeds the model.** A find is a point for 176.2: the target's
  computed position against where the mount said it was. Every LOCATE
  that succeeds improves the next GoTo.
- **Tests.**
  - A pure spiral generator: the order of steps, overlap, the radius
    limit, guard-skipping.
  - A search controller on a simulated sky with the target placed 0.2,
    1 and 2.5 degrees off. Found within 4, 20 and 80 looks; not found
    and returned at 3.5 degrees.
- **Owes.** A real miss found on the sky.
- **As built (3.3.97), with three changes.**
  - **The field is smaller than the plan assumed.** The full frame,
    3840x2160 at 0.203 "/px, is 0.217 by 0.122 degrees, so 80% steps are
    0.17 by 0.10 degrees, separately per axis because the frame is 16:9.
    The plan's "found within 4, 20 and 80 looks at 0.2, 1 and 2.5
    degrees" assumed a field about three times wider. Measured in the
    test: 4 looks at 0.2 degrees, 50 at 0.5, 199 at 0.9.
  - **So the default radius is 1 degree, not 3.** A 3-degree box is about
    2,000 looks; at a few seconds a look that is hours. `LocateMaxDeg`
    still raises it, and the time limit (900 s) caps any search. A focal
    reducer is the real way to search wider: the step grows with the
    field.
  - **Each step is a short GoTo, not a rate-6 jog.** On this hand
    control a jog stopped by rate 0 switches that axis's tracking off
    (175.1), and a GoTo point is tied to the sky, so the search does not
    drift while it settles and looks. The cost is the hand control's own
    slew profile, which is fast at first rather than "medium"; how many
    seconds each step takes is UNVERIFIED (checklist item 69).
  - **Sun avoidance is not checked separately**: the search stays within
    the radius of a target that was already a legal GoTo, and runs at
    night. The horizon limit, slew bounds and cord wrap are checked per
    point.
  - **The target is the last GoTo's,** which is what "a map target is
    selected" means once a GoTo has missed it.

**Not adopted:** a generic affine or 3-D rotation fit (176.2 uses the
physical terms instead), and an audit of motor units (the app does not
command motor counts).

## Order and size

176.0 first, because one night of its numbers decides how much of 176.2 is
needed. Then 176.1 and 176.3, which are small and independent, then 176.5
(LOCATE is useful at once, whatever the model ends up doing), then 176.2,
then 176.4. In all, about two M and three S PRs.

## Docs

- PHASE-STATUS gets row 176.
- The Help gets a GOTO section on the pointing model.
- Checklist items:
  - one night with 176.0 slewing away and back;
  - after 176.2, six aligns then a slew back two hours later.
