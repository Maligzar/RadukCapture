# What needs a clear night

Written 2026-10-11, at Phase 88. This is the debt that cannot be paid on
the bench: numbers calibrated against a simulator that has no atmosphere
and no real sensor, and code paths the real camera has never executed.

Everything here already works in the emulator. That is the problem — the
emulator is where these numbers came from, so it agrees with them by
construction.

**For 2026-12-17:** [`Sky-Night-2026-12-17.md`](Sky-Night-2026-12-17.md) puts
every item merged since the 2026-12-11/12 night in the order the sky allows.

**Order matters.** Items 1–3 should be settled before a serious capture,
because each one can silently bias everything recorded afterwards.
Items 4–9 can be checked whenever there is a spare minute.

**Items 1–3 now report themselves.** They used to require watching a log
for a condition you had to know to look for, which is a poor way to find
out that every frame of a session was mis-scaled. The app now measures all
three and says so when they are wrong — so for those, "doing the item" means
reading one line rather than running a procedure.

**Every number these items would check is listed in
[`UNVERIFIED.md`](UNVERIFIED.md)** (phase 155.2), generated from
`UNVERIFIED(item N)` tags in the source. When an item is done, confirm or
change the value, remove its tag, and run `python tools/unverified_report.py`.
Item numbers are referenced by those tags, so renumbering an item breaks
the build until the tags follow.

---

## 1. `SHARP_CEIL = 1000` — the one that biases everything

**File:** `src/core/Sharpness.h:193`

Every sharpness percentage, the seeing score, the capture quality gate
and the autofocus curve are all scaled by this one constant. It has been
wrong twice already, and both times the symptom was not obvious:

- `8000` was tuned against a sharpness kernel that turned out to be
  measuring colour, not detail.
- `100` was then calibrated on a **noiseless** emulator frame where
  at-focus variance is about 45. Switch on 10 DN of sensor noise, which
  any real camera has, and at-focus variance is about 610. The gauge
  pinned at 100% across three consecutive autofocus samples, the peak
  became a plateau with no curvature to fit, and autofocus went from 19
  steps off true focus to 500 steps off.

`1000` was chosen to leave headroom for a noisy real frame. It has never
seen one.

**The app now watches this itself.** After about three minutes of imaging it
writes one of these to the log if the ceiling is wrong, and says nothing if
it is right:

```
[SHARP] CEILING TOO LOW: 231 of 400 readings at or above 95%. The curve is
        clipped and autofocus cannot find a peak - raise SHARP_CEIL
[SHARP] CEILING TOO HIGH: 377 of 400 readings at or below 10%. Almost all
        resolution is being thrown away - lower SHARP_CEIL
```

It waits 400 samples on purpose, so the low readings during a focus sweep
cannot trigger it, and it says each thing once.

**To judge it by eye instead,** get a planet roughly focused and watch the
`[SHARP]` log line through a focus sweep.

| What you see | Meaning | Action |
|---|---|---|
| `pct` reaches 90–100 and sits there | ceiling too low, curve is clipped | raise `SHARP_CEIL` |
| `pct` never exceeds about 10 | ceiling too high, all resolution lost | lower `SHARP_CEIL` |
| `pct` sweeps smoothly across roughly 5–80 with a clear peak | correct | leave it |

Only the **shape** of the curve matters to autofocus. The ceiling just
has to not flatten it.

## 2. Guide rate in `rig.ini` — now measured and reported

**File:** `src/core/RigConfig.h:162` (`GuideRateArcsecPerSec = 7.5`)

Pulse sizing and the drift readout both depend on this. The tracker
measures the real rate during calibration and compares, but **until
today that comparison was a `printf`, which reaches nothing in a GUI
build** — so the one diagnostic that tells you the value is wrong has
been invisible for its whole life. It is now part of the calibration
message, which goes to the log and the session log.

**What to do:** run `[CENTROID]` through to calibration once and read the
line. It now ends with:

```
guide rate measured 7.41"/s vs rig.ini 7.50"/s
```

and appends `<- WRONG, set GuideRateArcsecPerSec` if they differ by more
than 2×. Put the measured value in `rig.ini` either way.

## 3. Plate scale — a calculated number, never checked against the sky

**File:** `src/core/RigConfig.h:136` (`PlateScaleArcsecPx = 0.203`)

Derived from 2032 mm focal length and 2.0 µm pixels. The real figure
depends on where the camera actually sits in the light path, and feeds
the ADC figure, the drift readout and the overlay scales. The owner's train
has a Celestron T-Adapter for 8" SCT (part #93644) in place of the stock
visual back (noted 2026-12-12), so the true figure may differ slightly from
the calculated one.

**The app now reports this itself.** A solve knows the true field width, so
it knows the true scale. Every successful solve logs the comparison, on all
four solve paths since 2026-11-01 (before that only the auto-solve on lock
did, so this instruction could not have worked from the `[GOTO]` button):

```
[GOTO] Plate scale: solved 0.2061"/px vs rig.ini 0.2030"/px (1.53% out), focal length 2002 mm
[GOTO] Plate scale: solved 0.2480"/px vs rig.ini 0.2030"/px (22.17% out), focal length 1663 mm
       <- set PlateScaleMeasuredArcsecPx to the solved value
```

**Before the night: install ASTAP's D80 database** (added 2026-11-11). The
full sensor is about 0.12° high, which is under the floor ASTAP rates even
D80 for (0.15°; D50 is 0.2°). H18 is the older database D80 replaced. Pick a
star-rich field, an open cluster in the Milky Way, rather than a lone bright
star. See `research_notes/Data-Sources-2026-11-11.md`, finding 2.

**What to do:**

1. Full sensor at bin 1, not a ROI. A 640x480 crop is about 0.03° and is
   unlikely to hold enough stars, and a binned frame reads double.
2. Focus properly and write down the EAF position. An SCT's focal length
   moves with focus, so the number belongs to that position, and the log
   line does not carry it.
3. Solve three different fields (`[GOTO]` → solve) and read the line each time.
4. If they agree, put the figure in `PlateScaleMeasuredArcsecPx` (not
   `PlateScaleArcsecPx`, which is no longer read back once the measured key
   is in rig.ini), restart, and solve
   once more: it should read close to 0%. If they disagree, do not change
   anything; a scale that moves between fields is a finding in itself.

Anything over 5% is flagged, but a smaller agreed correction is still worth
making, since the figure is otherwise a calculation.

**If solves keep failing on good stars:** ASTAP's `-fov` hint is built from
this same rig.ini figure, so a badly wrong scale can look like "no solve".
That is unproven, and it is the one case this line cannot report. Try the
frame in ASTAP by hand with `-fov 0`. The app also asks ASTAP to downsample 2x
(`-z 2`), which throws away the faintest stars in a field already short of
them; by hand, try `-z 1` too.

---

## 4. Code paths the real camera has never run

The emulator cannot reach any of these, so they are verified only by
their own clamp logic.

- **`FULL` at the true 3840×2160.** The emulator streams at most
  1280×960, so only the clamping path has ever executed. On the real
  camera `FULL` should give the whole sensor at origin (0,0), and the
  log should read `3840x2160`, not a clamp.
- **16-bit capture end to end.** The format bar offers it, the pipeline
  handles it — but no real RAW16 frame has been through it. Record a
  short 16-bit SER and confirm the file opens in your stacker with the
  expected bit depth.

  **This was outright broken until 2026-10-13 and is worth re-reading.**
  The RECORD button passed a hardcoded 8 as the bit depth, so in 16-bit
  mode the write buffer was sized at half what the camera sends. Every
  frame was rejected as too large, the writer consumed nothing, and the
  capture produced a **0-byte SER** while the UI showed it recording
  normally — right frame count on screen, nothing on disk. In 8-bit the
  hardcoded value happened to be correct, which is why it survived this
  long. Fixed, and verified in the emulator at 194 frames / 455 MB
  where it previously wrote 0 bytes. Still unproven against the real
  camera, which is why this item stays.
- **The 530 MB ring at full sensor.** 64 slots × 8.3 MB. Allocation
  succeeded in the emulator at smaller sizes; at full sensor on the real
  camera, watch `BUF` and `LOST` in the status bar for the first minute.

## 5. Dark and flat masters — the emulator has nothing to simulate them with

**File:** `src/core/CalibrationFrames.h`

The arithmetic is unit-tested against cases with known answers, and the
load/validate/apply path is verified in the app. But the emulator has no
covered-scope mode and no vignetting, so the masters have never been
built from a real sensor.

**What to do:**

1. Cover the telescope, press **DARK**, wait for 32 frames.
2. Uncover, and look at the preview. Hot pixels should be gone and the
   background slightly darker. If the image goes black, the dark was
   taken with light still reaching the sensor.
3. The status line should read `Cal: dark ON`. If it says
   `off(wrong resolution)` you changed format since building it.
4. For the flat: an evenly lit surface, press **FLAT**. Corners should
   brighten relative to centre, and **colour should not shift** — the
   flat is normalised per Bayer position precisely to avoid that, and a
   visible colour cast after enabling it means that is not working on
   real data.

## 6. Thresholds tuned on synthetic frames

Each of these was chosen against emulator output and is plausible rather
than measured.

| Constant | File | What to watch |
|---|---|---|
| `PERCENTILE = 0.85` | `QuickLookStacker.h:51` | The stacker keeps the best 15%. On real seeing, does the stack visibly beat a single frame? If it admits almost nothing, the gate is too tight. |
| `COLD_START = 32` | `QuickLookStacker.h:50` | Frames before it starts judging. Too few and the threshold is set by a bad sample. |
| `MAX_SHIFT = 64` | `QuickLookStacker.h:54` | Alignment range in superpixels. Real seeing jitter is 10–25 px; if frames are rejected as "planet jumped", this is too small. |
| `CENTROID_MIN_PEAK = 20` | `FrameAnalyzer.h:65` | Below this a frame is treated as noise. A faint target at high altitude may sit under it and report "too faint" when it is usable. |
| `SPEED_WINDOW_S = 2.5` | `MotionMonitor.h:50` | Speed averaging window for the motion plot. |

## 7. Night vision, read at the eyepiece

Verified on the bench by measuring the rendered windows -- the control panel
and status bar go to 0% blue, the toolbar to 3.5% (label anti-aliasing). What
the bench cannot answer is whether it is **dark enough in practice**: whether
the red is deep enough to keep dark adaptation through a session, and whether
the accent colours converging to one red actually costs anything when reading
the panel at night.

**What to do:** work a full session with it on. If the screen still feels
bright, the tint is a one-line change in `Theme::NV` (`src/gui/Theme.h`) --
the green component is currently a tenth of the luminance and can go to zero,
and the luminance itself can be scaled down.

(The mid-session overlay gap noted when this was written is fixed — the
preview overlays now follow a toggle without a restart.)

## 8. The motion plot's camera source

**File:** `src/gui/MotionMonitor.h`

The mount source is proven. The **camera** source — deriving motion from
the tracked centroid rather than from mount reports — has only ever seen
a simulated planet on a simulated mount.

**What to do:** lock onto a real planet, switch the plot to CAMERA, and
give the mount a single FINE nudge. The trail should move by roughly the
commanded amount. This is the feature that exists to answer "did that
small command do anything", so it needs to be right.

## 9. AutoStakkert — was "known broken", and is not

**Withdrawn 2026-10-18. It works.** This section used to say
AutoStakkert would not start on this machine, that it parsed every
option and then never began processing, and that the next steps were a
reboot and a reinstall.

It was re-measured instead. Three runs on the same 158 MB recording,
with no reinstall and no reboot in between: standalone 51.4 s, through
the app's own launch path 50.4 s, and through the app's path again with
AutoStakkert already open 57.0 s — all three logging `Processing
started` about half a second after `started...`, which is the signature
of a working run.

What caused the original failure is unexplained and no longer
reproducible. One trap is worth carrying forward, because it looks
identical to the real thing: launched from Git Bash or another MSYS
shell, the `/switches` are rewritten into paths before AutoStakkert
sees them, and it then starts and sits. The log tells them apart — a
mangled launch shows **no `command line ...` lines at all**, where a
genuine failure-to-begin logs every switch and then stops. Reproduce
from PowerShell or `cmd`.

`AutoStackOnStop` still ships off, but for its own reason now: stacking
is minutes of CPU on the capture machine and should be opted into.

Not a night-sky item. Kept here only so the old claim is not found
again and believed.

## 10. Auto-exposure — restructured on the bench, unproven anywhere

**Files:** `src/core/AutoExposureAssistant.h`, `src/core/FrameAnalyzer.cpp`

Reported from a live session on 2026-10-12: AE cycles through settings
and never settles. The session log showed why, and it was arithmetic
rather than tuning:

```
AE: ↑ Exp 8 → 11 → 15 → 21 → 29 → 40.00ms      exposure to its ceiling
AE: ↑ Gain 100 → 182 → 248 → 338 → 461 → 570   then gain to maximum
AE: ↓ Exp 40 → 36 → 32 → 29 → 26.00ms          then unwinding again
```

AE drove the **frame mean** to 127-178 DN. A planet is a small bright
disc on black sky, so the frame mean sits in the low tens however the
planet is exposed — the target was unreachable, so the controller went
to both ceilings, clipped, got cut back by the clip emergency, and went
round again.

It now drives `highlightDN`, the 99.9th percentile of luminance — the
brightness of the brightest real thing in the frame — toward 185-215 DN.

**None of these numbers has met a real sensor, and the restructured loop
has not yet been watched through to a settle even on the bench.** What
needs checking, in order:

1. **Does it settle at all?** Turn AE to AUTO on a real planet and watch
   `[AE]` in the log. It should converge within a few ticks and then sit
   on `AE: OK hi NNN DN`. If it walks to a ceiling again, the target is
   still unreachable for that target's size.
2. **Is 185-215 DN right?** Too high and seeing will clip the planet on
   good moments; too low and you are throwing away dynamic range. Judge
   it by the histogram panel: R, G and B should all stop short of the
   right edge with the clip percentages reading 0.0%.
3. **Is the 99.9th percentile the right one?** It assumes the planet is
   at least 0.1% of the frame — about 1200 superpixels, so a disc 40px
   across. True for Jupiter and Saturn at this focal length, marginal
   for Mars away from opposition, wrong for Uranus. If AE behaves oddly
   on a small target, this is the first thing to suspect.
   `AnalysisResult::HIGHLIGHT_PCTILE` is the one constant to change.

AE's commentary now reaches `raduk_log.txt`. Every one of its
diagnostics used to be a `printf`, which a GUI-subsystem build discards
— so the running explanation of what AE was doing had been invisible for
its whole life, including while it was oscillating in the log above.

## 11. Histogram against a real sensor

**File:** `src/core/FrameAnalyzer.cpp`. Bench half done - see
`docs/HISTOGRAM-ACCURACY.md` and `tests/histogram_accuracy.cpp`.

The arithmetic is settled on the bench: channel assignment is correct,
clip percentages count what they claim in both 8- and 16-bit, and the
left-aligned RAW16 handling is right. Every one of those checks ran
against frames with **no noise at all**, which is the part sky fixes.

What to look at on a real target:

1. **Gr/Gb imbalance.** The analyser averages the two greens, so the
   histogram cannot show a split between them. If the colour looks off
   in a way the histogram does not explain, this is a candidate, and it
   needs a real sensor to appear at all.
2. **Does the G row look narrower than R and B?** It will, slightly, by
   construction - averaging two samples denoises only that channel. Worth
   seeing how large the effect is on real data before deciding whether
   to change it.
3. **Clip onset.** Saturation near full well is not sharp on a real
   sensor the way it is on a synthetic frame. Check that the clip
   percentage starts moving before the highlights visibly block up.
4. **The 99.9th-percentile highlight** that auto-exposure now drives.
   It assumes the planet is at least 0.1% of the frame - fine for
   Jupiter and Saturn here, marginal for anything smaller.

---

---

## 12. ADC alignment — only once there is a corrector to align

Dormant until one is bought. `ADC fitted` on the READY screen is off, so
the window, the preview arrow and the FOCUSER readout are all dark.

The arithmetic is settled on the bench — `tests/adc_alignment.cpp`
drives it with synthetic mosaics whose answer is known by construction,
and on a dispersion-free target it reads 0.01″ against a 0.05″ floor.
What the bench cannot answer:

1. **Does the residual actually fall as the prisms turn?** Everything
   above establishes that the number is the displacement in the frame.
   Nothing establishes that turning an ADC moves it the way the guidance
   text claims, because there has been no ADC to turn. The first night
   with one: point at something bright at 25-30° altitude, open
   `Shift+A`, and confirm the residual falls toward zero rather than
   wandering.

2. **Is the sense of the guidance right?** "Spread the prisms further
   apart" versus "back the prisms off" is derived from which side of the
   zenith axis the residual sits on. The geometry says blue toward the
   zenith is undercorrected. One real adjustment confirms or inverts it,
   and getting it backwards would have you turning the wrong way with
   the number telling you so only after the fact.

3. **Is 0.15″ the right threshold for ALIGNED?** It was chosen as
   roughly the seeing floor, so below it there is nothing left to chase.
   On a poor night the real floor is higher and the window will keep
   saying there is work to do.

4. **Does a real sensor's noise hold the measurement steady?** Every
   bench number came from frames with no read noise at all. The rolling
   median over 45 frames exists for exactly this and has never been
   tested against real noise.

5. **Does it work on a star as well as a planet?** Edge matching was
   chosen because the limb is the colour-neutral feature on a disc. A
   star has no limb, only a seeing-blurred profile, which should work
   but has not been tried.

## 13. The capture pipeline at real frame rates — **EXERCISED ON THE BENCH 2026-10-17**

> **This no longer needs a clear night to de-risk.** The emulator's
> 20 fps cap came off (P4.3), and with it the premise of everything
> below — the 62 ms "render cost" was `sleep_for` rounding to the
> Windows timer tick, not rendering.
>
> Measured end to end, with a real recording written to the capture
> drive:
>
> | | format | rate | throughput | dropped |
> |---|---|---|---|---|
> | Run 1 | 1280×960 | 57 fps | 67 MB/s | **0** |
> | Run 2 | 3840×2160 | 37 fps | **293 MB/s** | **0** |
>
> Run 2 is 4398 MiB in 15 seconds — 556 frames, every one of them in
> the file — and it is sitting on the disk's own measured ceiling of
> 292 MB/s. The run-sized write buffer and the SER writer both held.
>
> **What still wants a real night:** nothing about throughput. What is
> left is whether a real ASI678MC over real USB behaves the same, and
> that is a different question from whether our side keeps up. It does.
>
> **2026-11-13, phase 146:** that question needs no night at all. Every
> run now logs a `[CAPTURE] Frames:` line accounting for each frame it
> did not keep (the camera or USB, the gate, our buffer, or an
> unreported gap in the frame times), and `ser_drop_audit` does the
> same for any SER. The indoor procedure is in the help, under *Where
> every frame went*: five capped runs, about 30 minutes.
>
> **One thing worth knowing before you try the full sensor in the
> field:** the write buffer sized itself to 1000 slots = **7910 MB of
> RAM** at 3840×2160. That is the `RAM_SHARE = 0.5` rule working as
> designed, but it is a lot of memory to commit, and it is pre-touched
> at allocation.
>
> **And the frame rate is exposure-bound, not pipeline-bound.** Both
> runs above were capped by the profile's 17.5 ms exposure, which is
> 57 fps and no more — on the real camera too. Reaching 120 fps at
> 1280×960 needs an exposure at or under 8.3 ms. That is a real
> constraint of the rig, not an artefact of the bench.

## 14. Click to recentre, on the sky

Added 2026-10-18, and cited by `RadukCapture-Architecture.md` before it
existed here — which is why it is written down now.

`Ctrl`+click a target and the mount puts it in the middle. The
arithmetic is gated on the bench: `tests/recentre.cpp` solves the
pulses and pushes them back through the measured matrix for a square
camera, one rotated 90 degrees, a mirrored one and a skewed one, and
every click lands within a pixel of centre.

None of that is the question a night answers. **The matrix itself comes
from a real guide calibration on a real star**, and no bench test can
produce one. What a clear night settles:

- that a click lands the planet in the middle **first time**, not after
  three tries;
- that the ten-second pulse ceiling is the right place to stop and say
  "slew instead" — too low and ordinary recentres get refused, too high
  and a mistaken click walks the target out of frame;
- that the alt-az cos(altitude) rescale holds near the zenith, where
  the azimuth response collapses.

Record what the notification bar said and what actually happened. A
click that works is one line; a click that overshoots is the useful
measurement.

---

### The original entry

### 13 as it was first written — superseded, kept for the record

**The largest untested surface in the app, and the one with the most to
gain.**

Everything about recording has only ever run at 15–20 fps, because that
is all the emulator can render — measured at 62 ms per synthetic frame,
against a hardcoded 50 ms cap it already overruns. The real camera is
specified far above that at 1280×960. So the entire write path has been
exercised at roughly a seventh of its working rate.

Two changes landed on 2026-10-14 off the back of that, and neither has
seen a real frame:

- **Recording moved off the render loop onto the capture thread.** It
  used to take one frame per render pass via `GetLatestFrame()`, and
  `Window::Run()` ends in a `Sleep(1)` measured at 15.98 ms — so the
  loop capped near 62 passes a second before any rendering work, 40–55
  with it. Everything in between was overwritten in the ring and lost.
- **The write buffer is sized to the run** rather than a flat 512 slots,
  so a bounded capture can be held entirely in memory and the disk comes
  off the critical path.

### The one measurement that settles it

**Does the frame count in the SER match the camera's delivered rate?**

Record a fixed duration with the frame limit set high enough not to
intervene, and compare:

```
frames in the SER   vs   (FPS shown during capture) x (seconds recorded)
```

Before the change those two diverged and nothing said so — the missing
frames were overwritten in the ring, which is not a drop and was never
counted. They should now agree to within a frame or two. If they do not,
the decoupling did not take.

### What else to read off the same run

1. **What rate does the camera actually give?** At 1280×960 RAW8, and
   again at RAW16. Nobody here has ever measured it. Every throughput
   figure below is quoted against guesses until this exists.

