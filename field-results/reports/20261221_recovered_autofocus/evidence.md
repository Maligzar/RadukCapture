# What the logs show: autofocus

- No AUTO FOCUS ran on the rig on the evening of 2026-12-21 (18:03-20:21): no [AF] line in any of those sessions.
  Focus was set by hand (+1000 and +100 hand steps, and other focuser moves that stopped between 154288 and 167447).
  Runs started three times (19:26, 19:34, 20:13) and each said "no sweep before run 1: it starts from the focus it has";
  each was stopped with RECORD before its first focus check (focus every 3 runs).
- The startup lines show why a manual click can wreck a good focus: every move ends outward with a 1500-step
  overshoot ("overshoot 1500 steps, from 3 x the backlash figure ... not measured"), the backlash is the default 200,
  "not measured", and "focuser repeatability not measured". REFINE probes 5 positions 66 steps apart, each probe
  arriving through that overshoot. A drive that does not land where the count says (the open EAF count-vs-motion
  issue) turns each probe into a focus change.
- Exposure and gain differ between the two paths. In telemetry.db, manual REFINE ran at 2.005 ms gain 288-300 (Jupiter)
  and 4.809-5.728 ms (Saturn), from the target's "standard for focusing" exposure ([AF] exposure set to the target's
  standard: Jupiter 5 ms gain 300 in the emulator on the morning of Dec 21), while Runs' focus checks used the run's
  own exposure (1.247 ms gain 307, 2.216 ms gain 277, 2.056 ms gain 282).
- Every manual REFINE on Dec 19-20 was refused ("neither direction reproduced the picture at the start",
  "the scores do not rise to a peak"), while every Runs check kept focus ("sharpness holds at 98-113% of the baseline").

The fix to build (his words): fine-tune an already focused image; use the Runs exposure and gain; never make a large
move away from a Good or Excellent focus.

