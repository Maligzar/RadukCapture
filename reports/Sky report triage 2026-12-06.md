# Sky reports, night of 2026-12-05/06 (local time): triage

Written 2026-12-06 from the night's REPORT hand-offs. Until 2026-12-10 it was
kept only outside the repository; it was copied here then, unchanged apart
from this note and the last section, so the repository holds the record. The
table is as written on 2026-12-06. Where each item stands on `master` now is
in the last section.

Source: the 26 REPORT hand-offs pushed as `report/20261205_182641` through `report/20261206_055233` (app builds 3.3.166, 3.3.176, 3.3.182). Read-only triage; no code changed in this pass.

Status key: FIXED = merged on master after the night (not in the build you used, not yet sky tested). OPEN PR = written, not merged. NOT STARTED = no work yet.

| # | What you reported (reports) | What the logs show | Status / planned fix |
|---|---|---|---|
| 1 | Tracking fails, calibration fails, Uranus won't track, can't pick up at 69 deg, Mars won't center (182641, 194218, 200314, 235936, 050909, 051624, 053448, 054255) | Same signature every time: calibration's altitude nudge barely moves the planet (6-8 px vs 55-104 px in azimuth), or the axes come out 11-33 deg apart; guiding then over-corrects in altitude and is abandoned. Inferred cause: slack in the altitude gears that the short calibration nudge never takes up. | NOT STARTED. Biggest open item. Plan: take up altitude slack before measuring, use a larger altitude nudge, refuse a calibration whose altitude response is tiny instead of guiding on it, and damp altitude reversals. Proven against these logs in the emulator first. |
| 2 | LOCATE does not work (001912, 051726) | Root cause found: with `SkyHorizon` unset in rig.ini, the horizon check treats every altitude as below the horizon, so every search point, and the return to start, is refused in 2 ms. The log never says why. | NOT STARTED. Fix: when SkyHorizon is unset, use the ordinary altitude floor; log the reason a point is refused; refuse at the button with a clear message if nothing is reachable. Phase 176.5 follow-up. |
| 3 | Sky Self Test does not work (001942) | It refused, correctly, but only in the log: SkyHorizon, SkySlewAltMax/SkySlewAz and SkyParkAltAz are not set, and the mount was not aligned. | NOT STARTED. Fix: show the refusal on screen with what to set; add a guided setup for those keys. Phase 195. |
| 4 | Slew to Saturn landed just below it; Jupiter gone after slew away and back (204413, 053118) | Jupiter: the mount arrived exactly where it was sent (0.00 deg off), Jupiter not in frame, so the hand controller's Quick Align itself was off (inferred). Separately the app's pointing model was inventing tilt terms from points bunched on one track. | Partly FIXED: PR 300 (pointing model). The recovery is LOCATE (item 2). Proposed: re-sync the mount on every good lock so a slew-back lands. |
| 5 | Quick Align succeeds but mount says not aligned; losing alignment all night (202509) | App restarted 20:23; the hand controller answered "not aligned" on connect. The startup watchdog also fired a false emergency stop 8 s in. Cause of the lost alignment not found in the tail. | NOT STARTED. Needs the full night log from StarMachine. Startup watchdog false stop to be fixed with it. |
| 6 | Show at all times where the scope points, relative to north and level from Quick Align, to see drift (200858) | Feature request. | NOT STARTED. New small phase: live alt/az readout on MOUNT CONTROL and the main view, plus drift since Quick Align. |
| 7 | Autofocus caused problems, interrupted tracking (182641, 224303) | Sweep of 22 x 600-step moves with a 1,500-step overshoot on a focuser with about 10,000 steps of slack. | Partly FIXED: RUNS now trims instead of sweeping (PR 303). Full autofocus waits for your slack measurement (clear-night checklist item 78), then the overshoot and take-up are set from it. |
| 8 | Focus up and down steps not equal (182641) | Hand steps went through the overshoot path; STOP stranded the focuser. | FIXED: PR 302. |
| 9 | RUNS: something defocused Saturn; had focus then lost it (234022, 042454, 042703) | RUNS refocus was a full sweep; your hand edits to rig.ini were overwritten. | FIXED: PR 303 (trim, 60-step cap), PR 307 (hand edits kept). Slack per item 7. |
| 10 | RUNS not starting a record after the first run (015626) | It was waiting on the seeing gate (180 s), shown only as a toast. | FIXED: PR 305 (says what it waits for; seeing wait off by default). |
| 11 | USB telemetry looks messy; should be a dashboard (001912) | Feature feedback on phase 197. | NOT STARTED. Phase 197 follow-up: dashboard layout. |
| 12 | Reports should give quality feedback on 10+ runs (041110) | Log tail held 3 minutes, mostly mount chatter. | FIXED: PR 306. |
| 13 | (found in the logs) bogus Jupiter shadow events put off 7 refocuses | Bad cache. | OPEN PR 308. |
| 14 | Good: tracking and imaging worked (221706), RUNS tracked great (041110), recovery from lost focus and lock (042948), unfocused to focused (052603) | | To record as sky evidence in sky_sessions.json and Feature Status. |

