# Phase 200: RIG CHECK, the gear itself with no sky

## Why

The owner (2026-12-12) watched `tests\run-tests.ps1` say it was testing
autofocus, the EAF and the mount while nothing on the scope moved. That is
by design: the 227 bench suites run on simulated devices, and
`tests/README.md` keeps hardware out of them. He asked for the tests to run
on the real gear, then: "I have a test button already built in
RadukCapture we should focus on enhancing it instead." So the live checks
live in the window TOOLS > SKY SELF-TEST opens (`Shift+R`, phase 195).

## The sort of the bench (`core/RigCheck.h`, `Classified()`)

| Kind | Suites | What happens to them |
|---|---|---|
| Logic | 167 (168 with `rig_check`) | math, parsing, text, files, UI: bench only, nothing on the gear could add to them |
| Rig | 26 | a device path; 17 have a live check in RIG CHECK v1 (the rest are HOME and park, which need an aligned mount, or camera paths v1 leaves out) |
| Sky | 23 | need a target in the sky: already the sky self-test's groups, or later ones |
| Fault | 8 | injected failures; 2 have a safe live form (a move past the EAF's guard refused, a jog that does not move caught), the rest stay on the bench |
| Emulator | 3 | test the simulator itself: no meaning on the gear |

`tests/rig_check.cpp` reads `run-tests.ps1` and fails when a suite is added
without being sorted (`kBenchSuites`).

## The owner's five choices (2026-12-12, "Build with these")

1. **Same window**: ARM and RIG CHECK on the Sky self-test's button row.
2. **Mount envelope**: jog rate 6 (about 0.13 degrees a second) for
   1.5 s, never more than 2 degrees from the start on either axis; HOME and
   park stay out (they need an aligned mount).
3. **STOP halts in place**: nothing moves again; a pass or fail returns
   each device to its start.
4. **No unplug test** in v1.
5. **Results only**: `rigcheck-<time>.json`, never a sky confirmation and
   nothing in `selftest-outbox`.

## The checks (`app/RigCheckController.h`)

- **Camera** (moves nothing): identity; exposure 1, 10, 100 ms each set,
  read back within 1% and with 3 or more frames arriving; gain halfway up
  its range, read back; the box at a third of the sensor and back; a 10 s
  recording through RECORD and its drop ledger (frames written, none
  missing unexplained); the sensor temperature. Settings put back.
- **EAF**: five GO TOs around the start (+span, -span, +span/2, -span/2,
  start; span 200 steps or half the travel guard), each through GO TO's
  own guarded move, starting within 3 s, arriving within 60 s, landing
  within 2 steps; a move replaced in flight lands on the newest target; a
  GO TO further than the guard in one command must be refused with nothing
  moving. Back to the start.
- **Mount**: four jogs through the mount panel's own `SlewFixed` (azimuth
  +, -, altitude +, -), positions from the readout poll's motor counts
  (HOME's feed, no alignment needed); each must move 0.05 degrees or more,
  the two directions opposite; a stop that holds (drift under 0.03 degrees
  in the second after); back to the start with one short jog per axis,
  within 0.15 degrees. Watched every tick: the 2 degree cap, an axis that
  keeps moving after its stop, a mount that stops answering for 5 s. A
  runaway is stopped and never driven back.

## Safety

- ARM (ten minutes, cleared at the end of every run) before RIG CHECK
  will start; refused while a sky run, a recording, PLANET LOCK,
  autofocus, HOME, a slew or a sequence is running.
- STOP, Esc, Space, a jog from the mount panel, a GoTo or the mount
  disconnecting halt the rig check in place.
- Every move goes through the path the app's own buttons use, so the
  travel guard, the trust check and the cord-wrap limit still apply.

## Status

200.0 `GATED (bench)`: `tests/rig_check.cpp` on a simulated rig. The
`main.cpp` wiring is compiled only by CI's Windows builds. Not yet run on
the gear: CLEAR-NIGHT item 86, with the envelope tagged
`UNVERIFIED(item 86)`.