2. **Does `BUF` stay near zero?** The status window shows buffer
   occupancy. Near zero means the drive is keeping up. A steady climb
   means a sustained deficit, and the rate of climb is the size of it —
   that is the number worth writing down, not the fact that it climbed.

3. **Does `DROPS` stay at zero?** Non-zero means the buffer filled,
   which with a run-sized buffer means the drive fell behind for longer
   than the whole run. Note the drive, the format and the rate.

4. **Does the frame limit land exactly?** Ask for 3000 and count 3000.
   The limit used to be checked against frames *written* rather than
   frames *taken*, which overshot to 40 on a limit of 5 once submission
   outran the writer. Fixed and unit-tested, but the test drives it with
   synthetic frames and a 320×240 slot.

5. **Does the preview survive it?** The render loop no longer feeds the
   recorder, so at 120 fps it is displaying roughly one frame in three.
   That is the right trade and it should look no worse — but check it,
   because a preview that stutters at exactly the moment you are
   focusing is worse than a slower recording.

### What the bench already established, so the night need not

- The capture drive sustains **292 MB/s** writing frame-sized chunks the
  way `SERWriter` does, ranging **141–423 MB/s** second to second. At
  1280×960 that covers RAW8 to past 180 fps, and RAW16 to about 110.
  **Measured with the app idle**, though — not with five screens, the
  preview, the analyser and the assistant all running. Worth one
  re-check under real load.
- Per-frame sharpness scoring on the writer thread costs **0.079 ms**,
  about 1% of a core at 120 fps. Not a bottleneck.
- Submission from the capture thread costs **3.7 µs/frame**.

### Why this is worth a chunk of a clear night

Lucky imaging pays in frame count. Jupiter gives roughly three minutes
before derotation matters, and within that fixed window the only
variable that raises the stack quality is how many frames landed. At 120
fps that window holds ~21,000 frames; at the old ceiling, ~9,000.
Stacking the best 10% is 2,100 against 900.


## 15. The pixel readout's row order, which is a coin flip until a solve happens

Added 2026-10-30 with phase 47b. This is the shortest item on the list
and the only one whose answer is a single boolean.

Hover the cursor over the image and the tooltip now names the RA and
Dec under it. Every part of that arithmetic is gated by
`tests/pixel_wcs.cpp` except one, and the one is not gateable here:
**FITS counts image rows from the bottom and a frame buffer counts them
from the top**, and whether ASTAP applies that flip to the top-down BMP
it is handed is not something a machine without ASTAP can find out.

It is a named flag, `PlateSolution::fitsBottomUp` in
`src/sky/PixelWCS.h`, defaulted to the FITS convention, and both
settings are pinned by tests. If it is wrong, the readout is reflected
about the frame's centre line: Dec runs the wrong way and the error
grows with distance from the middle, which is exactly the shape of a
pointing error and will not announce itself.

**The measurement, which takes about two minutes:**

1. Plate solve any field.
2. Hover near the TOP of the image and read the Dec. Hover near the
   BOTTOM and read it again.
3. Toward the top of the frame, Dec should be **higher** on an
   unmirrored, unrotated setup.

If it runs the other way, flip the default of `fitsBottomUp` and note
it here. One field, one line.

**Free with the same run, and worth more:** the rose in the top-left
draws two pairs of arrows. The amber N/E pair comes from the solve. The
green `jE`/`jN` pair is the measured guide calibration, so it owes
nothing to any convention. They should point opposite ways, because
driving the scope east slides the field west. If they disagree by more
than 25 degrees the overlay prints `ROSE nn° OFF` and the solve's
parity or the row order is wrong. **That warning appearing is the
finding**, so write down the number.

(The rose needs a guide calibration to show its green half, so this
pairs naturally with item 14.)

---

## Data, not code: five saved profiles hold the wrong resolution

Not a sky test, but it will bite on the night and takes a minute to fix.

`SAVE` records the live resolution, and the emulator used to force
1280×960 whatever was asked. So five of the eight profiles on disk hold
1280×960 instead of what their defaults intend:

| Profile | On disk | Intended |
|---|---|---|
| Jupiter, Saturn, Mars, Venus | 1280×960 | 640×480 |
| Moon | 1280×960 | 1920×1080 |

This was inert until Phase 85, when loading a profile started applying
its format. Now selecting Jupiter gives 1280×960 rather than the 640×480
that exists for the frame rate.

**Fix per profile:** load it, press the right resolution button, press
`SAVE`. Or leave them if 1280×960 is what you actually want — they may
be deliberate, since `[ROI]` crops to exactly that.

---

## 16. The visual system, in a dark room, which is the only venue that counts

Added 2026-10-31 with phase 96.3. Nothing on this item is a defect to
hunt. Phase 96 made three rounds of changes that a bench can prove
correct and cannot prove *right*, and this is the look taken outside.

**What a test already settled**, so there is no point re-checking it by
eye: the night palette's ordering, the type ramp's separation, the
elevation ordering, the letterbox geometry, and that a shadow's alpha is
identical in both modes. All gated.

**What only your eyes can settle.** Press `N` for night vision and look
at each of these:

1. **Is danger now the loudest thing on screen?** 96.1 moved `ACCENT4`
   to the top of the ladder at 240, up from a derived 103. In the old
   build the capture and danger colour was *sixty per cent dimmer* than
   the labels you are meant to skim. If it now shouts too much, the
   ladder's top is a number in `Theme::detail::kNightLadder` and it is
   one edit.

2. **Open the share view (`Shift+V`) on a bright target.** The caption
   now sits on a gradient scrim rather than straight on the image. On a
   full-frame Moon the old white-on-white was the case that justified
   it; check it has not become a black bar on a dark planetary frame
   instead. `audience::SCRIM_PEAK_ALPHA` is the dial.

3. **Letterbox something.** Select a small ROI so the image does not
   fill the screen, and check the corner marks read as a frame edge
   rather than as decoration. They exist because a dark frame centred
   in a black field has no visible boundary from three metres back; if
   that is not a problem you actually have, say so and they come out.

4. **Start recording and look at the REC capsule.** This is the one with
   a measured defect behind it: as a literal colour it derived to 86,
   where the ladder puts danger at 240, so in night vision the recording
   light was *dimmer than the caption beneath it*. It should now be
   unmissable.

5. **Open the object panel (`Shift+O`) on a planet, then on a deep-sky
   target.** The figures are raised cards now. Check the labels did not
   grow too far — they moved from 0.52 em to the ramp's smallest step,
   which is a thirty per cent jump, and `APPARENT SIZE` in a four-card
   row is the string most likely to crowd.

6. **The object's name.** `Type::DISPLAY` exists so this did not shrink.
   Confirm it is the same size it was, because if it is not, the ratio
   that was supposed to preserve it is wrong.

The honest position: the arithmetic is right and the taste is untested.
Anything on this list you dislike is a token in `Theme.h` or a constant
in `AudienceLayout.h`, which is the whole reason they are tokens.

---

## 17. The warning tiers, which were inverted in the dark until phase 96.4

Added 2026-10-31. Unlike item 16 this one is **not** a matter of taste.
It is a measured defect that was live in every build until now, and the
first thing to do with night vision on is confirm it is gone.

**What was wrong.** `ACCENT4`, the capture and danger token, is
`RGB(255, 59, 92)`. Eleven indicators across four files spelled
`RGB(255, 60, 90)` instead — one green unit and two blue units away.
`NightLuminance` keys on the RGB bytes, so a near-miss falls silently
through to the derived value, and those eleven painted at **103** where
the token is designed at **240**.

Worse, the status window's three warning tiers were *all* literals in
the same ternary. In night vision they read:

| Tier | was | now |
|---|---|---|
| critical | **103** | 240 |
| caution | 175 | 110 |
| good | 150 | 170 |
| secondary labels | 134 | 80 |

**Critical was the dimmest of the four.** The order was close to
reversed.

**What to check, with `N` pressed:**

1. **Start a recording.** The REC indicator on the status window should
   now be the brightest thing on the screen. It was previously dimmer
   than the labels beside it.
2. **Fill a disk or a write buffer** (or just read the thresholds in
   `StatusWindow.h`): below 20 GB free and above 80% buffer should both
   shout. Between 20 and 100 GB, and 50 to 80% buffer, is the caution
   tier.
3. **The mount's state lamp.** Its rim used to be a 35% blend toward
   white, which put **89 units of blue** into a night-vision display on
   the one surface read from the eyepiece. There should now be none at
   all. If the lamp looks flat rather than lit, `Theme::HighlightOver`'s
   half weight is the dial.
4. **The AUTO FOCUS and RECORD buttons.** Both are raised inside their
   own rects now, RECORD a level higher than the rest because its state
   has to be readable without looking for it. If either reads as a
   1990s bevel rather than as depth, the highlight is too strong
   relative to the shade.

### The decision this leaves you

`ACCENT3` (mount, live) is designed at 170 and `ACCENT2` (EAF,
secondary) at 110, so **"good" is now brighter than "caution"**. For a
warning tier that is backwards, and it is backwards because the ladder
was designed around device roles and the warning system borrowed it.

Fixing it means a caution rung between danger and primary text, and the
ladder is full: 240 down to 80 at the 24-unit minimum holds seven rungs
and six are taken, so inserting one re-spaces every signal and changes
the whole operator look in the dark. That is your call, not a side
effect of a palette pass, so 96.4 did not make it.

**What is still outstanding (96.4b).** Six near-identical font sizes
(11 through 16) still want collapsing onto the three ramp steps, and
the spacing literals onto `Space::`. Not done here because
`ControlPanel.cpp` has six measured-text calls in 2424 lines — it lays
out by hard pixel offsets, so growing a label inside a static sized to
fit clips it, and nobody in a container can watch that happen. Every
off-ramp site is marked in the source with `96.4b` and the step it
wants, so it is mechanical once you have the screen in front of you.

---

## 18. The first lunar mosaic, and whether the drift budget survives an 8SE

Added 2026-10-31 with phase 97. **Numbered 18, not 17:** item 17 was in
flight on a separate branch when this was written, and two items sharing
a number would have been worse than numbering around it. Both are here
now.

Phase 97 computed the whole framing problem and has not seen the Moon.
Everything below is arithmetic checked against almanac figures, which is
not the same as having done it.

### The numbers to confirm

| | |
|---|---|
| Full sensor at 0.203″/px | 12.99′ × 7.31′ |
| Moon tonight | 29.4′ to 33.5′, so 2.4 frames wide and 4.2 tall |
| Panels at 20% overlap | 3 × 6 = **18** |
| Drift under sidereal | 0.55″/s = **2.71 px/s** |
| Deadline before the overlap is gone | **80 seconds** |

1. **Confirm the apparent diameter against an almanac.** The app now
   computes it; check tonight's figure against Stellarium or any
   ephemeris. The series should be within about 0.5″. If it is out by a
   factor of two, the diameter and the semidiameter have been confused
   somewhere, which is the error the test exists to catch and would
   mean the test is checking something other than what ships.

2. **Watch the drift with sidereal tracking on.** Point at the Moon,
   leave the mount at sidereal, and time how long the limb takes to
   cross a known number of pixels. It should be 2.7 px/s. This is the
   measurement the whole phase rests on and it takes a minute.

3. **Then select the Moon as a profile and watch the log.** It should
   say `[PROFILE] lunar rate: set`. If it says `REFUSED by backend,
   still sidereal`, your ASCOM driver does not implement the
   `TrackingRate` property — which `ITelescopeV3` permits — and every
   mosaic plan below is void. Say so and the fallback becomes a
   different problem.

4. **Confirm the rate survives a GoTo.** This is the specific bug phase
   97 fixed: `GoToRADec` wrote sidereal on *every* slew, so setting
   lunar rate and then slewing to the Moon undid it. Set the rate, slew,
   and re-check the drift. It should be near zero now.

5. **Then select Jupiter.** The rate must go *back* to sidereal. Without
   that, the fix would drift Jupiter out at 0.55″/s — a bug introduced
   by the repair.

### Running one (97.5)

`Ctrl+Shift+M` starts a mosaic of the current target; the same chord
stops it. It will refuse, and say why, if there is no mount, no frame
yet, or the target has no measurable disc.

**Do the first one on a short target.** Pick something that needs three
or four panels rather than eighteen, so a problem costs a minute
instead of eight.

1. **Watch panel 1 finish, then panel 2 begin.** The log says
   `[MOSAIC] panel N of M recording`. Each panel is its own file.
2. **The thing to look for: do the panels actually MOVE?** The one
   failure that does not announce itself is a runner that believes a
   slew finished before it started and captures the same patch every
   time, producing a complete-looking mosaic of one panel repeated.
   There is a guard with a 1.5 s minimum and a test for it, but the
   only proof is eighteen files that differ.
3. **Press `Ctrl+Shift+M` mid-capture.** It should stop, and the file
   in progress should still be closed properly rather than left half
   written.
4. **Check the last panel against the first.** Over eight minutes the
   Moon moves 4.6 arcmin, and the runner recomputes every panel
   against where it is *now* — so the last panel should be correctly
   placed on the Moon, not 4.6 arcmin off it. If it is off, the live
   position is not reaching `Tick`.

### The real unknown: settle time

The 8.3-minute figure assumes **20 s of capture and 8 s of settle per
panel.** The capture time is yours to choose; the settle time is the
mount's, and nobody has measured an 8SE's settle after a 10′ slew at
this magnification.

If it is 20 s rather than 8, eighteen panels take 12 minutes and the
drift budget needs the lunar rate working rather than merely set. If it
is 3 s, there is room for more overlap.

**Measure it once:** slew one panel step and time how long until the
image stops moving. That single number decides whether lunar mosaics are
practical on this mount, and it is the one input to the plan that is
pure guesswork today.

### What not to bother with

A lunar mosaic at a **small ROI**. A 640×480 crop needs 432 panels,
which is 2.9 hours even after skipping the 56 that hold no Moon. The
answer is the full sensor.

### Solar

The arithmetic covers the Sun and the optics do not. An 8″ SCT pointed
at the Sun without a **full-aperture front filter** destroys the
corrector and the camera behind it; a rear-cell filter is not
sufficient, because the heat is concentrated before it reaches one.

---

## 19. The camera panel, under a cold hand at 2am

Added 2026-10-31 with phase 98, from your own reports. The arithmetic
behind all of it is checked by `tests/camera_panel.cpp`; what a test
cannot know is how any of it feels.

1. **The exposure slider is logarithmic now.** The Moon's 1-5 ms went
   from 6.7% of the travel to 25%, and every step is 2.53% whatever the
   value. Drag it and see whether the short end is now reachable
   without care. If the long end feels too compressed, the range is
   `EXP_MIN_US` / `EXP_MAX_US` in `src/core/ExposureScale.h` and the
   resolution is `EXP_SLIDER_STEPS`.
2. **Type an exposure.** There is an edit box beside the slider -- the
   camera section had no numeric entry at all before. Enter commits,
   Escape puts the old value back, clicking away commits. Type 500 and
   it should clamp to 60 and SHOW 60, not silently keep what it had.
3. **The preview now follows the drag**, applying about eight times a
   second instead of only on release. Watch for whether the frame rate
   dips while you drag -- that throttle is a guess at what the USB bus
   will take, and `EXP_LIVE_APPLY_MS` is the dial.
4. **The sliders are 20 px tall on a 24 px pitch**, up from 14 on 17.
   Six of them stacked three pixels apart was the geometry you were
   fighting. If the CAMERA section now feels too tall, `SL` in
   `RebuildControls` is one number.
5. **Arrow and Page keys work on every slider.** They moved 1 us and
   12 ms before, with nothing in between.

### Auto exposure

6. **Point at the Moon at about 2 ms and turn AE to AUTO.** Before
   this it would sit there reporting `AE: limit` and doing nothing --
   below 3.4 ms it could not make its own smallest legal correction.
   It should now converge. If it hunts instead, `expMinStepFrac` (1%)
   and `iGain` (0.50) are the two dials, and the status line will say
   `holding` rather than `limit` when it is genuinely waiting.
7. **Check what the status line says when it stops moving.** It should
   read `at maximum`, `at minimum` or `holding` -- never `limit` while
   nothing is at one.

### Recording

8. **Record a fixed number of frames and let it finish by itself.**
   The RECORD button must go back to RECORD. It did not before: the
   only thing that repainted it was a function with no callers.
9. **Watch the timer while it runs.** `REC mm:ss` with the time left
   beside it, exact on a time limit and marked `~` on a frame limit
   because there it is estimated from the rate actually achieved.
   After it ends the line should read `DONE mm:ss` rather than going
   blank.
10. **Then check the EAF and mount respond normally.** After a
    frame-limited run USB stayed throttled, because that stop path
    skipped the bookkeeping the manual one does.

### Layout

11. **Close a couple of panels, save the layout, restart.** They
    should stay closed -- and opening one afterwards should put it
    where you left it rather than at a default. Positions were saved
    before and state was not; `Placement` had no field for it.

87. **Full-screen windows stay full screen across a save** (2026-12-12,
    not yet tested on the rig). Put two panels full screen with F11 on
    two different screens (say the sky map and the share view), leave
    one ordinary panel windowed, press Ctrl+Shift+End, quit, relaunch.
    Both should come back filling the same screens, and F11 on each
    should drop it to its earlier windowed size, not to a framed window
    the size of the screen. The log should show `[LAYOUT] <role>:
    restored full screen` for each. A layout saved before this fix has
    no full-screen information, so save once more after updating.
    Before this, save only asked whether a window was maximised, and F11
    is not a maximise, so full screen was never written down.

88. **The panel screens swap round, windows and all** (2026-12-12, not
    yet tested on the rig). Set `rig.ini` `[Rig] ScreenRotateMinutes=1`
    to watch it. Each minute everything on the four panel screens should
    move one screen along: full-screen windows stay full screen, ordinary
    ones keep their size and place, and nothing on the main screen moves.
    F11 on a rotated full-screen panel should give its own window on the
    screen it is on, not jump back to where it started. Then, a turn or
    two in, press Ctrl+Shift+End, quit and relaunch: every window should
    come back on the screen you gave it, and the log should say how many
    turns along the rotation was when it saved. Put the interval back to
    15 afterwards.

---

## What is already verified against hardware

For contrast, so this list is not read as "nothing works":

- Serial port auto-detect, and the mount accepting its site and clock.
- Autofocus end to end, reported by the owner: slew to Mars, manual
  focus, then `AUTO FOCUS` produced a sharp result. **Not true of later
  builds (corrected 2026-12-10):** on 2026-12-05 with 3.3.166 the owner
  reported "Auto focus is not working" (REPORT 20261205_182641) and that
  it interrupted tracking and had to be aborted (20261205_224303). The
  sweep has since been replaced by phase 198's REFINE (item 82), not yet
  sky tested.
- The ADC dispersion model, checked two independent ways — an Edlen
  implementation written from scratch and a test program compiled
  against the shipped code, agreeing exactly across four filter bands
  and three altitudes.
- The calibration arithmetic, the readiness logic, the capture-format
  round trip and the session restore, all by unit test or by driving the
  real controls from outside the process.

20. **Panel open/closed state across a restart** (phase 101). Close two
    panels, leave two open with one of them maximised, press
    Ctrl+Shift+End, quit, relaunch. All four should come back exactly as
    they were, the maximised one still maximised, and the keyboard should
    be on the control window rather than on whichever panel restored
    last. The restore itself is not unit-testable -- it needs real
    windows -- which is precisely the gap that let phase 98 ship a
    one-directional fix.

21. **The object panel cross-fade, now that it has frames** (phase
    96.5). Slew between two targets with the object panel up and watch
    the transition. Before this it blanked and snapped back; it should
    now be a 450 ms fade. Then do it again while capturing, where the
    content poll drops to 2 s -- the fade should look identical, since
    it no longer depends on that poll for its frames.

22. **The confirmation toast's fade** (phase 96.5). Trigger any
    confirmation. It should fade in over about 150 ms, hold for five
    seconds, and fade out. Clicking it should still dismiss it at once.

23. **The two buttons that did nothing** (phase 102). *On the emulator this
    is now `tests\scenarios\buttons.scn` (phase 125).* On the control
    panel, press **POINT SOLVE → SYNC**: it should report a real
    outcome, including its refusals ("No frame yet", "ASTAP not found",
    "Solve already running"). Before this it was completely inert, not
    even showing "Plate solving...", because the status line sat inside
    a null check on a callback nobody had set.

    Then press **PLANET LOCK**. It should light only once acquisition
    actually starts, and a refused acquire should leave it unlit with
    the reason in the notification bar. Before this it lit itself
    regardless and reported PLANET LOCK ACTIVE over a tracker that was
    doing nothing.

24. **Emergency stop disengages the lock** (phase 102). *Emulator:
    `buttons.scn`, which found Escape leaving PLANET LOCK lit (fixed in 125).* Acquire a
    planet, confirm PLANET LOCK is lit and guiding is live, then press
    emergency stop. The lock must drop and the guiding corrections must
    stop. Before this the stop cleared the button and told the tracker
    nothing, so the thing issuing corrections carried on while the UI
    read off.

25. **The GoTo, help and AI chat windows keep a closed state** (phase
    101b). These three were the ones the restore never held, because a
    loop in the startup wiring force-showed them unconditionally long
    after the restore pass had run. Close all three, press
    Ctrl+Shift+End, restart: all three should stay closed. Then delete
    the layout file and restart: all three should come back open, which
    is the first-run default and is deliberate.

    The log now says which pass did what. Look for two
    `[LAYOUT] panel state` lines, one `(startup)` and one `(final)`.
    The `(final)` pass should be a no-op; if it reports a panel
    changing state, something added during startup is still fighting
    the restore and the log now names it.

26. **Jupiter's info panel stays inside the window** (phase 103). Put
    Jupiter on the object panel. Its narrative used to run off the
    bottom of the screen; it should now sit wholly inside the panel, at
    a slightly smaller body size than a short target like a star gets.
    Check a couple of others for comparison -- Saturn and M42 have long
    narratives too, and a star has almost none, which should still be
    drawn at the full size.
    *Emulator: `panels.scn` (phase 129).*

    Two separate things are being checked. The text should FIT, which
    is the sizing; and nothing should be drawn outside the panel even
    if it does not fit, which is the clip. To see the clip on its own,
    make the window very short: the text should be cut off cleanly at
    the edge rather than spilling over it.