Suggested order: 2 (small, root cause known), 1 (largest impact), 3, 5, 6, 11, then 14 bookkeeping.

## Where each item stands on master, 2026-12-10

Checked against `master` at `c97643a` (2026-12-07, PR #315) and the merged
pull requests' titles and Phase History rows in `docs/phase-history/`. Nothing
merged since the night has been under a sky. "No commit found" means no merged
pull request's title or Phase History row names it.

| # | Now |
|---|---|
| 1 | Built, not sky tested: #311 (the meridian's altitude slack: slack taken up before measuring, a small altitude response refused or rebuilt, reversals limited), #312 (its dead band only once LOCKED) and #314 (move-and-wait when the altitude tube lags its motor). Clear-night items 79 and 81. |
| 2 | Built, not sky tested: #309 (LOCATE keeps above 10 degrees with no horizon set, and says why a point was refused) and #313 (LOCATE refuses an out-of-bounds target at the button). Clear-night item 80. |
| 3 | Built, not sky tested: #313 (the self-test window lists SET UP FIRST, with LIMITS and PARK HERE). Clear-night item 80. |
| 4 | #300 and #310 (the pointing model learns along a held lock), not sky tested. Re-syncing the mount on every good lock: no commit found. |
| 5 | No commit found. The full night log from StarMachine is still needed, for the lost alignment and the startup watchdog's false stop. |
| 6 | No commit found. |
| 7 | #303 as above, and #315 (phase 198: AUTO FOCUS refines a planet already in focus; the old sweep is `AutofocusMode=sweep`), not sky tested. The slack measurement, clear-night item 78, is still owed; REFINE is item 82. |
| 8 to 10, 12 | Merged as listed above, not sky tested. |
| 11 | No commit found. |
| 13 | Merged: #308. |
| 14 | Recorded 2026-12-10: the night is in `docs/sky_sessions.json`, and the RUNS pass (041110) is in `docs/sky_confirmations.jsonl`. 221706, 042948 and 052603 are not filed there: no single phase is clearly theirs. |

## Item 5, 2026-12-24

Built as phase 199.3, bench only (clear-night item 172), from the tail of
report 20261205_202509 alone:

- **The startup watchdog's false stop.** The NexStar watchdog was armed at
  connect (20:23:28.203), but its heartbeat comes from the window's frame
  loop, which first ran after the layout was set up at 20:23:42.97. It
  fired at 20:23:36.401, 8,198 ms in, with nothing moving. On `master`
  since debt S5 that fire would also have latched the move lock until
  STOP. Now armed by the first heartbeat, as the ASCOM path's always was.
- **The lost alignment, inferred.** At connect the app asked the hand
  control once whether it was aligned and took anything else as "not
  aligned", then pushed the site and clock, which phase 64 found can cost
  a Celestron its alignment. 3.3.166 counted any reply but a clean 1 as
  "not aligned", so a lost or out-of-step first reply after a Quick Align
  made before launch would read exactly as that log does. 199.2 fixed the
  poll but not the connect, where no answer still read as "not aligned".
  Now: up to four tries, two "not aligned" answers needed, and no answer
  leaves the hand control untouched. Not proven to be that night's cause:
  the 3.3.166 log cannot tell a lost reply from a real loss.

