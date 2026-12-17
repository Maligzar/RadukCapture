# Phase 187 plan: the collimation coach

Planned 2026-12-05 from the best-in-class feature review. Release 3.5.

## Why

On an SCT the defocused star test is the collimation check, and the hard part at the scope is the guess: which of the three secondary screws, which way, and how much. The answer depends on how the camera sits on this tube, so no fixed rule can give it. MetaGuide has a collimation view (recalled, not rechecked); none of the capture programs found in the 2026-10-18 comparison learns this tube's screws and then says the turns.

## Stages

- **187.0 The measure and the solve (written, 3.3.136).** `core/CollimationDonut.h`: `MeasureDonut` finds the ring's flux centre and the dark hole's centre inside 0.7 of the ring radius, and gives the offset in pixels, as a fraction of the radius, and as an angle. `LearnScrew` records how one known turn of one screw moved the offset; `SolveScrews` gives the minimum-norm turns that cancel the offset (three screws, two unknowns), with the residual, as text such as "screw A: +1.3; screw B: +1.2; screw C: -2.6". `tests/collimation_donut.cpp` draws donuts with known offsets and a known screw response.
- **187.1 Wired.** A COLLIMATE tool: the star is centred and defocused by the EAF (an offset in steps from the last autofocus), the donut is measured live with the offset drawn on the image, a three-step "turn screw A by an eighth" learning pass, then the suggested turns. Recentring after each turn uses PLANET LOCK's centroid move or a GoTo back to the star.
  - Built 2026-12-16 (`WIRED (emu)`): TOOLS > COLLIMATE..., `app/CollimationController.h`, `core/CollimationFrame.h`. Departures from the plan: the measure is the median of 8 frames five times a second; the coach rounds turns to half eighths and corrects the learned response each round (a Broyden update), so a screw that moves more than its first eighth showed is caught; recentring is automatic when the ring is a tenth of the frame off the middle, and also a button. The defocus is rig.ini `CollimateDefocusSteps` (400), a guess until clear-night item 131.
- **187.2 In focus.** The Airy ring check near focus on a steady night (a much smaller signal); the detail meter (185) as the final judge.

## Acceptance

- Bench: `tests/collimation_donut.cpp` (187.0).
- Emulator: a synthetic donut with a set offset; following the coach's turns brings it under 0.05 of the radius within three rounds (187.1).
- Sky: one session where the owner follows the coach and the donut offset is recorded before and after.

## Guesses to check

- That 0.05 of the radius is about what the eye can still see (INFERRED).
- That a screw's response stays linear over the small turns used (INFERRED; the learning pass can be repeated).

## Versioning

187.0 is 3.3.136.
