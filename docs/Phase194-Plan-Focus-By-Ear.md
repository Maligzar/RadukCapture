# Phase 194 plan: focus by ear

Planned 2026-12-05 from the best-in-class feature review. Any release.

## Why

Focusing by hand means turning a knob while watching a number, and the eyes cannot be on the knob, the image and the number at once. A tone whose pitch rises as the image sharpens frees them.

## Stages

- **194.0 The mapping (written, 3.3.143).** `core/FocusTone.h`: one octave per tenfold change in sharpness, anchored at 330 Hz where the session started and held between 165 and 1760 Hz; smoothed over 0.3 s so seeing does not warble; the pitch slides at most half an octave a second. A high tick on a new best (at most one each half second) and a low double tick, once, when sharpness falls 15% below the best: "you have gone past it". Anchored rather than relative to the best, because relative to the best every step of an approach is a new best and the pitch would sit at the top all the way in. `tests/focus_tone.cpp`: a knob walked through focus with 5% seeing noise peaks at 0.13 against a true 0.10, ticks 10 times on the way in and once on the way out.
- **194.1 Wired.** The sound (a looping sine through the Windows audio API, or `Beep` as the fallback), off by default, toggled by a key and the gamepad (phase 172). Fed from the same sharpness the focus panel shows. Once 187.1 is in, a donut mode where the pitch follows the collimation offset instead.

## Acceptance

- Bench: `tests/focus_tone.cpp` (194.0).
- At the scope: the owner focuses by ear and the result is compared with autofocus on the same target.

## Guesses to check

- The 15% "passed" threshold and one octave per decade (INFERRED; set by ear at the scope).

## Versioning

194.0 is 3.3.143.
