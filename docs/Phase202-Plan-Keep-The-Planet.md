# Phase 202: keep the planet on the crop through the meridian

Status: 202.0 `GATED (bench)` 2026-12-12. **Not sky tested.** 202.1 and
202.2 are plan only.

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

## 202.1: the guider at the meridian (plan)

The night's numbers say the altitude loop, not the mount, failed: the
hand control alone held where the guider swung. Candidates, to be
settled on tonight's telemetry and the simulator in
`tests/meridian_slack.cpp` before any change:

- While the altitude rate is slow (the existing `reverseGuardMinBase`
  window), keep the altitude command one-signed and let a stop, not a
  reversal, correct the other way; allow the single reversal the sky
  itself needs only after a sustained one-sided error.
- Or, inside that window, hand altitude back to the hand control's own
  tracking and let free following (202.0) take the residual, recentring
  with a short move only when the window nears the edge.
- Either way: detect a growing swing (error sign changes with rising
  peaks) and calm the loop before the runaway check fires.

## 202.2: lock again after a hand-back (plan)

After the runaway check, the app went to SEARCHING and stayed there. Once
the planet is steady again (free following holding, or the mount quiet),
re-arm acquisition once, with a fresh calibration, and say so; not inside
the meridian window while 202.1 is unproven.

## Sky test

Clear-night item 88.