27. **A long target name on the share view** (phase 104). This is the
    audience screen, so it is the one worth being fussy about. Set a
    target with a long name -- type one into the GoTo box, the longer
    the better -- and bring up the share view.

    Before this, two separate things went wrong at two different
    lengths. Past about 53 characters the name wrapped, and its second
    line landed on the detail line beneath it, outside the dark scrim
    that is meant to back the caption, at the very bottom edge of the
    screen. Past 95 characters the name vanished altogether: the
    conversion into a fixed buffer failed rather than truncating, and
    the caption drew nothing.

    It should now stay on one line at a slightly smaller size, and only
    if it is far too long should it end in an ellipsis. Check an
    ordinary name too -- "Jupiter" must still be drawn at full size,
    since an over-eager fit that shrinks every caption would be a
    regression of its own.

28. **The recording timer actually counts** (phase 105). Start a
    frame-limited capture -- the planetary default -- and watch the
    panel. "REC 00:00" should advance a second at a time. It never did:
    the elapsed figure was only written inside the time-limit branch,
    so a frame-limited run left it at zero for the whole capture.

    Then check the two things either side of it. During the run the
    "~m:ss left" estimate should appear once there is a second of run
    to estimate from, since it divides by elapsed and could only ever
    have been wrong while elapsed was zero. After the run the panel
    should say how long it ran, and that figure should stop, not keep
    climbing.

29. **FITS in the programs that will read it** (phase 106). `astropy`
    has read real cubes from this app, and that says the file is valid
    FITS. It does not say a stacker reads it the way it was meant.

    Install Siril if it is not here, make it the program for `.fits` in
    Windows, record a short FITS run and press `Shift+K`. Three
    questions: does it open as a sequence, is the frame count the one
    the recording reported, and are the colours right after debayering?
    Red and blue swapped means a reader is taking the rows from the
    bottom, whatever `ROWORDER` says, and that is the finding to report,
    with the program's name.

    AutoStakkert: the owner confirmed by hand on 2026-11-01 that it
    opens a cube. Its headless switches do not process one, so `K` and
    `[STACK]` open the window instead. Check the stacked result is
    right-way-round in colour.

30. **The two controls phase 106 left untried** (phase 106). With `FITS`
    selected, `[STACK]` should open AutoStakkert's window with the cube
    loaded. With `AutoStackOnStop=1` a FITS run should only leave a
    notice, and no window should appear.
    With `SER` selected, `[STACK]` should stack as `K` always has.
    `Shift+K` should open each file type in its own program, and a type
    with no program should say so on the notification bar. The toolbar
    should still fit, with `EXIT` and the format buttons in place. Ask
    the assistant what was captured tonight, once it is answering again:
    `.fits` files should be in the list.

31. **ROI following on the real camera** (phase 107). The emulator proves
    the logic and cannot prove the SDK. Lock a planet on a 640x480 crop
    with `[FOLLOW]` on, nudge the mount off target, and read `[FOLLOW]`
    in `raduk_log.txt`. If it says it gave up, `ASISetStartPos` does not
    apply during capture on this camera, and following needs a different
    route. If it held, note the slowest landing in frames, and check the
    frame rate did not fall while the window was moving.

32. **The derotation limit and WinJUPOS names** (phase 108). No sky
    needed for the first half. In the app, record Jupiter: the
    notification bar should give the window, about three minutes when
    Jupiter is near 44 arcsec, and warn when it passes. Press
    `[DEROT]` to `STOP` and the next run should end there. The toolbar
    should still fit, with `EXIT` in place. The finished file should
    start with the run's middle in UT, like `2026-11-01-2130_4-`, with
    its `_quality.txt` and `_observation.txt` beside it, and `Shift+G`
    and `[STACK]` should still find it. Then open it in WinJUPOS, which
    should fill in the date and time from the name: the format comes
    from forum reports, not from WinJUPOS's own documentation.

33. **Surface lock** (phase 109). *Emulator: `_known-surface-follow.scn`
    answered the first question below: it did not lock. Phase 126 fixed it, and
    `surface-follow.scn` now locks and holds. On the real Moon, also look for
    the log line "guiding on the surface itself".* Emulator first: load the Moon on a
    640x480 crop with `RADUK_EMU_DRIFT_PX_S` set and `[FOLLOW]` on, lock,
    and the notification bar should say it is following the surface.
    A crater should stay put in the frame while the window walks. If
    `[FOLLOW]` never arms, the tracker is not locking on a full frame,
    which is the first thing to find out. Then on the real Moon, near
    the terminator and in ordinary seeing, read `raduk_log.txt`: the
    `[FOLLOW] surface:` line gives frames lost and references retaken.
    A lot lost means `kMinScore` or `kMinDetail` in `SurfaceLock.h` is
    wrong for real contrast. Note the field rotation in a long run, and
    try the Sun separately, with the solar filter on.

34. **The toolbar's two rows** (phase 111). No sky needed. Every button
    should be visible and pressable at the app's narrowest window as well
    as maximised, including `8b`, `16b` and `EXIT`, and all of them should
    do what they did. In a dark room with night vision on, idle, the amber
    outline and the lit bar should be told apart at a glance, and no
    button should be brighter than the rest of the screen wants.

35. **The camera controls** (phase 112). *Emulator: `autofocus.scn` covers the
    AE and autofocus half; typing into the boxes is still by hand.* Emulator first. Open CAMERA and
    the values should match the log's `[CAMERA] startup` line, not gain
    100. Type into each of the six boxes: Enter applies, Escape restores,
    `900` in gain shows 570, `abc` restores. Gamma 100 should visibly
    lift the image, and WB red should redden it. Start `RADUK_EMU_NO_GAMMA=1`
    and gamma should grey out and read `n/a`. Record a short run and read
    the record beside it for `gamma`, `wb_red`, `wb_blue`, `usb_bandwidth`,
    `high_speed` and `ae_mode`. Press AUTO FOCUS with AE off: the button
    should read `AE AUTO`, CAMERA should open, the status line should
    say it is settling, the sliders should move, `AE: held for autofocus`
    should show during the sweep, and AE should stay on after. Abort
    during the settling too. Load Saturn with AE AUTO: exposure should
    stop near 20 ms and gain should take over. On the camera: read the `[CAMERA] control`
    lines, which say whether this camera has gamma at all. Then record
    the same scene in RAW16 at WB red 50 and 75 and compare red means,
    which says whether white balance reaches raw data. On a planet, note
    where AE settles and the sharpness there: the knees of 20 ms and gain
    350 in `RailsFor` are guesses, and this is what tests them.
    *Emulator: `camera-boxes.scn` (phase 129).*

36. **A sequence of runs** (phase 113). *Emulator: `autorun.scn` (phase 125).
    The sky half below still stands.* Emulator first: load Jupiter, set
    `AutorunRuns=3` in `rig.ini`, centre it, press `RUNS`. The button
    should light as `#1`, autofocus should run first, then a run that
    stops at the derotation window even with `[DEROT]` on `WARN`, then a
    15 s gap, then `#2`. `[AUTORUN]` log lines should show each step and an
    `end:` line should give the count. Press `RUNS`, RECORD and Escape
    during a run on separate tries: each should stop the sequence and
    close the file, and nothing should start afterwards. Slew away during
    a gap: it should wait two minutes and stop, saying why. On the sky:
    run a real sequence on a planet and read the focus positions and
    exposures across it, and whether the gap gives AE enough time. On the
    Moon, see whether a full frame still counts as the target being seen,
    because that is what the check asks.

37. **Seeing-aware runs** (phase 114). *Emulator: `seeing-hold.scn` (phase
    125). The sky half below still stands.* Emulator first: start it with
    `RADUK_EMU_SEEING_AS=1`, press `RUNS`, and read the `[AUTORUN] start`
    line. The first run should begin within a few seconds, because nothing
    has set a bar yet. The emulator's seeing cannot be changed while it
    runs, so to see a hold, set `AutorunSeeingHoldSec=30` and
    `AutorunSeeingPct=100`, which only the night's best moment can clear.
    A sequence should then log `waiting`, show the notice, and go on after
    at most 30 s, and the `end:` line should count any it gave up on. The
    folder should hold an
    `autorun_<date>_<time>.txt` listing the runs best first. Stop one
    sequence partway: the list should still appear, with the stopped run
    in it. On a real planet: log the seeing figure beside your own eye for
    a few minutes through a change in the sky. Then change the exposure by
    a third and see that the figure holds, which is the claim the phase
    rests on. Stack the best and worst runs of a sequence and see whether
    the order agrees with the results. 80% is a starting figure.

38. **Lunar features and the corrected Moon** (phase 115). Emulator first:
    type `Copernicus` in the GoTo search, select `Moon - Copernicus` and slew.
    The log should give its size and its lighting, the Moon profile should
    load, and `Ctrl+Shift+M` should start a mosaic of the whole Moon. The
    emulator's craters are not the real ones, so that is all it can show. On
    the Moon, after a star alignment: GoTo `Moon` and see that the disc
    centre is near the frame, because before this phase it could miss the
    disc. Then slew to a lit crater well inside the limb, and note how far
    it lands from the centre. Do that for three craters across the disc,
    which separates a pointing error from a fault in the geometry. Near the
    terminator, see whether the Sun figure in the log matches the shadows. The
    20 and 50 degree relief bands are starting figures.

39. **Flying a satellite pass** (phase 116). This is the first thing in the
    application that moves both axes fast with no hand on them. Emulator
    first: on the Passes tab press UPDATE ELEMENTS, select a pass an hour or
    so out if one suits, and confirm the rows look sensible. To see one fly
    you need a pass starting soon: press TRACK, and the log should say it is
    slewing, then the status should count down, then read `Closing in`,
    `Tracking`, and `complete`. Press Escape during one: it should stop at
    once and the status should say so. Jog during one: same.
    *Emulator: `satellite-pass.scn` (phase 127). The sky half still stands.*

    On the real mount, **in daylight first, with the camera off the tube or
    the tube balanced and your hand on the power switch.** Pick a low, slow
    pass, not one near the ceiling. Before the window opens, confirm the
    slew went to the right part of the sky. As it starts moving, watch which
    way each axis goes: azimuth should climb clockwise seen from above when
    the rate is positive. If it runs backwards the 15 degree guard should stop
    it within seconds, and that stop is the first thing to confirm. Time the
    log's error line, because it says how long a `z` takes. Listen to the
    gears at the peak rate. Walk the tube to 80 degrees by hand and see what
    the camera does: `SatMaxAltDeg` is a guess. Sync the PC clock first: a
    second wrong is 28' at 500 km, four frames. Only then try a bright pass
    at night, at the full sensor, and note how far from the frame it runs.

40. **The satellite image lock** (phase 117). After item 39, and with a guide
    calibration taken that night on the Moon or a planet: the log says so if
    there is none. Fly a bright pass with no Moon near its path. When it is
    moving, hold `Ctrl+[` or `Ctrl+]` to slide it along its track until it
    crosses the frame. The status should gain `image lock`, the log should say
    so, and it should walk to the centre over about eight seconds. If it swings
    from side to side instead, the delay is longer than the gain allows, so
    note how fast it swings. If it runs off the frame, the calibration's
    direction is wrong. Note the offset you needed: it says how good the
    clock and elements were.

41. **A night plan** (phase 118). Emulator first: on the Passes tab press PLAN
    THE NIGHT. Rows should tick, none overlapping, and the log should give the
    count. Untick one and tick a neighbour that clashes, then press RUN THE
    PLAN: it should refuse and name the pass. Fix that, run it, and leave it:
    it should sit idle, slew about a minute early, fly, and go on to the next.
    The button should read STOP THE PLAN. Press Escape during a gap and again
    during a pass on another run: both should end the plan. On the real mount,
    only after items 39 and 40, and start with two passes. See that a capture
    is filed under each satellite's name. Read the log's slew lines and put the
    real speed in `SatSlewDegPerSec`, then set `SatSettleSec` and
    `SatBufferSec` to what this tube needs. The whole night is unattended slewing, so
    stay with it the first time.
    *Emulator: `night-plan.scn` (phase 127). The sky half still stands.*

42. **Following a JPL target** (phase 121). Indoors: type `99942;` on the
    Passes tab and press FOLLOW. The log should name Apophis and say it is not
    in the band, since it is far off now. Type a nonsense name: the log should
    quote JPL's reply. On the sky, after item 39: pick a bright comet or the
    ISS by its JPL ID (`-125544`), FOLLOW it, and see it land in the frame. The
    ISS is the hard case, because the table's UTC tags lag about 0.06 degrees
    on it. Anything slower should sit well inside the frame.
    *Emulator: `jpl-follow.scn` (phase 127). The sky half still stands.*

43. **Tracking from the image alone** (phase 122). After items 39 and 40, with
    tonight's guide calibration. Indoors first: with nothing bright in frame,
    press TRACK WHAT IS IN FRAME. The log should say there is nothing to follow,
    and the mount must not move. On the sky, practise on something predictable:
    put a bright satellite in frame by hand or by a pass, press the button, and
    watch it hold. Cover the objective for a second: it should coast. Cover it
    for longer: it should stop. Only then a rocket.
    *Emulator: `motion.scn` (phase 127). The sky half still stands.*

44. **Does the pointing map help** (phase 123). Leave `PointingMapApply=0`.
    Run SKY SURVEY, or let planet locks accumulate; each solve logs two lines,
    the error and what each map would have left. After 8 or more the verdict
    names a map or says none helps. Note it. On a second night, check whether
    the all-nights map still helps after last night's syncs; that answers
    whether a sync spends the data. Only if the verdict recommends one, set
    `PointingMapApply` to the number it gives, GoTo a planet, and confirm it
    lands nearer the centre than before. A map that is applied and makes
    things worse means the sign is wrong: set it back to 0 and report it.
    *Phase 127 fixed SKY SURVEY, which started image-only tracking instead.*

45. **Session statistics** (phase 124). Indoors, either build: press `[STATS]`
    on the rail. A page should open in the browser with two sections, the rig
    and the emulator. The rig's section should show the night of 8 October,
    with Saturn at the top of By target. After a real night, press it again: the
    new night should be at the top of By night, and nothing from the emulator
    should appear in the rig's figures.

46. **Near-Earth objects on the map** (phase 128). With the network up, the
    log should say how many close approaches JPL listed and how many have
    tables. Any brighter than `NeoMagLimit` appear on the map as orange
    diamonds. Click one above the tracking floor and press FOLLOW: the
    mount should go to it and hold it. Note the magnitude the map predicted
    and what the camera shows, which is what tunes `NeoMagLimit`.

### Phase 133: what the 2026-11-07 night left to prove

In running order, about 60-90 minutes on one planet. Each item says what
the bench already showed, so the night only has to confirm it. The plan is
[`Phase133-Plan-Field-Proof.md`](Phase133-Plan-Field-Proof.md).

47. **Autofocus, on the sky** (F9). Defocus by 700 steps and run AUTO FOCUS;
    then 4000; then 8000. The bench landed within 28-45 steps. The log should
    show HFD, not sharpness, and a re-sweep only when the curve was not
    bracketed. Write down the final position and whether the image looks
    sharp. If the target fades during a run, note it, because that is item 52.
    **With 139.0 merged**, also copy the log's outward and inward peaks and
    their difference: that difference is the focuser's backlash, and
    139.1 and 139.2 are waiting on it. Then the owner's own test: note a
    sharp step number, move 1000 steps inward, go back to the number, and
    write down whether it is still sharp.
48. **A box change while locked** (F5). With PLANET LOCK holding, change the
    box 3840 → 1280 → 640 → 3840. Guiding should hold, not hand tracking
    back, and the planet should re-centre.
49. **A hand jog while locked** (F6). Jog the planet roughly 200 px with the
    paddle. When the jog ends it should re-centre within about 25 s, and the
    lock should not be abandoned.
50. **Calibration in a small box, and near an edge** (F7, F8). In a 640×480
    box, press PLANET LOCK. Since 157.0c the lock widens to the full frame to
    calibrate and comes back to the box, so check that it ends locked with
    the box still 640×480. Then, in the full frame, put the planet within 20%
    of an edge and press again. It should refuse with "centre it roughly,
    then press again". (The sky run's tracking group checks both.)
51. **Close and reopen** (F10). Drag a box, then close the app. There should
    be no crash, and the scope should keep tracking after the close. Reopen
    it: the info panel should name the last target (F11).
52. **Fade** (F13). If the planet dims through a run, note the time, the
    weather panel's dew risk, and whether the corrector is dewed. That
    decides whether 133.2's warning should name dew.
53. **Pointing** (F12, 133.4). After a fresh two-star align, GoTo a bright
    star and note how far it lands from centre. If it is still degrees off,
    try the phase 123 pointing map with `PointingMapApply=1`.
54. **The files say the right planet** (F11, 133.2b). GoTo a planet and
    record ten seconds. The file name, the `.json` record's target and the
    object panel should all name that planet. Then, still on it, load a
    different planet's profile by hand and record again: the run should be
    filed under the planet the scope is on, and the bar should say
    "Recording X on the Y profile's settings".
55. **Exposure ladder** (140.2, added 2026-11-11). The 2026-11-07 Saturn
    files were short and thin: 0.1-2 ms, peaks at 19-42% of full scale.
    This finds out whether that is what made them poor. Focus once, then
    leave the focuser alone. Record Saturn (or Jupiter) for 90 s at each of
    about 2, 5, 10 and 15 ms, setting gain by hand each time so the planet
    peaks near 70% on the histogram. Same ROI, same bit depth, back to back
    so the seeing is as alike as it gets. Stack all four in AutoStakkert
    with identical settings, process them identically, and compare side by
    side. The best of the four sets the floor and ceiling of the band.
    Before starting, look at the corrector plate with a torch: dew there
    dims and softens everything, and the 2026-11-07 fade (F13) was never
    explained. **Repeat it on at least three nights whose `SEEING` lines
    differ** (Phase 164, added 2026-11-17): whether the best rung moves
    with the seeing decides whether the exposure should follow the night
    or stay a fixed band.

56. **A stalled camera recovers in about 1.5 s** (135.3, added 2026-11-12).
    The capture loop now restarts the camera when no frame has arrived for
    max(1.5 s, 10 frame intervals); it used to take at least 10 s. Whether
    1.5 s is long enough to ride out a normal USB hiccup without a needless
    restart can only be learned on the real camera. During a planetary run,
    count `Pipeline wedge` lines in raduk_log.txt: any at all, with frames
    otherwise flowing, means the floor is too tight.
57. **Autorun around a Jupiter event** (144, added 2026-11-12). Start
    `[RUNS]` on Jupiter an hour before a Red Spot transit or a shadow
    transit listed on `J`. Check raduk_log.txt for `[AUTORUN] focus put off`
    when a sweep falls due inside the spell, and a sweep soon after it ends
    or 30 minutes on. Then open the `autorun_*.txt` list: the bracketed
    note on each run should match what the stacked image shows (the Red
    Spot near the centre, the shadow on the disc). If the Red Spot is well
    off the meridian when the note says it is near, `GrsLonSys2` needs a
    recent figure. The run's `_observation.txt` (`jupiter_disc`) and a FITS
    run's `JUPDISC` card should say the same as the list.