## The last 40 focus decisions in telemetry.db
| local time | target | kind | before | after | exposure ms | gain | ratio | decision | why |
|---|---|---|---|---|---|---|---|---|---|
| 2026-12-20 04:52:39 | Jupiter | keep | 164655 | 164655 | 2.056 | 282.0 |  | baseline | a new sequence: the picture to keep is score 0.38249, peak 172 at 164655, focuser 10 C |
| 2026-12-20 04:33:55 | Jupiter | keep | 164655 | 164655 | 2.056 | 282.0 | 1.0341383015404513 | none | not moving: sharpness holds at 103% of the baseline (a drop below 90% counts) |
| 2026-12-20 04:23:45 | Jupiter | keep | 164655 | 164655 | 2.056 | 282.0 | 1.0249667000977178 | none | not moving: sharpness holds at 102% of the baseline (a drop below 90% counts) |
| 2026-12-20 04:13:35 | Jupiter | keep | 164675 | 164675 | 2.056 | 282.0 | 0.9939284410177219 | none | not moving: sharpness holds at 99% of the baseline (a drop below 90% counts) |
| 2026-12-20 03:39:14 | Jupiter | keep | 164675 | 164675 | 2.056 | 282.0 |  | baseline | a new sequence: the picture to keep is score 0.37495, peak 170 at 164675, focuser 11 C |
| 2026-12-20 03:27:14 | Jupiter | keep | 164775 | 164775 | 1.247 | 307.0 | 0.9781667320953316 | none | not moving: sharpness holds at 98% of the baseline (a drop below 90% counts) |
| 2026-12-20 03:17:04 | Jupiter | keep | 164775 | 164775 | 1.247 | 307.0 | 0.9815299684438442 | none | not moving: sharpness holds at 98% of the baseline (a drop below 90% counts) |
| 2026-12-20 03:06:53 | Jupiter | keep | 164775 | 164775 | 1.247 | 307.0 | 1.01258834795568 | none | not moving: sharpness holds at 101% of the baseline (a drop below 90% counts) |
| 2026-12-20 02:56:43 | Jupiter | keep | 164775 | 164775 | 1.247 | 307.0 | 0.9488602903712164 | none | not moving: sharpness holds at 95% of the baseline (a drop below 90% counts) |
| 2026-12-20 02:46:33 | Jupiter | keep | 164775 | 164775 | 1.247 | 307.0 | 0.9754702298596667 | none | not moving: sharpness holds at 98% of the baseline (a drop below 90% counts) |
| 2026-12-20 02:36:23 | Jupiter | keep | 164775 | 164775 | 1.247 | 307.0 | 1.003106241454443 | none | not moving: sharpness holds at 100% of the baseline (a drop below 90% counts) |
| 2026-12-20 02:26:13 | Jupiter | keep | 164775 | 164775 | 1.247 | 307.0 |  | baseline | a new sequence: the picture to keep is score 0.40622, peak 148 at 164775, focuser 11 C |
| 2026-12-20 02:00:50 | Jupiter | keep | 156617 | 156617 | 2.216 | 277.0 | 1.1292579749778011 | none | not moving: sharpness holds at 113% of the baseline (a drop below 90% counts) |
| 2026-12-20 01:50:40 | Jupiter | keep | 156617 | 156617 | 2.216 | 277.0 |  | baseline | a new sequence: the picture to keep is score 0.39974, peak 164 at 156617, focuser 12 C |
| 2026-12-20 01:38:14 | Jupiter | refine | 161727 | 161727 | 2.005 | 288.0 |  | refused | not moving: the scores do not rise to a peak (flat, or lowest in the middle) |
| 2026-12-20 00:19:06 | Jupiter | refine | 157783 | 157783 | 2.005 | 300.0 |  | refused | neither direction reproduced the picture at the start; the seeing or the light changed while it ran; back where it began |
| 2026-12-19 22:09:12 | Saturn | refine | 161792 | 161792 | 4.809 | 315.0 |  | refused | neither direction reproduced the picture at the start; the seeing or the light changed while it ran; back where it began |
| 2026-12-19 21:44:48 | Saturn | keep | 161792 | 161792 | 4.809 | 315.0 |  | baseline | a new sequence: the picture to keep is score 1.72533, peak 133 at 161792, focuser 15 C |
| 2026-12-19 20:52:12 | Uranus | refine | 161088 | 161088 | 43.358 | 413.0 |  | kept | not moving: focus is +7 steps +/- 29 away, inside half a zone (33 of 66 steps, mechanical estimate) |
| 2026-12-19 20:15:12 | Saturn | refine | 161088 | 161088 | 5.728 | 298.0 |  | refused | not moving: the scores do not rise to a peak (flat, or lowest in the middle) |
| 2026-12-19 20:14:06 | Saturn | refine | 161088 | 161088 | 5.728 | 298.0 |  | refused | neither direction reproduced the picture at the start; the seeing or the light changed while it ran; back where it began |
| 2026-12-19 19:39:22 | Moon | refine | 160000 | 160000 | 0.857 | 248.0 |  | refused | not moving: the scores do not rise to a peak (flat, or lowest in the middle) |
| 2026-12-18 05:04:07 | Jupiter | keep | 153918 | 153918 | 2.005 | 300.0 | 1.0798486989472316 | none | not moving: sharpness holds at 108% of the baseline (a drop below 90% counts) |
| 2026-12-18 04:53:54 | Jupiter | keep | 153918 | 153918 | 2.005 | 300.0 | 1.0505192061787245 | none | not moving: sharpness holds at 105% of the baseline (a drop below 90% counts) |
| 2026-12-18 04:43:40 | Jupiter | keep | 153918 | 153918 | 2.005 | 300.0 | 0.9971026013295344 | none | not moving: sharpness holds at 100% of the baseline (a drop below 90% counts) |
| 2026-12-18 04:33:27 | Jupiter | keep | 153918 | 153918 | 2.005 | 300.0 | 1.0099160163403456 | none | not moving: sharpness holds at 101% of the baseline (a drop below 90% counts) |
| 2026-12-18 04:23:14 | Jupiter | keep | 153918 | 153918 | 2.005 | 300.0 | 1.077055979756686 | none | not moving: sharpness holds at 108% of the baseline (a drop below 90% counts) |
| 2026-12-18 04:13:01 | Jupiter | keep | 153918 | 153918 | 2.005 | 300.0 | 1.015098499348926 | none | not moving: sharpness holds at 102% of the baseline (a drop below 90% counts) |
| 2026-12-18 04:02:47 | Jupiter | keep | 153918 | 153918 | 2.005 | 300.0 | 1.0914506611661035 | none | not moving: sharpness holds at 109% of the baseline (a drop below 90% counts) |
| 2026-12-18 03:52:34 | Jupiter | keep | 153918 | 153918 | 2.005 | 300.0 |  | baseline | a new sequence: the picture to keep is score 0.36869, peak 201 at 153918, focuser 12 C |
| 2026-12-18 03:22:07 | Jupiter | keep | 153908 | 153908 | 2.005 | 300.0 | 1.1081652369934043 | none | not moving: sharpness holds at 111% of the baseline (a drop below 90% counts) |
| 2026-12-18 03:11:54 | Jupiter | keep | 153908 | 153908 | 2.005 | 300.0 | 1.1964311453081045 | none | not moving: sharpness holds at 120% of the baseline (a drop below 90% counts) |
| 2026-12-18 03:01:41 | Jupiter | keep | 153908 | 153908 | 2.005 | 300.0 | 1.1810052018076278 | none | not moving: sharpness holds at 118% of the baseline (a drop below 90% counts) |
| 2026-12-18 02:45:29 | Jupiter | keep | 153908 | 153908 | 2.005 | 300.0 | 1.069844515805505 | none | not moving: sharpness holds at 107% of the baseline (a drop below 90% counts) |
| 2026-12-18 02:26:15 | Jupiter | keep | 153908 | 153908 | 2.005 | 300.0 | 0.9941939559747823 | none | not moving: sharpness holds at 99% of the baseline (a drop below 90% counts) |
| 2026-12-18 02:07:01 | Jupiter | keep | 153908 | 153908 | 2.005 | 300.0 | 1.1010325601984763 | none | not moving: sharpness holds at 110% of the baseline (a drop below 90% counts) |
| 2026-12-18 01:50:11 | Jupiter | keep | 153908 | 153908 | 2.005 | 300.0 |  | baseline | a new sequence: the picture to keep is score 0.36597, peak 200 at 153908, focuser 12 C |
| 2026-12-18 01:31:47 | Jupiter | refine | 153908 | 153908 | 1.726 | 307.0 |  | refused | not moving: the scores do not rise to a peak (flat, or lowest in the middle) |
| 2026-12-17 21:14:19 | Uranus | refine | 154675 | 154675 | 30.0 | 426.0 |  | refused | neither direction reproduced the picture at the start; the seeing or the light changed while it ran; back where it began |
| 2026-12-12 04:40:41 | Jupiter | keep | 152689 | 152689 | 3.305 | 264.0 | 1.0539518067483804 | none | not moving: temperature predicts -2947 steps, but sharpness holds at 105% of the baseline |
