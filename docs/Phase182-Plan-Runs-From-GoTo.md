# Phase 182 plan: RUNS that know when to stop, started from GoTo

Status: 182.0 and 182.1 written 2026-11-30 (3.3.128). 182.2 written
2026-12-05 (3.3.149). 182.3 planned.

## The owner's request (2026-11-30)

"We have both GoTo, Night Plan, and Runs. I need Runs to work with these in
coordination. So GoTo should have a configure option so that I can start a
Runs with intention to let it run for a specified period of time. Or a
specified period of viewing such as 'Runs until Poor'."

Asked and answered the same day:
- **"Until Poor" means the sky window**: the MOUNT CONTROL lamp (PRIME,
  GOOD, MARGINAL, POOR, TOO LOW, from altitude and airmass), with measured
  seeing offered as an extra condition.
- **The bounds offered**: N runs (as today), for N minutes, until a clock
  time, until the window falls.

## What existed

- **RUNS** (`core/AutorunRunner.h`, `app/AutorunController.h`): a fixed
  count of runs (`AutorunRuns`), each held to the derotation window,
  focus every few runs, an altitude floor, a seeing hold. It ended on the
  count, the floor, an empty sky or a fault; nothing about time or the
  sky's quality.
- **GoTo**: slews; after it lands the tracker starts searching. No link
  to RUNS.
- **The night plan** (`core/NightPlan.h`, phase 163): each visit is GoTo,
  PLANET LOCK's full acquisition, then RUNS, stopped when the visit's
  window ends. It already chains the three, with its own end.

## The design

**182.0, the runner (pure, tested).** `AutorunRunner::Config` gains a stop
rule: `Runs`, `Minutes`, `ClockTime` (a deadline on the caller's clock) or
`Window` (the sky window as an int, ending at the chosen level or worse).
For the last three, `runs` is a cap when above 0. `stopOnPoorSeeing` adds,
to any rule, an end after the measured seeing has stayed closed for
`poorSeeingSec`. The rule is checked where the runner already decides the
next step, before a sweep or a run, so **a run in progress always
finishes** and its file closes whole. `Inputs::skyWindow` carries the
lamp's window; main.cpp keeps the last valid reading from the 500 ms
readout. The controller's messages say how a session is bounded ("run 3
(until the window is POOR)"); a counted session keeps "2 of 2 runs", the
wording the scenarios expect. Tests: `tests/autorun.cpp`, "182.0".

**182.1, GoTo.** A RUNS row on the GoTo tab below GOTO SELECTED: the rule,
a value (runs, minutes, or HH:MM), the stop window (MARGINAL, POOR, TOO
LOW; POOR by default), "or poor seeing", and **GOTO + RUNS**. Pressed with
an object selected, the GoTo goes out, the bound is held, and when the
slew lands (`WM_USER + 10`) PLANET LOCK's full acquisition starts and RUNS
starts at once with the bound; RUNS waits for the acquisition (157.0c), as
a night plan's visit does. The bound applies to that one RUNS: the rail's
RUNS keeps `AutorunRuns`, and the night plan is unchanged. A GoTo to any
other object before the slew lands drops it. The clock time is local and
rolls to tomorrow when already past.

**182.2, the night plan edited by hand (written, 3.3.149).** The owner,
2026-12-05: "Improve the Plan Tonight of the GoTo capabilities. I should be
able to edit the planning from here so I can have the Runs go for as long as
I want them to." Three things held a visit short: `NightPlanVisitMin`
(20 min, capped at 240, no control), the planner's GOOD/PRIME window, and
the visit's RUNS stopping after `AutorunRuns` runs whatever the slot.

- *Length for the plan.* A box beside PLAN TONIGHT (and `PLAN <length>`):
  minutes, hours (2h), or ALL for each target's whole window. Saved to
  rig.ini; 0 is ALL; the cap is a day. Per target, `NightTarget::visitMin`.
  The planner still keeps visits inside GOOD and PRIME.
- *A visit set by hand.* Pick a visit, type minutes, an end time (HH:MM,
  local, the next after its runs start) or ALL (until the next visit's slew,
  or the plan's end), press SET (`SET <n> <what>`): `EditNightVisitEnd`
  accepts any end, inside the window or not, and counts the minutes again,
  the ones below GOOD named. Refused only into the next visit's slew, a
  ticked pass, or under `NightPlanMinVisitMin`. REMOVE (`REMOVE <n>`) takes a
  visit out and frees its time. Not while the plan runs; while paused, SET
  only keeps the target's length for CONTINUE.
- *Lengths kept.* Each length set is kept by target name in the controller
  and fed to PLAN and CONTINUE's re-plan; CLEAR forgets them.
- *RUNS for the slot.* A visit's RUNS start with the Minutes stop rule (182.0)
  for the slot's minutes left, not the run count. `NightPlanRunsFill=0` puts
  the count back. The plan still ends the visit at its end, as before.
- *Dash.* A length box beside PLAN; each planned visit gets a box, SET and a
  remove button when the plan is not running. Rows carry the visit number
  as a sixth field; `nightplan_visit_min` carries the length.

Not done: the later visits do not move when one grows (it is refused and
names the visit in the way); the next visit's slew is not worked out again
from the new end, a few seconds at most.

**182.3 (planned).** A visit could also end when its target's window falls
below GOOD, rather than only at its planned end, and Dash gets the GoTo
row's controls (166's parity: the app first).

## Not changed

The altitude floor (20 degrees), the seeing hold, focus every N runs and
the ranked list all apply to a bounded session as before.

## Verification

- **Bench:** `tests/autorun.cpp` (each rule, the cap, an unknown window,
  seeing as an option, refusals) and `tests/autorun_controller.cpp`.
- **182.2 bench:** `tests/night_plan.cpp` 27-31 (lengths per target and
  ALL, an end by hand past the window and the plan's end, the refusals, what
  can be typed, the controller's edits and kept lengths). Dash's rows and
  boxes checked in headless Chromium against made-up telemetry.
- **Owes:** the GoTo row and the chain in the emulator (GOTO + RUNS on a
  star with "for 10 minutes", then "until window" on a low target), and on
  the sky.