58. **The fine pass, and which way moves end** (145, added 2026-11-12).
    Before the night, set `FocuserFinalDirection` (the help says how to tell
    which way pushes the primary toward the corrector). On a planet, run
    autofocus and read raduk_log.txt: `[AF] Fine pass: N (coarse M, +D)`.
    Then judge three positions by eye at 200%: the coarse result, the fine
    result, and the fine result +/- half the fine spacing. The fine result
    should look best, and the 7 `Fine k/7 ... edge=` scores should rise and
    fall once. On the Moon (the frame filled), autofocus should run the fine
    pass alone and land visibly sharp on crater rims. Note how far the
    focus drifts over 30 minutes with the final travel set each way; a
    drift that is smaller one way confirms the setting. Note the
    `[AF] Fine pass fade check` line: a ratio far from 1 on a clear, steady
    night means the target was not steady in the frame, not a fade.
    Since 2026-12-13 (the math review, [Autofocus](../wiki/Autofocus.md)):
    the fine pass takes each point's frames in 4 batches a quarter second
    apart and fits an asymmetric curve with a floor. Read `[AF] Fine point
    pos= score= +/- ... median=` (seven lines) and `[AF] Fine fit:` with its
    method and the two widths: (1) the widths should differ by less than a
    factor of two on a steady night (a larger lopsidedness is a finding for
    the wiki's Open problems); (2) the method should read `asymmetric
    Lorentzian` on a good night and `LOWER CONFIDENCE` on a poor one; (3)
    run autofocus five times in a row without touching anything and note
    the five positions and their `+/-`: the scatter of the positions
    squared, less the mean of the `+/-` squared, is the focuser's own
    repeatability squared. Put its square root in rig.ini
    `FocuserRepeatSteps`, so `[AF] Error, in three parts` stops reading
    "not measured". (4) Once, set `AutofocusVerifyAlways=1` and note
    whether the re-measured start ever beats the result.
    Since 2026-12-14 the `+/-` is a 68% bar with the 95% bar beside it
    (`+/- N steps (68%; +/- M at 95%)`), calibrated on the simulated sky.
    With the five runs of (3): about three of the five positions should
    lie within their own 68% bar of the mean of the five, and all five
    within the 95% bar; more outside says the bar is too small on the real
    sky (a finding for the wiki's Open problems, item 10).

59. **The focuser's travel guard, and its calibration** (161, added
    2026-11-14). Phase 161.0a refuses any single focuser command longer
    than `FocuserMaxTravelSteps` (12,000, about two turns of the knob) and
    any move from a position it could not read. Over one night of ordinary
    use (focus keys, the panel's buttons, a profile load, two autofocus
    runs) read raduk_log.txt for `refused`: there should be none that was
    not asked for, and the panel's GO TO to a far position should ask for
    a second press and then go. Note the largest move the night needed;
    the guard should sit comfortably above it and far below the distance
    to either end of travel. Count `[EAFFocuser]` lines that report a
    failed read or `stopped short`: any at all on the real EAF is a
    finding, and says whether the 2 s grace is right. Measure the
    knob's slack by hand: approach a sharp view outward, then reverse in
    10-step moves and count until the image changes. `FocuserOvershootSteps`
    (1,500 unless set) must be larger than that count; if it is not, set
    it, and put the count itself in `FocuserBacklashSteps`. Then CALIBRATE FOCUS
    (161.3): run autofocus on a planet or a bright star above 45 degrees,
    then `Ctrl`+click AUTO FOCUS. Read the status line and the new block
    in `focus_calibration.ini`. Three things to judge: the slack against
    the hand count above (they should agree within a few tens of steps);
    `um_per_step` against the 3.4 to 4.8 expected from the thread and the
    moving primary (4.06 is what the code now uses, `src/core/FocusOptics.h`;
    the old note's 0.5, about 2,000 steps per mm, was retired on 2026-12-13
    after the owner confirmed the EAF turns the knob directly). A measured
    figure outside 3.4 to 4.8 means the pitch or the 26x gain is wrong:
    send the block, it changes `FocusOptics.h` and the wiki's numbers;
    and `return_ratio`, which should be near 1. Run it again at about 30
    degrees and about 70 on another night. Put the slack in
    `FocuserBacklashSteps`, make `FocuserOvershootSteps` larger than it,
    and note `critical_zone_steps`: phase 161.4 sizes the sweep from it.
    Check `CentralObstruction` on a well-defocused star: the dark hole's
    diameter over the disc's.
    Also for 161.5b: on a planet below about 30 degrees, run autofocus
    with `AutofocusChannel=luminance` and again with `green`, and judge
    the two results by eye at 200%; above 50 degrees they should agree.
60. **The Moon map on the real Moon** (162, added 2026-11-16). With the
    site set and the mount aligned, press `Y`, then NEW, on the Moon
    profile's frame. Read the `[MOONMAP]` line that sizes the grid. Pick
    a section near the middle of the lit part and press GOTO: is the
    frame on that part of the Moon? Compare what it shows with an atlas.
    The offset from where it should be is the mount's pointing error, and
    it has to be well under a section (3.4' on this rig) for a section's
    name to mean anything; if it is not, align on a star close to the
    Moon first and try again. Then START. For each section note from the
    log: whether the surface locked or the run went ahead without a lock
    (limb sections are the ones to watch), how long slew, settle and lock
    took, and whether `MoonMapSettleSec` (8) is long enough for the tube
    to stop ringing. Afterwards open three neighbouring sections'
    recordings and check that they overlap. Sections captured on
    different nights are under different light: stitch one night's
    sections first. `MOON_MAP_PROVEN_ON_SKY` and
    `MOON_MAP_RUN_PROVEN_ON_SKY` stay false until this has been done.
61. **A pulled camera cable, on the real camera** (added 2026-11-17). Bench
    only, no sky needed. With the camera streaming at a non-default format
    (say a 640x480 ROI, gain 300, 8 ms), pull its USB cable, wait about
    five seconds and plug it back in. Expected in the core log:
    `CAMERA FAULT: camera removed`, then within a second or two of the
    replug `[ASICamera] Re-opened ZWO ASI678MC after a USB drop (ID a -> b),
    N settings restored` and `Camera recovered`. Then check that the
    preview is the same 640x480 window at the same gain and exposure, not
    the full sensor at defaults. Repeat once while recording: the run
    should carry on in the same file. If the log instead repeats
    `RestartCapture` failures for ever, or `Re-opened` never comes, the
    SDK wants something this sequence does not do (ASICamera::Reconnect):
    note what the log says. The emulator only models this; it cannot
    prove the SDK behaves the way the code assumes.

62. **Dew against the forecast's spread** (165.0, added 2026-11-19). On a
    humid night, note the time the corrector first fogs and the session
    log's temperature and dew point at that time. `core/SkyWeather.h`
    calls a spread of 4.4 C or less "elevated" and 2.2 C or less a
    "warning" (Leoben's 8 F and 4 F, converted, never checked against this
    scope). If the corrector fogs well before the warning, or never at it,
    record the spread at which it did and move the two constants.
63. **Wind on the tube, by band** (165.0, added 2026-11-19). On a windy
    night with a star locked, note the tracking error and the star's
    shake in the preview against the forecast's sustained wind and gust.
    `core/SkyWeather.h` keeps Leoben's bands (5/8, 10/14, 15/22 and 20/28
    mph, sustained/gust), which were set for the owner's 8SE but never
    measured. Record the band at which detail is lost and the band at
    which the image is unusable, and move the bands to match.
64. **The weather, fetched here, against Leoben's** (165.2, added
    2026-11-20). For about five nights, run with `WeatherSource=both`
    (the default while a `LeobenUrl` is set). The session log gets a
    `WXCMP` line every 10 minutes while both have a fresh reading:
    cloud, temperature, dew point, sea-level pressure, wind, gust, dew
    risk and 7Timer seeing, internal then Leoben, with the difference.
    The two should agree closely (both read Open-Meteo, at slightly
    different points), except where Leoben is known to be wrong: its
    seeing (it never read 7Timer's key) and nights it answered 503. When
    the nights agree, or the differences are explained, set
    `WeatherSource=internal`, and Elminster no longer needs to be awake
    for the scope. Also check the first start with `Offline=1`: the `WX`
    row says offline and nothing is fetched.

65. **RUNS from the owner's baseline** (added 2026-11-24). Centre the
    target and focus it by hand, then press RUNS with at least three runs
    and `AutorunRefocusEvery=1`. The log should show `[RUNS] baseline`
    with the focuser position, no sweep before run 1, each refocus
    `[AF] centred on the RUNS baseline`, a `[RUNS] refocus:` verdict after
    it, and a `[RUNS] run N against the baseline` line at every run.
    Compare the refocus results with the baseline: if good sweeps land
    well inside `RunsFocusMaxDrift` (2000 steps), it can come down; if a
    good sweep was sent back, it goes up.
66. **A lock held through the meridian** (added 2026-11-24). On the
    night of 2026-11-24 Saturn was dead centre and in focus, locked, and
    the lock was abandoned 9 s later about 15 minutes before transit: the
    altitude rate was near zero and the guider would not reverse the axis
    (3.3.84 lets a slow axis reverse). Lock a planet 20 to 30 minutes
    before it transits and leave PLANET LOCK running through the crossing.
    The `[GUIDE]` lines should show the alt command crossing zero and the
    error staying small, with no "guiding abandoned". If the reversal's
    backlash shows as a jump of more than a few arcseconds at the
    crossing, note it: `reverseGuardMinBase` (5 "/s) is a starting figure.

67. **PLANET LOCK through a transit on the sky model's rates** (175.0,
    added 2026-11-28; supersedes 66). Lock a planet 20 to 30 minutes
    before it transits and leave it locked through the crossing. After
    the calibration the log has `[GUIDE] base rates from the sky model:
    az .. alt ..`, with the calibration's figures beside them. The two
    should be close; a large difference means the calibration's drift
    step was wrong, as on 2026-11-24. Through the crossing, the alt base
    in the `[GUIDE]` lines passes through zero by itself and the error
    stays a few arcseconds, with no "guiding abandoned". If it does not
    hold, set `LockFeedForward=0` in rig.ini to compare against the old
    behaviour, and keep both logs. Also check, at the crossing, the line
    `the altitude axis reverses here`: if the error jumps by more than a few
    arcseconds just after it, `LockReversalHoldSec` (3, a starting figure)
    wants changing. After any "guiding abandoned", the log should have
    `both axes stopped before the hand-back: confirmed`, and the mount's
    RA/Dec should then hold.

68. **A slew away and back, recorded** (176.0, added 2026-11-28). GoTo a
    bright planet, let PLANET LOCK centre it, then ALIGN. GoTo something
    on the other side of the sky, image it for about two hours, then GoTo
    the first planet again and let PLANET LOCK centre it (LOCATE once it
    exists, or by hand). Then send `data\pointing_log.csv`. The two
    `locked` rows for the first planet give the true pointing error at
    each time, in altitude and azimuth. If the error is small at first and
    large two hours later, the single-sync model is the cause and 176.2
    is the fix. If the second `arrive` row's app alt/az is already far from
    where the target was found, the time or site is.

69. **LOCATE finds a target a GoTo missed** (176.5, added 2026-11-28).
    After a GoTo that leaves nothing in the frame, press LOCATE on the
    MOUNT panel. The camera should go to FULL, the mount step outward in a
    spiral, and stop on the planet once it is seen on two looks, then hand
    to PLANET LOCK and give the original frame back once locked. Send the
    log: the `[LOCATE]` lines say the step size, how many looks it took and
    where it was found. Note the seconds per look (the steps are short
    GoTos: UNVERIFIED how long the hand control takes for each), which
    sets how far it can search in `LocateTimeLimitSec`.

70. **GoTo still right two hours later** (176.2, added 2026-11-28). After
    Quick Align, ALIGN (or let PLANET LOCK centre) on six or more targets
    spread round the sky: different azimuths, low and high. Each adds a
    `[POINT] model:` line; with six or more it should say `6 terms` and an
    rms of a few arcminutes. Then GoTo the first target again two hours
    later. Pass: it lands within about a quarter of a degree (in the
    frame at FULL), where before 176.2 it missed by degrees. Send the log
    and `data\pointing_model.csv`. The terms are UNVERIFIED on this mount
    until this is done; a large AN or AW (several tenths of a degree) says
    the tripod is not level.

71. **The Sun guard refuses, in daylight** (184.0, added 2026-12-05).
    Merged before this check, at the owner's word. Not a night item: do it
    on a sunny afternoon, telescope capped, on the real mount or the
    emulator. (1) GoTo a target within 20 degrees of the Sun (Venus or
    Mercury when near it, or Manual RA/Dec a few degrees off the Sun): the
    Sun guard dialog appears, answer No, and the mount must not move.
    (2) GoTo a target well clear of the Sun whose short-way route crosses
    it: the notification bar says "passes ... on the way" and nothing
    moves. (3) Start a mosaic or RUNS toward a refused target: it stops
    with the reason. Do not answer Yes unless a full-aperture solar filter
    is fitted. Send the log: the `[SUNGUARD]` lines carry each refusal.
72. **The telemetry database fills, and the old nights go in** (196.0,
    added 2026-12-05). On StarMachine set `TelemetryDir` in rig.ini to a
    folder on the S drive, launch (not the emulator), record one short run
    and close. The log should say `[TELEMETRY] ... session` at start and
    `session closed: N rows committed, 0 spooled` at exit. Then run
    `python tools\telemetry_import.py --root D:\RadukCapture --db
    S:\<folder>\telemetry.db --repo <checkout>` once and send its output:
    it lists what it imported, what it skipped as emulator, and the nights
    with real-rig runs (11-07 and 11-21 should be among them). The daily
    backup appears in `D:\RadukCapture\telemetry\backup` a minute after a
    launch. Numbered 72 because PR 281 adds 71.

73. **The telemetry database records the whole night** (196.1, added
    2026-12-05). After a night on the real rig with at least one
    recording, one autofocus, a GoTo and PLANET LOCK, open telemetry.db
    (any SQLite viewer, or `python -c` with `sqlite3`) and check each
    table has rows for the night: `frame` (one per frame of each
    recording), `focus_sweep`, `eaf_move` (result `arrived` for most),
    `mount_cmd` (GoTos and syncs; polls only when slow or failed),
    `lock_event`, `track_sample` (about one a second while locked),
    `pointing`, `temperature` (about one a minute). The `[TELEMETRY]
    session closed` line at exit should show 0 bad and 0 dropped. A
    database first made by 3.3.155 should open without an error (the log
    says nothing about a migration failing).

74. **USB telemetry names every device, on the bench** (197.0, added
    2026-12-05; no sky needed). On StarMachine (not the emulator) with
    the camera, EAF, mount, keyboard, mouse and the 2 TB drive plugged
    in, open the CAMERA tab. Under USB each device should appear with the
    right role, a speed (the camera `USB3 5G` or better), a `C1`/`C2`
    place and a driver; the camera, focuser and mount should say `open in
    RadukCapture` once connected; the drive should show its letter.
    Unplug the EAF: within about a second it should go to a `GONE` line,
    and come back when replugged. Plug the camera into a USB2 port (or
    through a USB2 hub) once: the advice should turn red and say it runs
    at USB2. Then record one short run to the S drive and check the log's
    `[USB]` lines and, in telemetry.db, rows in `usb_device` and
    `usb_event`. Send a screenshot of the panel if any role or place
    looks wrong.
75. **DETAIL on the HUD reads like the image looks** (185.1a, merged
    2026-12-05 before any sky test). Numbered 75 because PR 295 adds 74.
    On a planet with the quick-look stack running, the HUD line `DETAIL
    x"  limit y"` updates every 2 seconds. Pass: x falls as focus and
    seeing improve and rises when you defocus by a few EAF steps; the
    run's best appears in the log as a `[DETAIL]` line. Send the log.
76. **SEEING, in both modes** (188.1a, merged 2026-12-05 before any sky
    test). (1) `SeeingMode=planet` (the default): on a planet, the HUD
    shows `SEEING ~x"` every 5 s, with `~` because a disc reads rough.
    Compare it with the night's forecast or Meteoblue; within a factor of
    two is a pass for planet mode. (2) `SeeingMode=dimm` with
    `DimmHoleMm` and `DimmSeparationMm` set to the printed mask: mask on,
    a bright star split into two spots, ROI round them (2.1 Mpx or less).
    The HUD shows `SEEING x" DIMM`. Pass: steadier than planet mode from
    one reading to the next, and `SHAKE` appears when you tap the tube.
    Send the log: the `[SEEING]` lines carry both.
77. **Retro-record keeps the last seconds** (186.1a, added 2026-12-05;
    186.1b, updated 2026-12-15). Set `RetroSeconds=30` in rig.ini. With
    the camera running (not recording), the log says `[RETRO] ring N
    frames ... GB` and the status window (`Shift+D`) shows a `RETRO` row,
    `30 s held of 30 s`. Wait a minute, press `Ctrl+Shift+K`: the log says
    `[RETRO] saved: N frames, 30.0 s, to ...\<target>_retro_<time>.ser;
    record ..._observation.txt (capture = retro)`, then `[RETRO] audit:`
    with `implying 0 missing, 0 unexplained`. Pass: the SER opens in
    AutoStakkert, holds about 30 s of frames, and its observation record
    says `capture = retro` with the right target, gain and exposure. Then
    press it once while RECORDING: the recording must show no extra drops
    in its own drop ledger.
78. **The focuser's slack, measured** (added 2026-12-06). On 2026-12-06
    at 04:25-04:28 the same focus on Jupiter sat near 173,500 approached
    from above and near 183,600 approached from below: about 10,000 steps
    of slack between the knob and the mirror, against the 200 the app
    assumes and the 1,500 its one-sided moves overshoot by (a sweep on
    2026-12-05 measured 3,891). On a bright planet, steady air, tracking
    locked: (1) focus with + presses only, coming up from well below,
    until it is sharp; note the position. (2) Press -500 again and again,
    watching the planet, and count the presses until it *starts* to
    soften. Presses x 500 is the slack. (3) Press + until it is sharp
    again and note how many steps that took. (4) Send a REPORT straight
    away with the two counts in the text. Pass: the two counts agree to
    within about 1,000. Then `FocuserBacklashSteps=<the slack>` goes in
    rig.ini, and the one-sided overshoot and the RUNS trim's take-up are
    set from it (the follow-on change waits for this figure).
79. **PLANET LOCK holds through the meridian at 69 degrees** (added
    2026-12-06). On 2026-12-06 the lock on Jupiter and Mars failed four
    times within 25 minutes of the meridian: the altitude error swung
    back and forth and grew until the lock was abandoned, and two
    calibrations failed with "an offset barely moved the planet". The
    cause was the altitude gears floating in their slack while the
    altitude rate passed through zero. Start PLANET LOCK on a planet
    about 30 minutes before it crosses the meridian (azimuth about 165
    degrees) and leave it alone until about 30 minutes after. Watch for:
    `[CAL] alt is slow ... slack taken up` and, if it appears,
    `[CAL] alt response ... given its full size` or `rebuilt from
    azimuth`; then `LOCKED err` lines. Pass: the lock is still held at
    the end and `LOCKED err` stays under about 5" most of the time, with
    no "corrections were making it worse". Send a REPORT either way. If
    it swings steadily by more than 10", the slack is larger than the
    change handles (60" or more), and the next step is a jump across the
    slack at each reversal.
80. **LOCATE and the sky self-test, with the limits set up from the app**
    (195 / 176.5, added 2026-12-06; not yet sky tested). On 2026-12-06
    every LOCATE stopped 2 ms after it began and the self-test refused,
    both because `SkyHorizon` was not set. (1) Before Quick Align, open
    TOOLS, SKY SELF-TEST: with the limits unset it should list SET UP
    FIRST and show LIMITS and PARK HERE. Press LIMITS; a toast lists what
    it wrote. With the hand control, point the tube where it should rest
    (low, out of the way) and press PARK HERE; a toast gives the
    azimuth:altitude. The SET UP FIRST list should empty and the arrows
    come back. Check rig.ini has the four keys. (2) GoTo a planet,
    nudge it out of the frame with the hand control by about half a
    degree, and press LOCATE. Pass: the `[LOCATE]` lines show several
    looks (not "every point was refused"), and it finds the planet or
    ends at its radius. (3) Press 1 HOUR. Pass: it starts or waits for
    the dark window; if it refuses, the window lists every reason (only
    "the mount is not aligned" is expected, see the Quick Align report).
    Send a REPORT either way.
81. **PLANET LOCK near the meridian with a lagging altitude tube**
    (added 2026-12-06). On the night of 2026-12-05/06 every
    failed lock was where the altitude rate was under 4 "/s (Saturn at 56,
    Mars at 69, Uranus at 76 degrees, all near the meridian); every good
    lock was at 6 to 12 "/s. The logs showed the tube not following the
    altitude motor at low speed: an altitude step that moved the planet 6
    of 196 px without any reversal, the planet still moving after the motor
    stopped, and a 27" coast with the motor nearly stopped. Item 79 (slack)
    and this item are the same session; run them together. Start PLANET
    LOCK on a planet within about 20 minutes of the meridian. Watch the log
    for `[CAL] alt: the planet kept moving N s after the motor went back to
    its rate (lag)` and, when it appears, check the lock does not swing:
    `CENTERING err` and `LOCKED err` lines should come down in steps a few
    seconds apart, not swing past centre. Pass: the planet stays in the
    frame for 10 minutes with no "corrections were making it worse".
    `LOCKED err` may sit at 5 to 15" (the tube moves in jumps; this keeps
    the planet in the frame, it cannot make the axis smooth). If
    calibration refuses with "the altitude axis did not follow its motor",
    note the altitude rate in the message and send a REPORT: that is the
    case the app can no longer steer, and the next step is at the mount
    (it is a hardware question, which the logs cannot answer). Also note,
    for the record, whether the altitude axis feels stiff or uneven by hand
    with the clutch released, if the mount has one.
82. **AUTO FOCUS REFINE on a focused planet** (198.1, added 2026-12-06,
    not yet sky tested). Once, before this: Tools > CALIBRATE FOCUS, so
    the focus zone comes from this tube, not the mechanical estimate.
    Focus Jupiter or Saturn by hand until it looks right, start PLANET
    LOCK, then press AUTO FOCUS. Watch for: `[FOCUS] AUTO FOCUS runs
    REFINE` at launch, then `[REFINE] start`, a `baseline` line, five
    `probe` lines one zone apart, a `fit` line and one of `kept`,
    `moved`, `refused` or `undone`. Pass: the probes rise towards the
    middle and fall at both ends (the fit's sigma is under one zone),
    the planet never visibly blurs for long, and the end position looks
    at least as sharp as where you left it. Then turn the focus knob
    about 150 steps off by hand and press AUTO FOCUS again: Pass is a
    `moved` that brings it back within one zone. Send a REPORT either
    way; `focus_point` and `focus_decision` rows in telemetry.db carry
    every probe and the reason for the decision.
    Then the 2026-12-13 option: set `AutofocusRefineFit=asymmetric`
    (seven probes, the asymmetric fit with a floor) and repeat both runs.
    The Monte Carlo harness puts it at about 90% within half a zone
    against about 80% for the default parabola through 1/score, which a
    lopsided curve or a floor pulls sideways; the night decides. Note the
    `[REFINE] asymmetric fit` line's two widths: if they agree within
    about 20% on this tube, the default is fine as it is.
83. **The keeper follows focus through a cooling night** (198.2, added
    2026-12-06, not yet sky tested). Set `AutorunRefocusEvery=1` in
    rig.ini so the keeper looks between every run, and leave a RUNS
    sequence going for at least two hours while the temperature falls.
    Watch for `[KEEP] temperature model` at the start (whether the
    model is confident), then per gap one of `[KEEP] none`, `micro`,
    `refine` or `stop`. Pass: no micro move larger than 30 steps, never
    more than 100 from the baseline, no reversal, and the late runs'
    sharpness within about 10% of the early ones. Note in the REPORT
    roughly how much you would have moved the focuser by hand.
84. **Exposure and gain stay in the target's range** (198.0b, added
    2026-12-06, not yet sky tested). On Saturn, Jupiter and Uranus in
    turn, select the target and let AE settle. Watch for the AE rail
    line ending `held to the target's range: <basis>`. Pass: AE never
    sets an exposure or gain outside that target's row in
    src/profiles/TargetRanges.h, and the histogram peak sits in AE's
    band without clipping. If a target needs a value outside its range
    to look right, send a REPORT with the exposure, gain and histogram
    peak: that row is what changes.
85. **HOME goes back the way it came** (199.0, added 2026-12-12, not
    yet tested on the mount), and stops where Quick Align started.
    Daylight is fine with the scope capped and a solar session on, or do
    it at dusk. Run Quick Align on the hand control with the tube level
    and pointing north. Watch for `[HOME] counting in the encoder frame`
    (the motor position answers; `altaz` means it does not) and
    `[HOME] home recorded where Quick Align left the mount`; if instead
    you see `became aligned away from the Quick Align position`, note
    the alt and az it gives (that is what the hand control reads right
    after Quick Align). Then jog or GoTo about 200 degrees clockwise and
    press HOME with a hand near the power switch. Pass: it turns about
    200 degrees back (not 160 the short way), both axes slow to a stop,
    the button reads AT HOME, and the tube is level and pointing north
    within a degree or so. Press HOME again mid-move once: it must stop
    at once. If an axis runs the wrong way, the log says so and it
    flips once; note it either way. Send a REPORT with the `[HOME]`
    lines. Then check telemetry.db's `mount_move` rows for the night:
    one `move` row per jog and GoTo with its cause, the HOME move's
    `to_az` equal to `home_az` within a few hundredths, and no row
    where nothing moved.
