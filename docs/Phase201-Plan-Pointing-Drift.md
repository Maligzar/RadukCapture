# Phase 201: where the scope points, and drift since Quick Align

Written 2026-12-12. The owner's REPORT from the night of 2026-12-05/06
(`reports/Sky report triage 2026-12-06.md`, item 6), in his words:

> Show at all times where the scope points, relative to north and level
> from Quick Align, to see drift.

It is item 2 of the roadmap's proposed order of 2026-12-10 ("the live
alt/az readout with drift since Quick Align"). The other half of that item,
the lost alignment and the startup watchdog's false stop (triage item 5),
still needs the night's full log from StarMachine; this phase's hand-control
figure is the measurement that would have shown the alignment going.

## What is shown

Two lines under TRK in MOUNT CONTROL, and the main panel's Drift row (the
old HA row, which was a placeholder that never showed anything):

- `ALT 34.2°  AZ 181.5°  +0.4 turn`: where the scope points from north and
  level. From phase 199's motor-count turn count since home, added to the
  hand control's reading at home (alt 0, az 0 after Quick Align). A sync or
  re-alignment does not move it. `(HC)` when the hand control's own reading
  stands in.
- `Drift: HC 0.1°  sky 0.3°`: the hand control against the counts, and the
  sky against the counts since the first lock after home.

## Contract

**Invariants.**

- The counts are used only once each axis's ratio to the hand control has
  been measured over at least 2 degrees of whole moves (rest to rest) and is
  0.9 to 1.1 in size. The sign is taken from the measurement, never assumed.
  Counts measured outside that range are never used, and the log gives the
  ratio (CLEAR-NIGHT item 85 asks whether a turn is 2^24 counts; this answers
  it on the first slew).
- The hand-control figure is taken only from a still mount (the counts moved
  under 0.02 degrees since the last poll), because the two reads in a poll are
  tens of milliseconds apart and a slewing mount moves tenths of a degree in
  that time.
- A hand-control jump of more than half a degree while the counts are still
  is a sync: it is counted and never learned from.
- The sky figure compares fixes made in the same terms. The reference is the
  first fix after home; if the position source changes (hand control to
  counts), or the hand control is synced while it is the source, the next fix
  becomes the reference.
- Without the hand control's reading at home, the counts cannot give north,
  so the hand control's reading stands in.
- A new home (Quick Align, SET HOME, restored) starts the sky record and the
  warnings over. The measured ratios are kept: they belong to the mount. A
  change of count frame starts everything over.

**Failure modes.**

| Case | Result |
| --- | --- |
| The mount gives no motor counts | position is the hand control's; HC drift reads `n/a`; a sync shows in the sky figure |
| The counts are not degrees | measured, logged, never used; `HC n/a (counts)` |
| No home yet | `Drift: no home yet`; the hand control's alt/az still shown |
| No lock yet since home | `sky after a lock` |
| The home lock is busy (HOME driving) | the lines keep their last values; the sky fix waits two minutes |
| A sync while slewing | one bad move cannot settle the ratio (NotDegrees needs three times the motion with no sound move); after the counts are in use, the HC figure shows it at the next rest |

**Thresholds.** HC drift warns past 0.5 degrees and clears under 0.25. Sky
change warns past 1.0 degree and clears under 0.5. One notice and one
`[DRIFT]` log line per crossing.

**Cleanup.** Nothing to clean up: it reads only what the position poll and
the lock already read, sends nothing to the mount, and writes only the log.

## Built

`src/core/PointingDrift.h` (pure), gated by `tests/pointing_drift.cpp`
(a simulated mount with a reversed axis, counts that are not degrees, a
lagging hand control mid-slew, a sync, Quick Align's own error, a slipping
clutch under still counts, turns past a revolution and across north).
Wired in `main.cpp`: fed from phase 199's position poll under `homeMx`,
sky fixes from the same held, centred lock the pointing model learns
from (guide error under 5", LOCKED, a target the GoTo named), every two
minutes.

## Not verified yet (CLEAR-NIGHT item 87)

- That the motor counts follow the hand control at about 1.000 on both
  axes (the `[DRIFT]` ratio lines on the first slew).
- That the HC figure stays near zero through a night with no sync, and
  shows a sync's size when one is made.
- That the sky figure's reference after Quick Align is a degree or two (the
  hand control's own Quick Align error), and how much it moves over a night.
