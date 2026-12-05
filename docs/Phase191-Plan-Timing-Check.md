# Phase 191 plan: TIMING CHECK, the stamps measured against GPS

Planned 2026-12-05 from the rescore report and the best-in-class feature review. Release 3.7.

## Why

Timing science (Galilean mutual events, phase 141; occultations) needs frame stamps good to a few milliseconds. SNTP proves the PC's clock; it cannot prove how late the camera's stamp is against the photons. A GPS pulse-per-second output lighting an LED in the light path gives a known instant every second, and the frames show where it fell.

## Stages

- **191.0 The analysis (written, 3.3.140).** `core/TimingCheck.h`: from each frame's stamp and the LED region's brightness, the dark and lit levels are found, every switch-on is located, and a frame that is partly lit gives the offset to a fraction of its exposure (delta = k - s - E + fE). Switch-ons that fall in the gap between frames, or next to a dropped frame, give only a bound and are counted but not used. The result is the median offset and a robust spread; it states that it assumes the stamp marks the exposure's start. `tests/timing_check.cpp`: a simulated LED with a set offset of -37 ms and 0.3 ms jitter comes back as -36.96 ms, spread 0.25 ms.
- **191.1 The hardware, chosen with the owner.** A USB GPS with a PPS pin and an LED. Phase 151 already leaves this choice to the owner. Nothing is bought or assumed before that.
- **191.2 The tool.** TIMING CHECK inside `RadukCapture.exe` (the phase 177 pattern): pick the LED region on a recording, run the analysis per ROI, bit depth and exposure, and append the rows to `QUALIFICATION.md`.
- **191.3 The correction.** An optional offset written to the observation record for PHEMU and occultation runs. Frames are never rewritten.

## Acceptance

- Bench: `tests/timing_check.cpp` (191.0).
- Dark room: three runs with the same settings agree within their spread.

## Guesses to check

- That a timing GPS module's PPS edge is good to well under a microsecond (RECALLED; the module's datasheet decides).
- That the LED's own switch-on is fast compared with the exposure (INFERRED: LEDs switch in nanoseconds to microseconds).

## Versioning

191.0 is 3.3.140.