86. **RIG CHECK moves the real gear** (200.0, added 2026-12-12, not yet
    run on the gear). No sky needed: indoors or in daylight with the
    scope capped, the camera, EAF and mount connected, the mount on its
    tripod with room to turn a couple of degrees each way and nothing
    near the tube. TOOLS > SKY SELF-TEST, press ARM, then RIG CHECK, with
    a hand near the mount's power switch. Pass: the camera check runs
    without moving anything (watch the exposure and box change on the
    preview, then a 10 s recording); the EAF steps out and back a few
    hundred steps, one move is replaced mid-way, and a GO TO past the
    travel guard is refused with nothing moving; the mount makes four
    short slow jogs (about 0.2 degrees each, azimuth both ways then
    altitude both ways), one more that stops and holds, then turns back.
    Each check reads passed, the EAF is back at its start step and the
    mount within 0.15 degrees of where it started. Press STOP once during
    a jog on a second run: the mount must stop at once and not move
    again. Send a REPORT with the `[RIGCHECK]` lines and
    `field-results\<night>\rigcheck-<time>.json`.
93. **ALT / AZ and Drift in the mount window** (201, added 2026-12-12,
    not yet tested on the mount). After Quick Align, before any slew, the
    ALT / AZ line reads about `ALT 0.0°  AZ 0.0°  (HC)`. Slew to the first
    target: watch for two `[DRIFT] ... motor counts follow the hand control
    at ...` lines. Pass: both ratios between 0.99 and 1.01 in size (the sign
    may be either), and `(HC)` gone from the line. A ratio far from 1 means
    a turn is not 2^24 counts: note the figure (item 85 needs it too). With
    no sync made, Drift's HC figure stays at 0.0 or 0.1 all night. Once,
    sync the hand control on a star a degree or so off: HC should jump to
    about that size and turn amber with a notice. Lock a planet from the
    GoTo panel and keep it locked for twenty minutes: the log gets a
    `[DRIFT] sky fix` line every two minutes. Note the first fix's offset
    (Quick Align's own error) and whether the sky figure moves over the
    night. Send a REPORT with the `[DRIFT]` lines.
92. **The swing watch at the meridian** (202.1, added 2026-12-12, not yet
    tested at the scope). Lock on a planet within 30 minutes of its
    meridian, above 60 deg if you can. If the log shows `[GUIDE] alt swing
    caught`, note the time and the held rate it gives; the altitude error
    after that should step toward centre a few seconds apart and stay under
    about 10" (50 px), with no abandon for 20 minutes. If no swing comes,
    that is a pass too: say so. If the lock still gives up, send a REPORT
    within a minute, with the `[GUIDE]` lines from the 5 minutes before.

89. **Every STOP ends a GoTo** (added 2026-12-12, not yet tested on
    the mount). Daylight is fine with the scope capped, or do it at dusk.
    Start a long GoTo (at least 90 degrees) and press Space while it
    slews. Pass: the mount stops within a second or two and the log shows
    `[SAFETY]` and no further GoTo. Repeat with Esc, with the mount
    window's STOP, with the panel's mount STOP, and with Dash's STOP
    (mount_stop). Then, with nothing slewing and tracking on, press Space
    once: tracking must still be on afterwards (the hand control's
    tracking display, or the app's tracking readout). Start a survey or a
    mosaic and press Esc: it must end and not start its next GoTo. If the
    mount was connected through [HW] after startup, repeat Esc once: it
    must stop the mount too. Send a REPORT with the `[SAFETY]` lines.

95. **Locking again after a hand-back** (202.2, added 2026-12-12, not yet
    tested at the scope). Only if a lock gives up by itself during the
    night (`Guiding abandoned` in the log): about 20 seconds later, with no
    run recording, the log should show `[RELOCK] try 1 of 2`, then a
    calibration and LOCKED. A runs sequence should wait through it and go
    on. Pass: locked again within 2 minutes of the abandon and no run
    recorded during the calibration. Within a few minutes of a planet's
    meridian the log should instead show `[RELOCK] waiting: the planet's
    altitude rate is ...` and the try should come only once that rate is
    past 5 "/s. Do not cause an abandon on purpose. Send a REPORT if it
    does not lock again.
90. **A dragged box holds a planet with PLANET LOCK off** (added
    2026-12-12, not yet sky tested). Jupiter or Saturn high in the sky,
    ideally above 70 degrees where the mount struggles. FULL, then drag a
    box roughly around the planet, deliberately off-centre. Pass: two
    seconds later the ROI is the box's size with the planet in its middle,
    and the log says `[ROI] box centred on the target`. Turn `[FOLLOW]` on
    with PLANET LOCK off: the log says `[FOLLOW] armed` and `following the
    disc`, and the planet stays in the middle as it drifts, with no frames
    dropped (watch the dropped count) and nothing sent to the mount. Leave
    it until a notice names a sensor edge; note how many seconds the
    planet had left before reaching the frame's edge (the `UNVERIFIED`
    margin in `RoiFollower.h` is half a frame). Nudge the mount as asked
    and check the window comes back off the edge. Then run AUTO FOCUS in
    the box and check it focuses on the planet in it. Send a REPORT with
    the `[ROI]` and `[FOLLOW]` lines, including `slowest N frames`.
    The handoff (same night, PLANET LOCK locked on a crop). Press
    `[FOLLOW]` until it reads `FOLLOW AUTO` (it steps FOLLOW, AUTO, WIN,
    off), with the planet below 75 degrees, and check the log says
    nothing is handed over (the owner's mount held Jupiter
    perfectly at 65 degrees on 2026-12-12). Above 75 degrees, or with
    `RoiFollowHighAltDeg` set just below tonight's altitude in `rig.ini`,
    check `[FOLLOW] handing the centring to the window` and a smooth
    image, then `back to the mount` when a sensor edge is named. Note
    whether 75 degrees, the 30 s, five minutes and ten-second ramp suit
    this mount. Press once more for `FOLLOW WIN`: over about ten seconds
    the mount stops correcting and the planet stays in the middle with no
    jump. Try `480`: Jupiter's whole disc must fit with room to spare.
91. **A planet in 16-bit is pointed out** (added 2026-12-12, not yet
    tested at the scope; the owner's request after every recording that
    night went to disk as 16-bit). Choose a planet profile and press `16b`.
    Pass: the button reads `16b!` and the bar says once that the planet is
    set to 16-bit, with nothing changed. Start a short recording: the bar
    says it again and the log has `[FORMAT] recording started in 16-bit`.
    Press `8b`: the button reads `8b` lit and `16b` without the mark, and the
    next recording says nothing. Note the frame rate in each format at your
    usual crop, so the warning's "up to about twice" can be checked.
94. **The control panel after scrolling and a layout change** (added
    2026-12-12, not yet tested at the scope; REPORT 20261212_052859).
    Indoors is fine. Scroll the right-hand control panel most of the way
    down, then change the window's size, load a saved layout or move the
    live view to its own window and back. Pass: every section is still
    there, and scrolling back to the top shows the panel's first section.
    Send a REPORT with screenshots if a section goes missing again.

96. **AUTO FOCUS at each planet's standard exposure** (added 2026-12-12,
    not yet sky tested). On a
    planet already roughly in focus, with tracking locked and AE on AUTO,
    press AUTO FOCUS. Watch for `[AF] exposure set to the target's
    standard for focusing:` with the exposure and gain from the Help's
    Autofocus Routine table, the sliders moving to those figures, and the
    AE button reading AE ADV while it runs. Pass: no `the light changed`
    line during REFINE, the planet in the preview is neither clipped
    white nor too faint to see detail, REFINE ends without refusing, and
    afterwards the log says `AE back to auto as before autofocus`. Note
    the planet, its altitude and whether the preset looked too bright or
    too dim; change it with `FocusPresets` in rig.ini if so. Do it on
    every planet you image over the next few nights, and send a REPORT
    after each with the `[AF]` and `[REFINE]` lines.
97. **AUTO FOCUS on a star** (added 2026-12-12, not yet sky tested;
    needs item 87's pull request first). Load the Star profile, GoTo a
    bright star (magnitude 1 to 2, such as Vega or Capella) and centre
    it, roughly in focus. Press AUTO FOCUS. Watch for
    `[AF] exposure set to the target's standard for focusing: Star 1 ms,
    gain 150` and then `[AF] fine pass on a star: half-flux diameter in a
    ... px aperture`. Pass: it ends at a focus where the star is as small
    and tight on screen as you can get it by hand, and running it twice
    lands within a few hundred steps of the same place. Note the star,
    its magnitude, and whether its core looked clipped (white and flat)
    or faint at 1 ms gain 150; change it with `FocusPresets=Star:ms:gain`
    if so. Send a REPORT with the `[AF]` lines.

98. **The sharper dashboard preview while recording** (added 2026-12-12,
    not yet measured; feed/sharper-preview). Indoors is fine for the first
    part. On StarMachine, record the full sensor for a minute with no
    dashboard open and note the frame rate and dropped frames, then open
    the dashboard in a browser on Elminster and record another minute.
    Pass: no dropped frames either time, and the frame rate with the
    dashboard open within about 1 fps of the one without. At the scope,
    open the dashboard on a planet crop: the picture should be the crop's
    own size, not half, and a dim planet in RAW16 on StarMachine's screen
    should show smooth tones with no bands. Send a REPORT with both
    recordings' frame rates.
99. **A satellite pass the Sun guard refuses stops cleanly** (debt S3,
    added 2026-12-13, not yet tested on the gear). Daylight or night, on
    the real mount; the telescope capped if the Sun is up. (1) In the
    satellite desk, pick a pass that comes within 20 degrees of the Sun
    (in daylight, any low pass on the Sun's side of the sky): TRACK
    SELECTED PASS must refuse at once, saying how close the pass comes,
    and nothing moves. (2) With no solar session, point a few degrees off
    the Sun with the hand control (a GoTo there is refused) and press
    TRACK WHAT IS IN FRAME: refused with the distance. (3) At night, fly
    one ordinary pass to the end: it must behave as before (the bench
    covers a GoTo the mount refuses mid-pass). Send the log: the satellite desk's words are the
    `[GOTO]` lines, and the Sun guard's are `[SUNGUARD]`.
100. **A solar session ends by itself and on the key** (debt S4, added
    2026-12-13, not yet tested on the gear). Daylight, a full-aperture
    solar filter fitted. (1) Answer Yes to the Sun guard: the status bar
    shows SOLAR SESSION in red. (2) Press `Ctrl+Shift+S`: the banner goes,
    the bar says the Sun guard is back on, and a GoTo near the Sun is
    refused again. (3) Start a session late in the afternoon and leave the
    app running past sunset: within a few seconds of the Sun going below
    the horizon the session ends on its own with "the Sun has set". Send
    the log: the `[SUNGUARD]` lines.
101. **The mount's cable pulled mid-session** (debt S5, added 2026-12-13,
    not yet tested on the gear). Do it at the start of the night, with the
    telescope clear of the tripod and nothing recording. (1) Jog an axis
    with the arrow key held, and while it moves pull the hand control's
    serial or USB cable. Within about 12 seconds the notification bar must
    say **Mount moves locked** and why; the mount must stop moving (the
    hand control's own stop, if the app's never arrived, is the one way it
    keeps going: be ready on the hand control). (2) With the cable still
    out, try a GoTo, an arrow-key jog and PLANET LOCK: none may move the
    mount. Press `Space`: the bar says moves stay locked. (3) Plug the
    cable back in, wait 10 seconds, try a jog: still refused. Press
    `Space`: "Mount moves unlocked", and a jog works again. Send the log:
    the `LINK LOST`, `Moves locked` and `[SAFETY]` lines carry each step.
102. **Autofocus runs in the Focus and temperature window** (phase 174.6,
    added 2026-12-13, not yet tested on the gear). Run autofocus on a
    planet twice in the night, then press `Shift+T`. (1) The top right
    panel shows the newest run: its V-curve with error bars, the fitted
    curve and its minimum, the two trend lines, R², the focuser and air
    temperature in °C and °F, and the settings it used. (2) `Left` and
    `Right` step through older runs; the run's marker on the time lanes
    and its dot on the focus against temperature chart are ringed. (3) A
    run on a clear, steady sky should read **trusted** with R² of 0.8 or
    more; a run through cloud or a fading target should read **POOR** and
    say why. If a run you judge good reads poor, or the other way round,
    say which and send `focus_history.jsonl` and the log's `[AF] Run fit`
    lines: the 0.8 threshold was chosen on recorded and synthetic sweeps,
    not on a night with the 8SE. (The owner has seen the window itself on
    a Windows build, 2026-12-14; what is left is runs from a real night.)
103. **Yellow where you focused, green where you recorded** (162h, added
    2026-12-13, not yet tested on the gear). With the site set and the
    mount aligned, open the Moon map (`Y`), GOTO a section near the middle
    of the lit part and focus there (by hand or AUTO FOCUS). A yellow ring
    should appear on that part of the map within a couple of seconds:
    compare it with where the frame really is in the picture. Record a
    short run. The ring turns green and the section fills green when the
    frame held it whole. Open the recording's `_observation.txt` and read
    `moon_centre_lat_deg` / `moon_centre_lon_deg`: look that place up in an
    atlas and check it is on the screen. The distance between the two is
    the mount's pointing error, which these lines carry as they are
    (`moon_pointing_source = mount`). Then press REBUILD: a new map named
    `Rebuilt <date>` shows in the archive with the same green. Send the
    log: the `[MOONMAP] focused at`, `recording at` and `rebuilt` lines.
104. **Closing and crashing mid-recording keep the night** (added
    2026-12-13, roadmap item 1; proven on the bench and in the emulator
    app, not yet on the real camera). Indoors is fine, hardware build, any
    target, about ten minutes in all.
    a. **The writers' speed.** Each frame now goes to the disk in its own
       write, with a 16-byte journal entry after it. Record your usual
       fastest format (1280x960 RAW16 at full rate) for a minute. Pass:
       the frame rate and BUF/DROPS as on earlier nights, no new drops.
    b. **EXIT while it drains.** Record full-frame 16-bit for 30 s, press
       STOP, and while the bar still says FLUSHING press EXIT. Pass: the
       log has `[EXIT] finishing the recording before closing: N frames
       still in RAM`, then `[EXIT] recording finished`, then `Goodbye.`;
       the SER opens in AutoStakkert; its `_observation.txt` says
       `ended = complete`; no `.journal` file is left in the capture
       folder.
    c. **A crash.** Start a recording, then end RadukCapture from Task
       Manager (End task) a few seconds in. Relaunch. Pass: the bar says
       it finished 1 recording the app did not close; the log has
       `[RECOVER] recovered N frames with their timestamps`; the SER opens
       in AutoStakkert with its frame times (or `python
       tools\check_recordings.py --scan <capture folder>` passes); its
       `_observation.txt` says `ended = recovered` with the target and
       settings of the run. Send a REPORT with the `[EXIT]` and
       `[RECOVER]` lines.
105. **Focus and temperature at the top left of the main view** (phase
    174.7, added 2026-12-14, not yet seen on the gear). After an
    autofocus run, look at the top left of the preview: (1) FOCUS
    matches the focuser's position, and the AF line gives the run's age,
    best position, R² and trusted or POOR, the same as the run panel in
    `Shift+T`. (2) Half an hour later, "since AF" shows the focuser's
    temperature change and, once the model is trusted, a step count.
    (3) The block covers no other label, including the direction rose
    after a plate solve, at your usual window size and full screen
    (`F11`). (4) `U` hides it. If anything overlaps or reads wrong,
    send a screenshot.
106. **The focus line under the top-left figures** (phase 174.8, added
    2026-12-14, not yet seen on the gear; superseded 2026-12-15 by item
    124, which moved the figures and this line into the lower right). With the camera running for
    half an hour or more and at least one autofocus run: (1) the small
    line under the four focus lines has the same shape as the FOCUS lane
    in `Shift+T`, with a tick where each run was, amber for one not
    trusted. (2) The numbers beside it match that lane's top and bottom.
    (3) It covers neither the direction rose nor the histogram panel at
    your usual window size and full screen (`F11`), and in a small
    window it is gone while the four lines stay. (4) `U` hides it. Send
    a screenshot either way.
107. **The focal length, set once per train** (added 2026-12-14, not
    yet run in the app). (1) Start RadukCapture with the capture folder
    that holds a night of Jupiter recordings (Dec 12's will do). Within a
    few minutes the log has `[FOCAL]` lines: one per recording with its
    width in pixels and focal length, then which figure was set and why.
    Pass: each recording reads within about 5% of 2,032 mm, and SETUP's
    "Focal length in use" line says the same as the log. (2) Restart.
    Pass: no new `[FOCAL]` measuring; the figure is the same. (3) In
    SETUP, type 2100 as your own focal length and Save. Pass: the line
    says "your setting", and the next recording's `_observation.txt` has
    `focal_length_mm = 2100.0` and `focal_source = your setting`. Clear
    it again. (4) Optional, with a Barlow: set `FocalReducer` to 2 in
    SETUP or rig.ini. Pass: the log says nothing is set for the new train
    and nominal 4,064 mm is used until a Jupiter night with the Barlow is
    recorded. Send a REPORT with the `[FOCAL]` lines.
108. **Focus from far** (phase 198.5, added 2026-12-14, proven on the
    bench and the emulated focuser, not yet on the sky). Jupiter or
    Saturn well up, the planet centred, about ten minutes. Focus with
    AUTO FOCUS as usual and note the position. Then move the focuser by
    hand 2,000 steps inward (GO TO), check the disc is still in the
    frame as a soft blob, and Shift+click AUTO FOCUS. Pass: it walks
    out, turns if it went the wrong way, and hands over to REFINE
    within about a zone (70 steps) of the position you noted, and the
    picture looks as sharp as after the usual AUTO FOCUS. Repeat once
    from 2,000 steps outward. Then once from 4,000 steps out, where the
    disc is dim: either it focuses, or it refuses with "the disc has
    faded" and leaves the focuser where you put it. Send the log: the
    `[APPROACH]` and `[REFINE]` lines and the time each run took.
109. **QUICK STACK against AutoStakkert** (phase 183.3, added 2026-12-14,
    proven on the bench only; indoors, no sky needed, on StarMachine with
    AutoStakkert installed). Leave it running: AutoStakkert stacks each of
    the five test recordings it has not stacked before, which can take
    hours for the 40 GB Saturn file. In `D:\RadukCapture` paste
    `start /wait build\Release\RadukCapture.exe --tool stack_harness D:\RadukCapture\captures`
    (if the recordings now live on the archive drive, add that folder after
    the first). Pass: each recording found prints a block ending in
    "QUICK STACK loses" or "QUICK STACK holds", the last line is "Gate G1
    (proposed)", and `stack-harness-<date>.csv` is in the captures folder.
    Open two or three `<file>_harness.ppm` pictures (QUICK STACK left,
    AutoStakkert right) and say whether the verdict matches what you see:
    that settles the thresholds (detail power 0.80, edges 10% wider) and
    Gate G1. Send the CSV and the `_harness.txt` files.
110. **Pixel samples beside each run** (phase 196.2, added 2026-12-15,
    proven on the bench with made-up SERs, not yet on a real night; any
    night with a planet recorded will do, so it can ride on another
    item's night). Record Jupiter (or Saturn) twice, a few minutes
    apart, at the same exposure and gain, then once more at a different
    exposure. Then open `<TelemetryDir>\samples\` and the folder named
    for tonight's UTC date. Pass: one folder per recording, each with
    `_best1` to `_best5` and `_worst1` to `_worst5` `.fits`, a
    `_stack.png` that shows the planet, and a `_samples.txt`; the first
    recording also has a `_clip300.ser` (open it in SER Player: the
    planet stays in the frame, about 3 seconds of video); the second has
    a clip only if `keep.tsv` says it was sharper; the third has one
    (a new exposure counts as a first). The recording itself is
    untouched. Note how many seconds after STOP the folder appeared.
    Optional, on StarMachine with AutoStakkert: paste
    `start /wait build\Release\RadukCapture.exe --tool stack_harness --samples <TelemetryDir>\samples`
    (your TelemetryDir from SETUP). Pass: each kept clip is compared and
    the last line counts them. Send a REPORT.
111. **One temperature unit, chosen in Settings** (added 2026-12-15,
    proven on the bench only; indoors, the emulator is enough). Start the
    app and look at every temperature: the status bar (CAM and FOC), the
    focus box at the top left, the focus panel's TEMP, the `Shift+T`
    window (its header lines and the TEMP lane's range), the small graph
    at the bottom right, the weather window (`Shift+W`), STATUS's AIR row
    and Dash. Pass: each shows °F only, with no °C beside it. Press
    **PREFS** on the rail, choose **Celsius (°C)**: each of them changes
    to °C at once without a restart, and the check mark moves. Close and
    reopen the app: still °C. Choose **Fahrenheit (°F)** again to go
    back. Say whether any reading still shows both units, and whether
    PREFS sits clear of REPORT and EXIT at your screen's height.
112. **Jog and STOP through CPWI send all 8 bytes** (debt S2, added
    2026-12-15, proven on the bench only; indoors, no sky needed, and only
    if you ever drive the mount through CPWI rather than the hand
    control's own serial port). Start CPWI, connect RadukCapture to it
    (ASCOM), and jog each axis with the arrow keys for a second or two,
    then press Space mid-jog. Pass: each jog moves the axis it names and
    Space stops it at once. The log shows `[ASCOMMount] CommandBlind slew:
    ... (8 bytes)` for each jog and stop. Send the log.
113. **A camera stuck on SDK errors re-opens itself** (debt C6, added
    2026-12-15, proven on the bench only with a stand-in camera; indoors,
    no sky needed, and only if it happens on its own). Nothing to set up:
    if a night's log ever shows `[CaptureThread] Camera SDK error`, look
    a few lines further. Pass: the app stays responsive, `Pipeline wedge`
    lines come about every 1.5 s, and after three of them `3 restarts
    without a frame — re-opening the camera` is followed by frames again
    (or, if the camera will not take the frame size back, `Re-open
    refused` and another try a few seconds later). Send that log.
114. **The Sun guard with no mount position, and the hand control's Cord
    Wrap** (184.0 follow-up, added 2026-12-15, proven on the bench only).
    Daylight, telescope capped, the real mount. (1) On the hand control,
    open Scope Setup, Cord Wrap, and note whether it reads On or Off: the
    route check assumes the mount goes the short way round, which is what
    Off means. If it reads On, say so before anything else. (2) With the
    mount connected and its position showing, GoTo a target well clear of
    the Sun on the far side of the sky from it: it must go as before, with
    no "could not be read" refusal. (3) Pull the hand control's cable, and
    while the notification bar says the link is lost, GoTo any target: it
    is refused and nothing moves (the words may be the Sun guard's "could
    not be read" or the lost link's). Plug the cable back in and press
    Space. Send the log: the `[SUNGUARD]` lines.
115. **Record start and format changes no longer freeze the app** (debt
    C8, added 2026-12-15, proven on the bench only with a stand-in camera;
    indoors, camera capped, no sky needed). (1) Set the exposure to 5 s and
    let a frame or two arrive, then change the frame size (or press
    Record): the window keeps redrawing and answers clicks within about a
    quarter of a second, where it used to hang for up to 10 s. (2) Back at
    a normal planetary exposure (about 10 ms), watch the fps for a minute:
    it reads the same as before, and the log shows no `Pipeline wedge`
    lines while frames flow. (3) Record twice in a row: the second start
    is quicker, and the log's `[WriteBuffer] Allocated ... (pages touched
    in N ms)` line appears only when the buffer had to grow. Send the log.
116. **Closing the app waits for its side jobs** (debt C4, added
    2026-12-15, proven on the bench only; indoors, no sky needed). (1) With
    RetroSeconds set and the camera running for a minute, press
    Ctrl+Shift+K and close the app straight away: the window waits for the
    save, the log shows `[RETRO] waiting for the save to finish` and then
    `[SHUTDOWN] waited ... ms for 1 side job(s)`, and the retro SER opens
    whole in SER Player (its frame count matches the `saving N frames`
    line). (2) Jog the mount from Dash and close mid-jog: the axis stops,
    and the app closes within a second. (3) Close a few seconds after a
    GoTo completes: the app closes at once, not after 3 s. Send the log.
117. **The CPWI path stops the mount if the app freezes or crashes**
    (debt S2, added 2026-12-15, proven on the bench only; indoors with
    CPWI running and the mount powered). (1) Start the app with CPWI
    connected: the log shows `[SAFETY] Heartbeat watchdog armed on the
    ASCOM path (timeout=8000ms)`. (2) With nothing moving, leave a message
    box open for 15 s (say the Recall framing question): the log shows
    `nothing this app started is moving; mount left alone`, and a GoTo
    afterwards is not refused. (3) Use the app normally for half an hour
    (GoTo, jog, guiding): no `WATCHDOG FIRED` line appears. (4) If the
    window ever hangs for more than 8 s during a jog or a GoTo, the mount
    stops and the log shows `[ASCOMMount] *** WATCHDOG FIRED` and
    `Watchdog stopped both axes`; GoTo and jog are then refused until STOP
    is pressed. A crash shows `[CRASH] Sending
    emergency mount stop` and `[ASCOMMount] Emergency stop (crash path)
    sent`. Send the log.
118. **STOP on the focuser is not held up by a replaced move** (debt M5,
    added 2026-12-15, proven on the bench only for the backlash leg;
    indoors, no sky needed). Start a long focuser move (a few thousand
    steps), type a new target while it runs, and press STOP straight
    after: the focuser stops within a fraction of a second, and the log
    shows `dropped: STOP was pressed while the move in flight stopped`
    (or the new move starting, if the first had already stopped). Send
    the log.
119. **The cord-wrap figure counts GoTos, including the long way round**
    (debt M4, added 2026-12-15, proven on the bench only; indoors in
    daylight with the tube capped is fine, no sky needed). (1) Press
    CABLES OK, then GoTo a target about 150 degrees of azimuth away and
    watch the wrap figure beside Az: when the GoTo ends it reads close to
    the turn the mount made, where it could read near zero before if a
    poll was missed. (2) GoTo back: the figure falls back toward zero.
    (3) If the hand control's cord-wrap setting is on, GoTo a target that
    makes the mount go the long way round (it turns away from the target
    at first): the figure grows by the long turn, near 360 minus the short
    one. Send the log: the `[CordWrap]` and `[CORDWRAP]` lines.
120. **A jog from the arrow keys or the phone stops HOME** (debt M2, added
    2026-12-15, proven on the bench only; indoors in daylight with the
    tube capped is fine, no sky needed). (1) Slew the mount well away from
    home, press HOME, and while it drives press an arrow key: HOME stops at
    once, the log shows `[HOME] stopped: an arrow-key jog`, and the mount
    moves only as the key says. (2) Press HOME again: it goes home
    normally, with no `reversing its direction` line. (3) Repeat (1) with a
    jog from Dash or the phone: the line reads `a remote jog`. Send the log.
121. **Unsafe GoTos and focuser moves from Dash are refused, no dialog**
    (debt M3, added 2026-12-15, proven on the bench only;
    indoors in daylight with the tube capped is fine, no sky needed).
    (1) From Dash, GoTo a target below your horizon limit (or below 10
    degrees if no horizon is set): nothing moves, the notification bar and
    Dash say `Remote GoTo refused`, and no dialog opens on the PC. (2) If a
    keep-out sector is set, GoTo a target inside it from Dash: refused the
    same way. (3) Start AUTO FOCUS, then send a focuser move from Dash: the
    log shows `move_eaf refused: autofocus is running` and the sweep goes
    on. (4) A GoTo from Dash to a target well up in the sky goes as
    before. Send the log.
122. **STOP reaches the mount ahead of the position reads** (debt M1,
    added 2026-12-15, proven on the bench only with a stand-in hand
    control; indoors in daylight with the tube capped is fine, no sky
    needed). (1) Jog an axis at rate 9 and press Space after a second or
    two, five times: the axis stops at once each time, and each
    `[MOUNT-IO] axis N stop ... acked in N ms` line reads well under
    300 ms. (2) Start a GoTo far across the sky and press Space mid-slew:
    it stops at once. (3) Unplug the hand control's cable and press
    CONNECT on a port that is not the mount (any spare COM port): the log
    says what failed, rather than carrying on silently. Plug back in and
    connect normally. Send the log.
123. **WinJUPOS opens a packaged night with no hand edits** (phase 192.1,
    added 2026-12-15, proven on the bench and in the emulator test only;
    indoors at StarMachine, no sky needed, or on the next Jupiter night).
    (1) In `rig.ini` set `NameConvention=WinJUPOS` and `ObserverCode=` your
    WinJUPOS observer code, then record two or three short Jupiter Lights.
    Each finished file is named like `2026-12-17-0411_0-RW-Jupiter.ser`
    and has a `_winjupos.txt` beside it; the log says `Renamed for
    WinJUPOS:`. (2) Open them in WinJUPOS (Image measurement, or derotation
    of a stack named the same way): it reads every date and time from the
    name with nothing typed, and the time matches `MidUT` in the
    sidecar. (3) Check `CM_II` in the sidecar against WinJUPOS's own
    System II figure for that time (within 0.1 degree). (4) Set
    `PackageRename=0`, record once: the plain name stays and the sidecar
    says `Renamed=no` with the WinJUPOS name in it. Send the log and one
    sidecar.
124. **One focus and temperature panel in the lower right** (phase
    174.10, added 2026-12-15, built on the bench; indoors with the camera
    and focuser connected, no sky needed, weather on if you have it). (1)
    The top left no longer shows the focus lines, and the lower right
    shows one panel where the small CAM/FOC chart was: the AF and since-AF
    lines and the trend with Tube-air at the top, then the focus,
    temperature and humidity plots. (2) Each line has its own colour and
    its key under its plot names it with a reading that matches the status
    bar and `Shift+T` (FOC, CAM, AIR in the unit chosen in Settings). (3)
    Switch Settings to °C and back: the temperature range and readings
    follow at once. (4) It covers neither the histogram nor the FRAMES line
    at your usual window size and in full screen (`F11`); in a smaller
    window it gives up the humidity plot first. (5) Night vision turns it
    red and the dew point and cloud lines stay dashed. (6) `U` hides it.
    Send a screenshot either way.
125. **AVI recordings open in the stacking tools** (phase 147, added
    2026-12-16, proven on the bench only; indoors, camera capped is fine
    for steps 1 to 3). (1) With the camera at RAW8, set CAPTURE's Format
    to AVI and record 30 seconds: the file ends in `.avi` and its frame
    count in the log matches the status. (2) Open it in AutoStakkert, PIPP
    and VirtualDub (or any player): each opens it, shows the right size
    and frame count, and the Bayer pattern debayers to colour in
    AutoStakkert. (3) Record 2 minutes at full sensor so the file passes
    1 GB, and open it again in all three. (4) Set the camera to RAW16 with
    AVI chosen: a warning shows at once, and RECORD says AVI holds 8-bit
    and does not start. (5) Under the sky, record Jupiter as AVI and stack
    it in AutoStakkert by hand, then with the app's [STACK] if it accepts
    the file. Send the log and the AutoStakkert result.
126. **TAKE TIFF saves a still, and greys out while recording** (phase
    148.1, added 2026-12-16, proven on the bench only; indoors, no sky
    needed for steps 1 to 4). (1) On the camera panel's tab 3, check the
    STILL IMAGE (TIFF) section sits between CAPTURE and NOTES and nothing
    is clipped. (2) With Data on RAW, press TAKE TIFF: a `_Still_..._RAW_`
    `.tif` appears in the output folder within about a frame, and the
    section shows its name. Open it in Siril or Photoshop: grey Bayer
    mosaic at the camera's depth (16-bit files read as 16-bit). (3) Switch
    Data to RGB and press again: the file is colour and the colours are
    right (red planet stays red, not blue). (4) Press RECORD: TAKE TIFF and
    the Data choice grey out at once and ignore clicks; press STOP and
    they come back. (5) Under the sky, take a RAW TIFF of the Moon at 16
    bit and check its description (File info in Photoshop, or `exiftool`)
    shows the target, exposure, gain and UTC. Send the log and one file.
127. **A real time server answers the clock check** (phase 141.1b, added
    2026-12-15, proven on the bench only against a stand-in server on the
    loopback; indoors, no sky needed, StarMachine on its usual network).
    Start the hardware build and wait a minute. Pass: the log has a
    `[CLOCK] PC clock ... s behind UTC` (or `ahead of UTC`) line `against
    pool.ntp.org`, with `+/-` under 0.050 s and no `NOT confirmed`. A line
    that says `clock not checked` instead means no reply came: send it,
    because the mutual events depend on this. If your network has its own
    time server, `TimeServer=` in rig.ini may now name it with a port, as
    `192.168.1.5:123`. Send the log.
128. **One Galilean mutual event, recorded** (phase 141, added 2026-12-15;
    J, Shift+J and the recording window proven in the emulator only, with
    a made-up event). A clear night with Jupiter well up, at the scope.
    Press J: the log lists the coming events at this site. Pick one whose
    recording window is in the dark with Jupiter above about 30 degrees,
    GoTo Jupiter, frame it so the two moons named stay in the picture for
    the whole window, and set gain and exposure so neither moon clips.
    At least a few minutes before the window opens, press Shift+J. Pass:
    `[PHEMU] armed`, a `[PHEMU] clock before: PC clock ...` line (as in
    item 127), the recording starting and stopping by itself on the
    window, `[PHEMU] clock after`, and `[PHEMU] observation sheet written`,
    with a `PHEMU_...` SER and its `<ID>.txt` sheet side by side in the
    captures folder. Do not touch exposure or gain while it waits or
    records. Send the log and the sheet; the light curve is then made on
    StarMachine with `phemu_lightcurve` (141.2), which has never seen a
    real event.
129. **Every recording's finest detail on record** (185.1b, added
    2026-12-15, proven on the bench only). Indoors first, with the
    emulator: record a 30 s run on the emulated Jupiter with no STACK mode
    on; the log shows `[DETAIL] run` lines every 2 s and `[DETAIL] run
    best ... on record` at the stop, and the run's `_observation.txt` has
    `detail_arcsec` and `detail_fraction`. Move the focuser a few steps off
    focus and record again: the figure must get larger. Then on a planet,
    colour preview, any STACK setting: record two 60 s runs, one sharp and
    one defocused by a few EAF steps. Pass: both records have the lines,
    the defocused run's `detail_arcsec` is larger, and a FITS run's header
    has `DETAIL` and `DETAILFR`. Expect nothing finer than about 0.8" at
    0.2"/px (the colour sensor's 2x2 grid). Send the log and the two
    records.
130. **When the mirror will be ready, against when the runs sharpen**
    (phase 189.1, added 2026-12-16, proven on the bench only with a
    simulated tube; weather on). (1) Indoors with the focuser connected,
    the lower-right panel's last line reads "Mirror: tube ... against the
    air, learning how fast it cools" (dim), or "needs the air temperature"
    with weather off; switch Settings to °C and back and it follows; Dash's
    EAF FOCUSER card shows the same on its MIRROR row. (2) On a night the
    scope comes out of the house warm, start the app as soon as it is set
    up and leave it. After about ten minutes the line turns amber with
    "Mirror about ... ready in about N min". Write down the clock time it
    promises at 30 minutes. (3) Run as usual and note when the Detail meter
    (or the seeing figure) stops improving on the same target. Pass: the
    promise lands within about 20 minutes of that, and the line says
    "ready" by then. (4) On a night the air keeps falling, it should say the
    mirror will trail the air instead of giving a time. (5) Note whether
    Tube-air jumps when the focuser motor works hard (an autofocus run):
    if it does, the probe reads the motor and the forecast is too
    pessimistic. Send the log (the `[THERMAL]` lines) and the times you
    wrote down.

131. **COLLIMATE brings a real star's shadow to the middle** (phase 187.1,
    added 2026-12-16, proven in the emulator only). Indoors first, with the
    emulator: TOOLS > COLLIMATE..., START on a locked star; the image shows
    the ring, its centre, the shadow's dot and the arrow, and the window
    walks through three eighth turns and a coach round to "Collimated",
    with the focuser back where it was. Then on a bright star near the
    zenith, cooled down, PLANET LOCK holding it: START, and note whether
    400 steps (`CollimateDefocusSteps`) make a ring big enough to read (the
    window says the ring's size; aim for 60 to 120 px across). Do the three
    learning turns, then the coach's rounds, with NEXT after each. Pass: the
    first and the last offset are in the log (`[COLLIMATE] measure:`), the
    last is under 0.05 of the radius within three rounds, a sharp image of
    a planet afterwards looks at least as good as before, and the focuser
    went back. Send the log, and a note of which screw is A.

132. **Seeing in arcseconds beyond the HUD** (188.1b, added 2026-12-16,
    proven on the bench and in the emulator only). On a planet with the
    default `SeeingMode=planet`: open the status window (`Shift+D`); the
    `SEEING` row shows `planet` and `~x"` within a minute of the lock, and
    the Dash's seeing card shows the same figure. Record a 60 s run: the
    log ends it with `[SEEING] run: median about x" over N figure(s)`, and its
    `_observation.txt` has `seeing_arcsec`, `seeing_figures` (about 12 for
    60 s), `seeing_mode = planet` and `seeing_rough = 1`. Press REPORT and
    send it: the report carries a `seeing` line. Then tap the tube while
    the camera runs: a `SHAKE x Hz` notice should name a frequency and a
    cause. Pass: all four places agree on the figure, and the shake notice
    appears on a tap but not on a still night. Send the log, the record and
    the report.
133. **A satellite transit, predicted and recorded** (phase 190.1, added
    2026-12-16; the list, arming and the countdown proven on the bench and
    in the emulator with a made-up transit that slews nowhere). First,
    indoors: UPDATE ELEMENTS on the Passes tab, open the Transits tab and
    press FIND TRANSITS. Pick two rows and look the same satellite and
    body up on transit-finder.com for your site. Pass: the times agree to
    within about 2 s and the drive (distance and direction to the centre
    of the band) roughly matches its map; OPEN THE LINE ON A MAP lands on
    that line. Then, on a night with a Moon (or planet) transit or a close
    miss well up and no Sun near it: frame the body, set a short exposure
    (a transit lasts about a second), and arm it from the list a few
    minutes before. Pass: `[TRANSIT] armed`, the mount slewing to the body
    a minute before (`[TRANSIT] point: GoTo ...`), `[TRANSIT] lock` at
    15 s, and `[TRANSIT] save` 5 s after, with a `_retro_` SER in the
    captures folder that shows the satellite crossing (or passing close).
    Never try a Sun transit without a full-aperture filter and a solar
    session. Send the log and the SER.

134. **HOME after a Quick Align made before the app starts** (199.2,
    added 2026-12-19, not yet tested on the mount; the owner's report
    from 2026-12-17: home was never kept). Not the owner's usual order:
    on their rig the app starts first and Quick Align follows (item 172),
    and home is then recorded at the Quick Align position as it happens.
    This item is for a night the app was not running at Quick Align
    (restarted, or started late). Quick Align on the hand
    control with the tube level and pointing north, slew to a target,
    then start the app. Pass: the readiness list shows Alignment as
    aligned (no "power-cycle" advice), and after the first slews the
    log has `[HOME] home_set: worked out from the hand control` with the
    button reading HOME ?. Jog about 90 degrees clockwise and press
    HOME: it asks first, then turns back the way it came and stops with
    the tube level and pointing north within a degree or so (note how
    far off it is). Through the night, look for
    `[NexStarMount] Alignment:` lines: none should appear unless you
    re-aligned or power-cycled the mount, and HOME should never say
    home was dropped. Send a REPORT with the `[HOME]` and `Alignment:`
    lines.

135. **The sky map is the right way round** (added 2026-12-19, proven
    on the bench only; the owner's report from 2026-12-17: facing north
    with the scope pointed east, the map showed east and west on the
    wrong sides). Open the sky map (`M`) at zoom 1. Stand facing north
    with the top of the screen towards north. Pass: E is on the right
    and W on the left; the scope's marker sits on the side of the screen
    the tube points to (point it east, then west, and watch the marker
    follow); a bright planet low in the east is on the right. Then
    scroll in on that planet: it stays on the same side of the scope's
    marker as at zoom 1, with nothing mirrored. Click a planet: the GoTo
    goes to that planet. Note anything that still looks mirrored.

136. **PLANET LOCK holds past the meridian, altitude rate 6-10 "/s**
    (added 2026-12-19, proven on the bench only; the owner's report from
    2026-12-17: tracking kept failing high in the sky, nine losses on
    Jupiter from 31 minutes past its meridian). Lock a planet that is
    between about 30 minutes and 2 hours past the meridian and still
    above 55°, and leave it locked for 30 minutes with runs going. Pass:
    no `Guiding abandoned ... corrections were making it worse`, and in
    the `[GUIDE] LOCKED` lines the altitude command (`alt base+corr`)
    never goes below half the base or above one and a half times it. Note
    the lock error the runs report (median and p90): a swing of 10-20"
    that never abandons means the band is holding a tube that lags its
    motor, which points at the altitude clutch or the tube's balance
    rather than the software. Send a REPORT at the end.

137. **FLIGHTS: live aircraft, straight from StarMachine** (phase 204.0,
    added 2026-12-19; parsing and the indicator proven on the bench only,
    the live adsb.fi reply never seen). Indoors first, no sky: start the
    app on StarMachine with the network up. Pass: within 10 s the status
    strip shows `FLIGHTS n` in green, and the log has
    `[FLIGHTS] Flights: n aircraft in the air from adsb.fi`. Then set
    `Offline=1` in `rig.ini` and restart. Pass: `FLIGHTS DOWN` in red,
    hovering says offline, and the app works as before. Put `Offline` back.
    Then, outside on any clear night: when you see a plane's lights well up,
    note the time and roughly where it is. Pass: the count was not 0 at that
    moment, and the plane is in the list (the next stage puts it on the
    map; for now, compare with a flight-tracking app on your phone). Send
    the log.

138. **Every ALIGN stamps a point, and Saturn then Uranus corrects GoTos**
    (176.9, added 2026-12-19, not yet tested on the mount; the owner's
    request of 2026-12-19). Before the night, set `AltAzModel=1` in
    `rig.ini` (`[Rig]`); it has read `AltAzModel=0` since 2026-12-05, which
    makes every ALIGN a hand-control sync that replaces the last. MOUNT
    CONTROL's new Model line should then read `Model: no points yet`, or
    `Model: N old, unchecked` in amber if points from an earlier night were
    saved. Quick Align, GoTo Saturn, centre it, ALIGN. The log has
    `[POINT] model: + align point on Saturn`; with old points saved, it
    first says whether they agree with this alignment (kept) or not
    (archived as `pointing_model_<date>.csv`, starting again). Slew to
    Uranus (it will likely land off: LOCATE or centre by hand), ALIGN.
    Pass: the Model line reads `2 pts, 4 terms`, and a GoTo to a third
    target well away from both (Jupiter rising, or a star) lands within
    about a quarter of a degree, where the same GoTo after only one ALIGN
    misses by more (note both misses from the `[POINT] arrive` lines).
    Send a REPORT; `telemetry.db` table `align_point` should hold one row
    per ALIGN with its offset and outcome.

139. **AUTO FOCUS puts your exposure back and focuses unclipped**
    (added 2026-12-19, after 2026-12-17's two presses:
    Jupiter's standard 5 ms was 2.5 times your 2 ms and stayed on
    afterwards; proven on the bench only). On Jupiter, locked and centred,
    set your usual recording exposure (2 ms, gain 300 last time) with AE
    off, and note both figures. Press AUTO FOCUS once. Pass: it starts on
    one press (no "press again" for clipped or faint); the log shows
    `[AF] standard exposure against tonight's light:` saying either
    `fits` or `would clip ... instead` with a shorter exposure; no
    `clipped at the standard` line, or if there is one, the next frames
    are unclipped; and when it ends, `[AF] exposure and gain put back as
    before autofocus:` with your figures, and the CAMERA sliders show
    them. Then set an exposure that clips the disc on purpose and press
    again: it starts, says `the target is clipped now`, and either
    `clipped at the standard ... instead` until the disc is clear or
    `still clipped ... focusing anyway`. REFINE's own verdict is item 82;
    this item only judges the exposure. Send the log.
    per ALIGN with its offset and outcome. Once PLANET LOCK locks after
    those two ALIGNs, the log has `[GUIDE] position from the pointing
    model: alt .. az .. (the hand control says ...)`; note how far apart
    the two are, and whether the lock holds high up (above 60 degrees)
    better than it did on 2026-12-17.
140. **RIG MODEL reads the whole history, indoors** (phase 205.0, added
    2026-12-19; proven on the bench on the recorded night of 2026-12-11/12
    only). No sky needed. Open TOOLS > RIG MODEL... on StarMachine. Pass:
    the headline counts the same nights as `rig_model_inventory.py`'s
    printout, each band's median and 90% are within 0.1" of the printout's
    for the same night, nothing reads "confident" from one night, and
    REFRESH comes back within a few seconds without the preview pausing.
    Then press REPORT: the report folder carries `rig_model.md` with the
    same figures. Send the report.

142. **The temperature model trusts only what it should** (2026-12-19,
    proven on the bench against the rig's own focus history to 2026-12-18).
    First, indoors on StarMachine: `RadukCapture.exe --tool focus_replay
    <logs>\focus_history.jsonl --temp`. Pass: Saturn and Jupiter both read
    "not yet", Saturn because its slope is past 200 steps/C, and the
    `holds<` column shows Jupiter's keeper holds allowing about 66 steps/C.
    Then on a night that cools at least 2 C: run AUTO FOCUS on one planet
    three or four times as the EAF's temperature falls, and leave each
    result alone unless it is plainly soft (a touch-up under 200 steps is
    fine; a hunt is kept but believed far less). Pass: each RUNS start
    logs `[KEEP] temperature model for <planet>: not used, <reason>` or a
    slope under 200 steps/C, never thousands; the Focus and temperature
    window's chart shows only autofocus and hand-set points, not the
    keeper's looks. Whether a keeper hold really means focus within two
    zones (132 steps) is the open question: if a hold's picture visibly
    softens by the end of a sequence, say so. Send the log and the REPORT.
143. **DB: the databases, their sizes and a checked backup, indoors**
    (phase 206.0, added 2026-12-19; every step proven on the bench with a
    fake disk, and a real VACUUM INTO backup of a database being written
    in `database_vault_sqlite`). No sky needed. Press **DB** on the rail
    (the hard drive glyph, below TOOLS). Pass: `telemetry.db` is listed
    with a size close to what Explorer shows for it plus its `-wal`, under
    your `TelemetryDir`, and `object_knowledge.db` says no backup is
    needed. Plug in the E: drive, press **DESTINATION...** and pick a
    folder on it, then **BACK UP NOW**. Pass: the headline walks through
    the steps (consistent copy, check, copying with a percentage, reading
    back), it ends "backed up ... checked", and the folder holds
    `RadukCaptureBackups\telemetry_<date>_<time>.db` and no `.partial`.
    Start a recording during a second backup. Pass: it stops with
    "stopped: a recording started" and leaves no `.partial` behind. If
    Elminster has a share, pick it too and back up once (Pass: same as
    the drive). Then unplug the drive with **AUTO: ON** set. Pass: no
    notice, and the window says it is waiting for the destination. Turn
    AUTO back off if you do not want it. Send the log (`[DATABASES]`
    lines).

144. **The main view's new layout, indoors** (phase 207.0, added
    2026-12-19; proven on the bench and in the UI tour's pictures, not
    yet on your screen). Pull, build and start the hardware build at your
    usual window size, camera connected, frame the full sensor. Pass: the
    image sits at the top with nothing drawn over it, and the band under
    it holds the histogram and sharpness graph on the left and the focus
    and temperature panel on the right; the log has `[VIEW] layout
    dock-bottom ... inside`. The panel's plots have clock times under them
    that match the status strip's local time, a "now" at the right end and
    a dot at each line's end. FRAMES sits right under the sharpness graph
    with the FPS beside it, and `WRITE .. MB/s` while you record a few
    seconds. The status strip no longer shows `EAF <position>`, `CAM ..
    FOC ..` or the FPS while the band shows them; press `U` and they come
    back in the strip. Press 640 and then FULL (or slew to a planet whose
    profile changes the frame): the band stays and no new `[VIEW] layout`
    line appears. Zoom 2X: the band stays. Turn on RETICLE, CLIP, GHOST,
    night vision, a stretch (`L`), a channel (`H`), a display effect (`B`)
    and RGB ALIGN (`V`): the states appear as chips in the top row beside
    the view buttons, SEEING and LIVE/STACK in the band's lines under
    FRAMES, nothing over the image but the reticle, the clip flash and the
    ghost, and the log says `[VIEW] readouts ... fits`. Check the band is
    red like the rest in night vision. Send a screenshot of each and the
    log.

145. **LOCATE chases a planet that left the frame, and finds a miss**
    (phase 208.0, added 2026-12-20; proven on the bench and in emulator
    scenarios, not yet at the scope). Two parts. *A loss:* the next
    time PLANET LOCK loses the planet out of the frame (or, to make one, jog
    it out with the arrow keys at FINE while PLANET LOCK is on), check the
    bar says "The planet left the frame (...). Press LOCATE to chase it" and
    that nothing moves by itself, and the log has `[CHASE] the planet left
    the frame:` with a cause and the edge. Press LOCATE. Pass: `[LOCATE]
    chase:` lines say the cause and the predicted offset, the `[LOCATE] look
    N of M` lines step along the way it left, it says `found at`, `centring
    by` if it was off the middle, and PLANET LOCK locks. *A miss:* GoTo a
    planet that lands out of the frame (or GoTo, then jog it 0.3 deg away
    and press LOCATE). Pass: `[LOCATE] searching around ... centre alt ..
    az ..` and the look points stay within 1 deg of it, with `back to the
    starting point to look` after every look; it is found and locked; pressed
    again during a search it goes back to the start before it stops; if the
    planet crosses the frame while it slews, the log says `planet in a frame
    mid-move` and it goes back there. Send
    the log either way, found or not.

146. **GoTos aimed by the last lock, and a slip reported** (phase 208.1,
    added 2026-12-20; bench only). With `AltAzModel` off, lock on a planet
    and hold it for a minute: the log has `[OFFSET] <planet>: the hand
    control says alt .. az .., the target is at ..` and its offset. GoTo
    another planet and back. Pass: `[OFFSET] GoTo aimed by the last centred
    lock` on each GoTo, and the planet lands in the frame. If the altitude
    axis slips (as it did on 2026-12-19) and the lock is taken again, the
    log and the bar say the offset jumped by more than 0.05 deg and ask for
    an ALIGN on a star, while the slow azimuth creep alone (about
    0.015 deg a minute) does not; after the ALIGN the next lock starts again
    (`[OFFSET] ... the next GoTo is aimed by it`). Send the log.

148. **POINT SOLVE takes its own frame, answers, and puts your settings
    back** (phases 209.0 and 209.1, added 2026-12-20; proven on the bench
    and in the emulator, not yet against ASTAP on the sky). Your two
    reports (2026-12-12 and 2026-12-19) said solving seemed to time out;
    ASTAP had answered "Not enough stars" in half a second, about an old
    frame, to the closed GoTo window. On a planet with PLANET LOCK
    holding it, a 640x480 crop at your planet exposure, the GoTo window
    **closed**, press **POINT SOLVE** on the control panel. Pass: the
    notification bar says at once `taking a 2.0 s frame at gain 350 on
    the full sensor`; the view goes to the full sensor for a few seconds
    and comes back to your 640x480 crop on the planet, at your exposure
    and gain, AE as it was, the lock still holding; the log has `[FORMAT]
    solve frame done -> 640x480`, `solve frame taken; settings back to
    640x480 8-bit, <your ms>, gain <your gain>`, then `[ASTAP] Solved`
    and `[SOLVE] POINT SOLVE: solved ... mount synced` (or a failure
    that says why). Press it during a GoTo (Pass: refused, "the mount
    is still slewing") and while recording (Pass: refused). Press it
    once more and hit ESC during the shot. Pass: `stopped: emergency
    stop; your settings are back` and the crop is back. If the 2 s frame
    finds too few stars, raise `SolveExposureMs` in rig.ini (4000, then
    8000) and say which one solved; if it blows out the planet so badly
    the lock suffers, say so. Send the log and the REPORT.

150. **A recording stops at the cache safety stop and drops nothing,
    indoors** (phase 210.0, added 2026-12-20; proven on the bench with a
    slow disk, not yet on your rig). No sky needed; cap the camera. Pull,
    build and start the hardware build. Open PREFS on the rail. Pass:
    RECORDING SAFETY STOP reads "Stop at 95% full"; press **− 5%** until
    it reads 60%, and the log says `[SETTINGS] recording cache safety
    stop: 60%`. Close Settings. Set FULL resolution, RAW16, the fastest
    exposure, OUTPUT to a folder on the slowest drive you have (a USB
    stick is ideal, S: will do), the limit by time at 30 minutes, and
    press RECORD. Pass: the RAM line under RECORD soon shows `stop at 60%
    in ~m:ss`, and the time falls as the cache fills. When it reaches it,
    the run stops by itself, the bar says "Recording stopped: the
    recording memory cache reached 60% because the disk could not keep
    up", RECORD reads FLUSHING with the frames left, and the log has
    `[CAPTURE] Recording cache 60% full (...)` and `[REC] stopped
    (recording cache full)`. Watch the mount's RA/Dec on the status bar
    while it flushes. When FLUSHING ends, pass: the log's `[CAPTURE]
    Frames:` line shows 0 frames lost to the buffer, `Stopped at the 60%
    recording cache safety stop: all N frames taken were written`, the
    SER opens in PLAY with that many frames, and its `_observation.txt`
    has `cache_stop_pct = 60` and `ended = complete`. Put the stop back
    to 95% (press **+ 5%** seven times) and check `rig.ini` says
    `CacheStopPct=95`. Send the log, and say whether RA/Dec kept updating
    during the flush.

151. **PLANET LOCK on the Moon** (phase 211, added 2026-12-20; proven on the
    bench and against the mount emulator, not yet on the sky). Pull, build
    and start the hardware build. Load the Moon (GoTo or the profile), frame
    it at 3840x2160 on the surface, focused. Press **PLANET LOCK**. Pass: the
    bar says `Locking on the Moon's surface`, the log has `The target fills
    the frame: guiding on the surface itself`, `Moon: the lock's rates
    include its motion` and `base rates include the target's own motion`,
    and it reaches LOCKED. Record three minutes on the terminator and three
    on a mare (Tranquillitatis or Serenitatis, high Sun). Pass: the picture
    holds still on the screen apart from the seeing, there is no `Centroid
    lost`, and the log's `[GUIDE] LOCKED err` stays under about 3" most of
    the time. Then start a recording with PLANET LOCK off. Pass: the
    reminder `Moon recording without a lock` appears. Watch the log while a
    4K run's backlog drains after you stop it: any `[LOOP] the window loop
    stalled` line is wanted, with the time. Send the log and the two SERs'
    names.

152. **The telemetry deck, on its own screen, during a recording** (phase
    212.0, added 2026-12-20; proven on the bench, by its mock-ups and by a
    measured frame time on a cloud CPU, not yet on StarMachine). Pull,
    build and start the hardware build. The Histogram, Sharpness, Focus
    and temperature and Status windows no longer open; one **Telemetry**
    window opens where the Focus and temperature window was. Drag it to
    the spare screen and press `F11`. Pass, indoors: five panels, the
    focus and temperature ribbons (the same lines, keys and readings as
    the dock's panel, every temperature slot under its usual name), the
    sky dome with the tube pointing where the mount says, the histogram
    landscape, sharpness and seeing, and the capture tanks and numbers;
    the clock and REC in the header; text sharp across the room. `1` to
    `5` shows one panel alone, `0` or `Esc` brings the five back, a drag
    turns a panel, a double-click puts it back, `Space` holds them still,
    `A` opens the Focus and temperature window (the AF run curve).
    `Shift+H`, `Shift+Q`, `Shift+T` and `Shift+D` open the deck. Night
    vision turns all of it red. Then the part that matters: start a 4K
    recording at the usual frame rate for two minutes with the deck full
    screen. Pass: no more dropped frames than the same recording with the
    deck closed (record both), the panels stop turning while recording and
    still update about once a second, and the log's `[DECK]` line (one a
    minute) shows `(still: redraw on change)` and under 5% of a core.
    Send both recordings' `[CAPTURE] Frames:` lines, the `[DECK]` lines and
    a screenshot of the deck.

153. **The object panel's rotating facts, indoors** (phase 214.0, added
    2026-12-20; proven on the bench, not yet on the rig). Needs no sky.
    Pull, build and start the hardware build with Ollama running. Set
    `FactRotateMinutes=1` in `rig.ini` for the test (put it back to `0`
    after), open the object panel with `Shift+I` and pick Jupiter. Pass:
    a fact from the knowledge base is up at once with the label FROM THE
    KNOWLEDGE BASE, and the log has `[FACTS] Jupiter: 13 fact(s) from the
    knowledge base` and a line from `telemetry.db` with your recording
    count. Within a minute or two the log shows `[FACTS] queued a checked
    wording` (or `a fact verbatim` with the reason). Watch five changes.
    Pass: each fact is new, a worded one carries WORDED BY THE LOCAL AI and
    says only what its source says (tell me any that adds something), and
    one of them is FROM THIS TELESCOPE'S LOG with numbers you recognise.
    Open Task Manager while the model answers and note its CPU and how long
    it runs (`[FACTS] queued` lines show when each answer came). Start a
    10 second recording while a request is out. Pass: the log shows
    `queued a fact verbatim: cancelled: recording`, Ollama's CPU drops at
    once, and the recording's drop ledger shows no drops. Stop Ollama and
    wait for a change. Pass: a verbatim fact and one `the model did not
    answer` line, no second one for 10 minutes. Pick Saturn. Pass: a
    Saturn fact at once. Send the log (`[FACTS]` lines) and a photo of the
    panel.

154. **A planet ALIGN syncs to where the planet is** (2026-12-19, the
    planet ALIGN bug; proven on the bench by `align_bodies`, not yet on
    the mount). Quick Align, then ALIGN on a bright star near your target
    so the mount starts out right. GoTo Jupiter or Saturn from the sky
    map and centre it on the camera. Open MOUNT CONTROL, press **★ ALIGN**
    and pick the same planet. Pass: the log's `[Align] Syncing to:` line
    gives the same RA and Dec (within 0.0005 h and 0.005 degrees) as the
    sky map shows for the planet, the planet stays in the frame, and a
    GoTo to a star 30 or more degrees away and back to the planet puts it
    in the frame both times. Before this fix the sync was 0.39 degrees
    off for Jupiter and Saturn and the next GoTo missed. Then ALIGN on the
    Moon once when it is up. Pass: its line matches the sky map's Moon.
    Send the log (`[Align]` and `[ALIGN]` lines).

155. **Uranus and Neptune are where the map says** (2026-12-19, the
    planet positions; proven on the bench by `align_bodies` against an
    independent ephemeris, not yet in the eyepiece). After a star ALIGN,
    GoTo Uranus from the sky map with the full sensor. Pass: Uranus is in
    the frame without LOCATE (before this fix the map put it a degree
    away, five frame widths). Then GoTo Neptune (magnitude 8, use the
    camera, not the finder). Pass: in the frame, or found by LOCATE within
    its first ring. If Uranus is in the frame, ALIGN on it and GoTo
    Saturn or Jupiter. Pass: in the frame. Send the log (`[GOTO]`,
    `[Align]` and `[LOCATE]` lines).

156. **A GoTo to a planet opens the full frame, then narrows on the lock**
    (phase 217.0, added 2026-12-20; proven on the bench, not yet under
    the sky). Pull, build and start the hardware build on a planet night.
    Open PREFS on the rail. Pass: FRAME AFTER A SLEW TO A PLANET has the
    check mark on **Full** and the log's start says `[SETTINGS] frame
    after a slew to a planet: Full`. GoTo Jupiter (or Saturn). Pass: the
    status bar shows the full sensor (3840x2160), the profile's gain and
    exposure are in the panel, and the log has `[SLEWFRAME] Jupiter: full
    frame 3840x2160 after the slew; the profile's 480x360 comes back ...`.
    Note how far off centre the planet lands. Press PLANET LOCK. Pass:
    once it reads LOCKED, the frame narrows to the profile's size with the
    planet in the middle, the bar says "The profile's 480x360 frame, on
    the planet", and the log has `[SLEWFRAME] locked: the profile's frame,
    on the planet`. GoTo Jupiter again: full frame again. This time press
    RECORD for a few seconds without locking. Pass: the run is the
    profile's size, centred on the planet. Then open PREFS, pick **Profile
    ROI** (`rig.ini` says `SlewFrame=ProfileROI`) and GoTo the planet once
    more. Pass: the profile's frame straight away, as before. Put it back
    to Full. Send the log, and say how far off the GoTos landed.

157. **The Moon map as the reference** (phase 216, added 2026-12-20; proven on
    the bench with the real map and on made-up Moons, not yet on the sky).
    After item 151, with the Moon locked at 3840x2160: watch the log for
    `[MOONMAP] frame matched` every 15 seconds. Pass: within a minute one
    says `trusted`, its lat/lon is where the Moon map's crosshair and your
    eye put the frame (name the crater in the middle), and the camera angle
    stays within a degree or two between matches. Note the `score` and
    `margin` on a high-Sun mare and on the terminator: those two numbers
    decide whether the bench's thresholds hold. Then GoTo `Moon -
    Copernicus` (or any lit crater), press PLANET LOCK, and wait. Pass: the
    log says the crater is so many px from the middle and `moving the aim`,
    the picture walks slowly until the crater is centred, and stays there.
    Nudge the scope off with an arrow press of about 1' while locked. Pass:
    the lock holds, and within a minute or two the crater comes back to the
    middle. Record a run and look at the Moon map. Pass: its green is a
    rectangle at the camera's angle, and the observation record says
    `moon_pointing_source = image`. Send the log, a screenshot of the map
    and the crater's name.

160. **The Sky Map's wall view and what flies over it** (phase 213.0,
    added 2026-12-20; proven on the bench and in the mock-ups in
    `docs/images/phase213`, not yet on your screen or under the sky).
    Pull, build and start the hardware build an hour before dark, open
    the wall map with `M` on its screen and `F11`. Pass: the sky inside
    the horizon is a gradient that darkens as the Sun sets, with a warm
    glow on the western side through twilight that is gone in full dark;
    ticks round the rim, N, NE, E and the rest inside it, E on the right;
    the telescope at the centre turned toward the crosshair with a dashed
    beam to it, following the mount as it slews.
    Within a minute the log has a `[LAUNCHES] N launches; next ...` line
    and a `[ROADSTER] Horizons table: ...` line, the card at the upper
    right shows the next launch counting down, and the red car is where
    the log's distance and Stellarium's or JPL's own position put it.
    When a plane passes (watch for one in FLIGHTS), it is on the map
    within a couple of seconds where it is in the sky, nose first, with
    a trail behind it and its flight and height; hover it and the tip
    gives its type and distance. Point the scope at it or near its path
    and its ring turns amber with NEAR SCOPE. Lit satellites carry solar
    wings and point along their paths. Start a 2-minute recording: the
    map keeps moving, every 2 s, and the next `[SKYMAP]` line says
    "recording" with draws of a few ms (send the line). Click a plane
    and the car: neither opens a GoTo. If a Vandenberg launch falls on
    a night you are out, check the horizon rocket sits in the west and
    turns to LIFTOFF at the due time. Send screenshots and the log.

161. **REFINE follows a steady slope to focus** (2026-12-20, from the
    01:37 Jupiter REFINE that refused while focus was 5,110 steps in;
    proven on the bench by `focus_walk` and `focus_refine_routine`
    sections 8 and 9, not yet on the sky). On Jupiter or Saturn, focus by
    hand, then turn the focuser 2,000 steps outward with the FOCUSER
    panel and press **AUTO FOCUS**. Pass: the log shows `[REFINE] slope: a
    steady slope toward lower positions`, then `[REFINE] walking inward`,
    and REFINE ends `walked` within about 200 steps of where you had
    focus, sharper than where it began. If instead it says `no clear
    slope` or `plateau`, the five probes could not see focus from there:
    say so, with the five `probe` lines, because that is the answer to
    whether the sharpness score is sensitive enough at the focus exposure.
    Then turn 1,000 steps inward of focus and press it again: it should
    walk outward. Send the log (`[REFINE]` lines) and the REPORT.

162. **A hand correction becomes tonight's baseline** (2026-12-20;
    proven on the bench by `focus_walk`). After any AUTO FOCUS, set focus
    by hand and leave the focuser still for five seconds. Pass: the log
    shows `[FOCUSHIST] hand correction after refine ...` within seconds,
    with the run's decision and `touch` or `search`. Then move the
    focuser 3,000 steps away (FOCUSER panel) and press **AUTO FOCUS**.
    Pass: `[AF] REFINE from ...: tonight's baseline for <planet>: hand
    ... at <your position>` and `[REFINE] tonight's baseline: ... far`,
    and REFINE ends near your position. Whether 50 steps a degree is
    enough to widen an hour-old baseline is the open question: if a
    baseline from earlier in the night leads REFINE to the wrong place,
    say how old it was and how far the temperature had moved. Send the
    log and the REPORT.

166. **PLANET LOCK rides through an altitude motor that lags** (phase
    218.0, added 2026-12-20, from that night's 03:40 loss on Jupiter;
    proven on the bench by `alt_catchup` and on the emulated 8SE
    by `tracking_alt_lag`, not yet on the mount). Lock on Jupiter or Saturn
    with the profile's small frame and leave it locked, ideally from about
    an hour before its meridian, with autorun recording. Nothing to press.
    Pass: the log's `[GUIDE] ... LOCKED` lines now end with `alt motor N
    "/s`, and while the lock holds that number stays within about 1 "/s of
    the altitude command (the second figure after `alt`, plus the third).
    If the altitude axis falls behind again, pass: an `[GUIDE] alt
    catch-up: the motor reads ...` line, the command rises, `[GUIDE] base
    rate follows the lock` lines appear in calm stretches, and the lock
    holds; or, if it is lost, the abandon line says `the altitude motor
    fell behind its command ... calibration kept`, followed within a few
    seconds by `[RELOCK] ... the lock resumes on the kept calibration` and
    `Planet centred`, with the recording carrying on. Send the log and the
    times of anything you saw.

167. **The altitude slack taken up at the meridian** (phase 218.0, added
    2026-12-20; on the bench by `alt_catchup` section 6, not yet on the
    mount). Off by default: set `LockAltSlackTakeUpAs=20` under `[Rig]` in
    `rig.ini` first, and restart the app. Lock on a planet 10 to 20
    minutes before it crosses the
    meridian and leave it locked until 10 minutes after. Pass: the log
    has `[GUIDE] the altitude axis reverses here` and, on the next line,
    `[GUIDE] altitude slack taken up the new way: 20" at 30 "/s`; the
    `LOCKED err` figures in the minute after stay under about 25" and the
    lock is not abandoned. If the planet jumps the new way and is pulled
    back, the take-up is larger than your slack: set `LockAltSlackTakeUpAs`
    in `rig.ini` lower (10); if it still drifts several minutes before
    settling, try 30; if neither helps, set it back to 0. Send the log.

168. **A search in a small frame opens the full sensor** (phase 218.0,
    added 2026-12-20; on the bench by `alt_catchup` section 7, not yet at
    the scope). With a planet's profile loaded (its small ROI up), press
    PLANET LOCK with the planet just outside the frame (nudge it out with
    the arrows at speed 5 first). Pass: after about 10 s of `Search:
    nothing found` the log has `[ACQ] Search: nothing in the WxH frame for
    10 s - opening the full sensor`, the preview shows the whole sensor,
    the search then finds the planet, and once the lock says LOCKED the
    profile's frame comes back centred on it. Send the log.

169. **A pointing model whose points disagree steps aside** (phase
    218.0, added 2026-12-20; an ALIGN starts it again; on the bench by
    `altaz_pointing_model`, not yet on the mount). On 2026-12-20 the
    model held 10 points at an rms of 158.6' and its GoTos missed Jupiter
    by 1.7 deg. Start the app and read the `[POINT] model:` line. Pass:
    with an rms over 10' it says `held back`, and a GoTo to Jupiter goes
    where the hand control says (the log's `[GOTO]` line has no model
    correction). ALIGN on a bright star. Pass: `[POINT] model: held back
    at rms ...: this ALIGN starts it again` and the model then shows 1
    point. ALIGN on a second star 60 degrees or more away in azimuth, then
    GoTo Jupiter. Pass: in the frame. Send the log (`[POINT]`, `[ALIGN]`
    and `[GOTO]` lines).

170. **Calibration takes up the altitude slack until the planet moves**
    (added 2026-12-23; on the bench by `alt_catchup` section 10, not yet
    at the scope). On 2026-12-21 at 19:05, with Saturn near the meridian
    at about 57 deg, calibration failed with `the altitude axis did not
    follow its motor` after 30" of fixed take-up. Lock a planet within
    an hour of its meridian crossing. Pass: the log has `[CAL] alt is
    slow` followed by `take-up push N ... the gears are engaged` and the
    calibration finishes. If it reports `has not followed` after 120",
    the tube is slipping, not in slack: check the altitude clutch. Send
    the log (`[CAL]` lines).

171. **The lock's events and samples say what was true** (phase 205.0b,
    added 2026-12-19; proven on the bench only). A normal night: GoTo a
    planet and let PLANET LOCK lock and hold for a few minutes, once with
    the app driving the axes. Then run
    `python tools/rig_model_inventory.py --db <telemetry.db> --out <folder>`.
    Pass: `lock_event target` is no longer 0 (it was 0 of 740 on
    2026-12-19) and that night's lock events name the planet;
    `lock_seeing` has about one row a second while locked and frames were
    analysed; `lock_exposure_ms`, `lock_gain` and `lock_app_driving` have
    a row at the start and about one a minute after, and
    `lock_app_driving` reads 1 while the app drove the axes. Send the
    inventory printout.

172. **A start with the mount connected: no false stop, alignment kept**
    (phase 199.3, added 2026-12-24; order corrected by 199.4 on
    2026-12-25; on the bench by `mount_link` sections 11 to 13,
    `alignment_filter` and `ready_recheck`, not yet on the mount; triage item 5 of
    2026-12-05/06). Indoors is fine, as Quick Align needs no stars. **The
    app first, then Quick Align** (the owner, 2026-12-25: the hand control
    takes its time and site from the app, so Quick Align needs the app
    running). Power the mount, start the app, then run Quick Align on the
    hand control while the app runs. Pass: the log has `[NexStarMount]
    Mount reports NOT aligned (2 answers) - pushing site and clock`, then
    `Watchdog armed by the app's first heartbeat`, and when Quick Align
    finishes `[NexStarMount] Alignment: the hand control now reports
    ALIGNED`; no `WATCHDOG FIRED`, `EMERGENCY STOP` or `LINK LOST` at any
    point; READY's Alignment row turns aligned without a restart, and
    MOUNT CONTROL jogs at once with no move-lock message. Then press
    READY and **Re-check now** (phase 199.4): the line under the list pulses
    green, the button reads `Checking...`, and within a second or two it
    ends `Alignment re-checked: ALIGNED (the hand control answered in ...)`,
    the same line in the log under `[READY]`. Leave that dialog open for
    a minute: no `WATCHDOG FIRED` or `EMERGENCY STOP`. If `LINK LOST`
    appears while you walk through Quick Align, the hand control stopped
    answering the app during its menus: note how long, and press STOP
    afterwards to free moves. Then quit and start the app twice more
    without touching the hand control. Pass: each start reads `Mount
    reports ALIGNED` and the hand control still says aligned. If a start
    logs `Alignment NOT READ at connect`, note it: that is the case that
    used to push the site and could cost the alignment. Send the log
    (`[NexStarMount]` and `[SAFETY]` lines).

173. **The DEW tab drives the Smart DewHeater Controller 2x** (added
    2026-12-23; on the bench against a stand-in by `dew_heater` and the
    `dew-panel` scenario; the byte layouts are community work checked on
    another 2x, not yet on this one). Indoors or out, with the dew ring
    on a heater port and its thermistor in the matching jack: plug the
    controller's USB-C into the PC, power it from 12 V, start the app and
    open DEW. Pass: the log has `[DEW] connected: Smart DewHeater 2x on
    COMn`, the strip shows DEW, AIR and RING marks at believable
    temperatures, and each press lands within 3 s: MANUAL at 30 % shows
    about 30 % and some watts, OFF shows 0 W, AUTO shows `AUTO n`, 12 V
    OUTPUT turns the jack on and off. Touch the ring after a few minutes
    in MANUAL: it is warm. If it is not found, send the `[DEW]` lines and
    the `[USB]` line for the controller (its USB id). If a press is
    `no acknowledgement`, send the log.

174. **LOCATE centres a find at the edge before the first lock** (phase
    208.2, added 2026-12-23; on the bench by `probe_centre` and the
    emulator scenario `locate-edge`, not yet at the scope). Early in the
    session, before any PLANET LOCK, GoTo a planet and, if it lands in
    the frame, nudge it with the hand control until it sits near an edge;
    press LOCATE. Pass: the log has `[LOCATE] probe 1, altitude`,
    `altitude probe:` and `azimuth probe:` with a share of the ask near
    100%, then `centring by` and `centred: the planet at` within about
    200 px of the middle, and PLANET LOCK locks. `the frame is mirrored`
    should match the diagonal (fitted: mirrored). A `probe lost it` once is
    fine; `both ways` or `did not follow` is a fail. Send the log
    (`[LOCATE]` lines).

175. **A centring left centred keeps the altitude band** (phase 219.0,
    added 2026-12-24, from 2026-12-19 20:05-20:15 on Saturn; on the bench
    by `centred_band` and the emulator scenario `centred-band`, not yet at
    the scope). GoTo Jupiter or Saturn so a plain search starts, then press
    LOCK on the toolbar (not PLANET LOCK, and not ROI afterwards), and leave
    it centring for at least ten minutes. Pass: once `[ACQ] Dwell condition
    met` appears, the log has `[GUIDE] centred: the altitude correction now
    stays within 50% of its rate`, and from then on the altitude figure
    after the base in each `[GUIDE] CENTERING` line (`alt -6.1-0.4 "/s`)
    stays within half the base either way; no `corrections were making it
    worse` abandon. If the tube stalls anyway, the swing it makes should be
    a few tens of arcseconds, not the night's 300 px snap. Send the log
    (`[GUIDE]` lines).

176. **An azimuth that lags its motor is named on screen** (phase 219.1,
    added 2026-12-24, from the three failed calibrations of 2026-12-17; on
    the bench by `tracking_az_lag`, not yet at the scope). Nothing extra
    to do: watch the notification bar whenever a lock calibrates. Pass:
    if a calibration fails on `the azimuth axis kept moving long after the
    motor stopped`, the bar names the azimuth clutch, a cable or dew strap
    at the base, and balance (not just "press PLANET LOCK to try again"),
    and a second such failure the same night says `again (2 times
    tonight)` and that a retry will not fix it; if a calibration passes
    with `[CAL] az: the planet kept moving N s ... (lag)` in the log, the
    bar says `Calibrated, but the azimuth axis kept moving N s`. Either
    way the log has an `[AZLAG]` line with the same words. If you then
    free the base (tighten the clutch, move a cable) and the next
    calibration passes with no `[AZLAG]` line, note that too. Send the log
    (`[CAL]`, `[ACQ]` and `[AZLAG]` lines).

177. **The mount's adapter pulled and put back is found again**
    (phase 219.2, added 2026-12-24, roadmap Track 0 row 4; on
    the bench by `mount_reopen` over a fake port, not yet on the rig).
    Indoors is fine, with the mount powered and the app connected, and
    nothing moving or recording. Pull the hand control's USB serial adapter
    from the PC. Pass: within about 15 s the bar says **Mount moves
    locked** and the log has `*** LINK LOST`, then `Link lost: COMn would
    not open (try 1 ...)`. Wait a minute, then plug it back into the same
    USB socket. Pass: within about a minute the log has `Link lost:
    reopened COMn`, then `Link to the hand control restored; moves stay
    locked until STOP is pressed`, and the bar says **The mount answers
    again. Moves are still locked**; the mount did not move. A jog is
    refused until you press Space or Esc, and works after. If Windows gave
    the adapter a different COM port, note it: the reopen tries only the
    old one. Send the log (`[NexStarMount]` and `[SAFETY]` lines).

178. **A GoTo ends lifting the front-heavy tube**
    (phase 219.3, added 2026-12-24, from the owner's balance check; on the
    bench by `alt_approach` on the emulated 8SE, not yet at the scope).
    GoTo a planet or a bright star between about 20 and 60 deg up. Pass:
    after the hand control's slew the tube moves down a little and back up
    (about 6 s, 360" each way), the log has `[GOTO] altitude approach
    done: down 360" then up 360" ... ending upward; at altitude N the
    tube's weight holds M% ...`, and the target is where it was before the
    two moves. Then press PLANET LOCK: note the `[CAL] alt take-up push`
    lines, if any (fewer pushes than on 2026-12-21 means the slack was
    already taken up), and whether the first centring moves in altitude go
    the right way at once. Once above 70 deg, the line should end `(weak
    this high ...)`; above 85 deg it should say `not done`. If the tube
    rocks or the target ends somewhere else, set `GoToAltApproach=off` in
    rig.ini and send the log (`[GOTO]`, `[CAL]` and `[GUIDE]` lines).

179. **COLLIMATE on the stock secondary screws: the baseline**
    (added 2026-12-24 at the owner's request: "I won't swap the screws
    until we prove [collimation] with the app works"; item 131 on this
    rig, before Bob's Knobs). Same night set-up as item 131: a bright star
    high up, cooled down, PLANET LOCK holding it. Name the screws A, B and
    C clockwise from the top seen from the front, and write down which
    stock screw is which. TOOLS > COLLIMATE..., START, then the three
    learning eighths and the coach's rounds, NEXT after each. Pass, as in
    item 131: the last `[COLLIMATE] measure:` offset is under 0.05 of the
    radius within three rounds, a sharp planet afterwards looks at least as
    good as before, and the focuser went back. Record the baseline: the
    first and last offsets (size and direction) from the log, the ring's
    size, how many rounds it took, and whether any screw was stiff or
    jumped. Do not touch the screws after the last round. Send the log
    and the notes; they are what item 180 compares against.

180. **COLLIMATE again after Bob's Knobs: compared with the baseline**
    (added 2026-12-24; only after item 179 passed). Swap the stock screws
    for the knobs one at a time, each knob in and snug before the next
    screw comes out, so the secondary does not shift more than it must. Then the same
    star, set-up and screw names as item 179, and START. Pass: the first
    `[COLLIMATE] measure:` offset says how far the swap moved the
    secondary (compare it with item 179's last offset); LEARN AGAIN before
    coaching, since the knobs turn differently from the screws; the coach
    brings it under 0.05 of the radius within three rounds, as before; a
    planet looks at least as sharp as after item 179. Note anything that
    differed: the learning turns' size on screen, rounds needed, knobs
    that slip. Send the log and notes beside item 179's.

181. **The checklist before REC says what you see** (phase 220.0, added
    2026-12-24; on the bench by `rec_checklist` and the emulator scenario
    `rec-check`, not yet at the scope). On a planet, press `E` and read the
    Before REC window against your own eye before each of three runs: one
    set as you would normally, one with the focus moved well off after an
    autofocus, and one with the exposure raised until the planet clips.
    Pass: the first shows no CHECK or FIX and RECORD brings no notice; the
    second says SOFT or OUT and the third says how much is clipped, each
    named in the notice as RECORD starts, and all three record. The run
    length line matches when each run stops. Then on the Moon: no "no
    target" line. Note any line you disagreed with, and whether the notice
    was worth reading. Send the log (`[RECCHECK]` lines).
182. **The object panel's profile matches the sky** (phase 221.0, added
    2026-12-24; on the bench by `target_profile` and the emulator scenario
    `target-profile`, not yet at the scope). With Jupiter up, open the
    object panel (`Shift+I`). Check that AZIMUTH and WHERE agree with where
    the tube points, and that rising or setting is right. On a night with a
    Red Spot transit, compare the RED SPOT time with when the spot sits on
    the meridian in the preview (within the few minutes the longitude's
    age allows), and that ON THE DISC names a moon or shadow you can see
    crossing. Then on Mars or Venus, compare LIT with the disc's shape.
    Pass: each line agrees with the sky or the preview, and no line runs
    past the panel's edge on the screen it is on. Note any line that was
    wrong or not worth reading.
183. **The EAF carries on over Bluetooth with its cable out** (phase
    222.0, added 2026-12-24; on the bench by `eaf_bluetooth` and the
    emulator scenario `eaf-bluetooth`, not yet with the real EAF). With the
    EAF on USB and charged, start the app once so it learns the EAF's
    Bluetooth name (`[EAFFocuser] Bluetooth name "..." remembered`). Note the
    position, then pull the EAF's USB cable. Pass: within about 15 s the bar
    says Focuser on Bluetooth at the same number, with the battery; a
    +100 and a -100 move work; the FOCUS tab and the status bar show the
    battery. Plug the cable back in. Pass: within about 15 s the bar says
    Focuser back on USB, at the same number, and nothing moved during
    either switch. Check the battery figure against ZWO's own app if you
    have it. Send the log (`[EAFFocuser]` and `[FOCUS] battery` lines: they
    show the units the SDK reports, which its header doesn't name). If
    Bluetooth is never found, the log says why.
184. **The Red Spot crosses the meridian when the table says** (phase
    225.0, added 2026-12-25; on the bench by `grs_data` and the emulator
    scenario `target-profile`, not yet against the sky). Online, press `J`
    once on Jupiter: the log should say how many Red Spot measurements came
    from jupos.org and the fit (`[GRS] from JUPOS, ... drift ... 68% error
    ...`). On a night with a transit the site sees, note the RED SPOT time
    and its ± on the object panel and the `GRS CM` line on the main view
    (they must name the same minute). Record the preview through the
    transit, or watch it, and note when the spot sits on the central
    meridian. Pass: within the ± shown (68% of the time; twice the ± at
    most). If you measure that night's images in WinJUPOS, put the `.mea`
    file in `GrsOwnMeaFolder`, restart, and check that the panel's source
    line now says "and own WinJUPOS measurements". Note how far out it was.

185. **The mount's position keeps coming while a recording flushes** (phase
    227.0, added 2026-12-25; on the bench by `mount_pos_feed`, not yet on
    the mount). On any target, record a 4K run long enough to fill the
    recording cache (the bar's CACHE reaches the safety stop), and while
    it says FLUSHING, jog the mount a little with the hand control. Pass:
    the log has no `[MOUNT] no position read` line, or one naming only a
    few seconds; `[HOME]` names the jog as a move with its size, timed
    during the flush, not after it. If a `[MOUNT] no position read ...`
    line appears, note its length and whether it says flushing: that is
    the hand control's own limit, and it goes in docs/HARDWARE-LIMITS.md.

186. **Tonight's tracking limits, measured, with the controller's place
    recorded** (phase 228.0, added 2026-12-25; on the bench by
    `track_limits`, not yet against the sky). Before the night, set
    `HeaterControllerOn=tube` or `=tripod` under `[Rig]` in rig.ini, to say
    where the dew heater controller is mounted. The startup log should
    say `[LIMITS] heater controller on the tube's front` (or on the tripod).
    Lock on a planet for at least 30 minutes. Each altitude let-go logs
    `[LIMITS] altitude stick-slip N: let go ..."`. When guiding stops, the summary
    gives the locked hours, the let-go count, the rate per hour, the median
    and worst size, the creep in arcsec a minute on each axis and the
    worst azimuth lag at calibration, in seconds. Pass: the summary appears, names the mounting, and its
    count matches the let-go lines above it. Check one let-go by eye in the
    preview: the size logged should be close to the jump seen (0.203
    arcsec a pixel). On a later night, move the controller to the other
    place and compare the two summaries. That comparison goes in
    docs/HARDWARE-LIMITS.md.

187. **The Red Spot comes into view and leaves when the screen says**
    (phase 215.0, added 2026-12-26; on the bench by `jupiter_plan`,
    `target_profile` and `grs_data`, not yet against the sky). On Jupiter,
    with the object panel open (Shift+I), note the main view's `GRS` line
    and the panel's `next:` line under RED SPOT: they must name the same
    moment and minute. Watch the preview through one of them: "into view"
    is the spot just reaching the following (east) limb, "out of view" it
    just leaving the preceding (west) limb (either may be flipped in the camera's view), "well placed" and "past best" the
    spot about a third of the way from the centre to the limb. Pass: within
    the ± shown, plus a few minutes at the limb, where the spot is
    foreshortened and hard to place. Note the time you saw against the
    time shown, and whether the line moved on to the next moment when it
    passed.

188. **A plane passing near the scope is ringed before it gets there**
    (phase 204.1, added 2026-12-26; on the bench by `flight_watch`, not
    yet against a real plane). Run item 137 first. Outside, with the scope
    on any target and the sky map open (MAP), wait for an aircraft whose
    lights you can see heading toward where the scope points. Pass: it is
    ringed amber on the map before it reaches the scope's spot, and its
    hover reads "passes N deg from the scope in N s". Note the hover's
    seconds, then the moment the plane is closest to where the tube points
    (sight along the tube, or watch the finder). Pass: within about 5 s of
    the hover's time from the internet feed. Note the flight, the seconds
    off, and the hover's "deg/s" figure. Send the log.

189. **A plane in the camera's field is named beside the preview**
    (phase 204.2, added 2026-12-26; on the bench by `flight_watch`, not
    yet against a real plane). Run item 137 first, and have
    `PlateScaleArcsecPx` set in `rig.ini`. Outside, with the scope on any
    target, wait for an aircraft whose path will cross near where the scope
    points (item 188's amber ring on the sky map says when one is coming).
    Pass: the information band beside the preview shows its flight, type,
    height and distance with "crosses in N s" in amber before it arrives,
    and "in the field" while it is predicted inside the frame. If a streak
    crosses the live image, note the time against what the line said.
    From the internet feed, expect it to be early or late by a few
    seconds; note by how much. Send the log (`[FLIGHTS] near the field`).

190. **A plane that crossed during a recording is in its record and SER**
    (phase 204.3, added 2026-12-26; on the bench by `aircraft_run`
    and `flight_watch`, not yet against a real plane). Run items 137 and
    189 first. Outside, record any target, and keep recording while an
    aircraft crosses near where the scope points (the preview line says
    "crosses in N s"). After the stop, open the run's
    `_observation.txt`. Pass: it has an `aircraft = ...` line naming that
    flight, with "in the field" and about which frames, and the log has
    `[FLIGHTS] this run: an aircraft crossed the field`. Then play the SER
    (PLAY) and go to that frame. Pass: the streak is there, within about a
    second of frames either side. Note how many frames off it was. After
    the next import, `python tools\ser_record.py --db ... --review`
    lists the run as a golden candidate.

191. **The warning comes before the plane does** (phase 204.4, added
    2026-12-26; on the bench by `flight_watch` and `tone_synth`, not yet
    against a real plane). Set `AudioCues=1` in `rig.ini` and run item 189
    first. Outside, with the scope on any target, wait for a plane that
    the sky map shows heading for the scope's spot. Pass: the notification
    bar shows `Aircraft: ... crosses the field in N s` in amber and counts
    down, two quick high notes sound once, then `... in the field now`.
    Note how many seconds it said at first, and the moment the plane is
    closest to where the tube points (sight along it): within a few
    seconds of the countdown reaching the pass. Pass: a plane that only
    passes near is never warned of, and the same one is not warned twice.
    Send the log (`[FLIGHTS] Aircraft:` lines).
