# Phase 189 plan: thermal readiness

Planned 2026-12-05 from the best-in-class feature review. Release 3.5.

## Why

A warm tube boils, and the first hour of a night is often lost to it, or captured anyway without anyone knowing why the runs are soft. The EAF reports a temperature on the tube and the app knows the outside air, so it can learn this tube's cooling and say when it will be ready, or that it will not catch up tonight.

## Stages

- **189.0 The model (written, 3.3.138).** `core/ThermalReadiness.h`: Newton cooling, with the tube's time constant fitted from the focuser's own readings (rate of change against the difference, which still works while the air falls). The mirror's lag is the fitted one times a factor (2, INFERRED). Ready is the mirror within 1.0 C of the air (INFERRED). A steady fall in the air gives a permanent trail of rate x tau, and the verdict says so instead of promising a time. `tests/thermal_readiness.cpp`: tau 20 min fitted as 20; a forecast of 100 min against a true 99.
- **189.1 Wired (written 2026-12-16).** `core/ThermalFeed.h` feeds the model every 10 s from the Focus and temperature window's own history: the EAF temperature and the air from the weather source (phase 160/165), the newest unbroken stretch with both, a gap over five minutes starting it again. A line at the bottom of the lower-right panel (174.10) in the unit chosen in Settings ("Mirror about +10°F against the air, ready in about 70 min"; a trail when the air falls too fast; dim "learning" for the first ten minutes; dim "tube steady, probably settled" when the tube sits a steady offset off the air for 20 minutes, since the probe is in the focuser housing and the weather is the area's), the same on Dash's EAF FOCUSER card (MIRROR), `[THERMAL]` log lines, and the observation record keeps the estimate at each run's start (`thermal`, `mirror_minus_air_c`, `thermal_ready_min`, `tube_tau_min`). A typed air temperature is not in: with weather off the line says it needs one. Bench: `tests/thermal_feed.cpp`, whole-degree focuser readings as the EAF gives them. Sky: clear-night item 130.
- **189.1b The mirror factor, calibrated.** The Detail meter (185) and the seeing figure (188) settle when the mirror does, and the time that happens, against the run records' `thermal_ready_min` and the `[THERMAL]` lines, gives the true lag. Split from 189.1 on 2026-12-16 because it needs nights of records (185.1b now keeps each run's `detail_arcsec` beside the thermal fields, so the records carry both); until then the factor stays 2 and the threshold 1.0 C.
- **189.2 Advice.** If the air is falling faster than the tube can follow, say what helps (a cooling fan if fitted, taking the scope out earlier), and fold the expected ready time into the night plan (182).

## Acceptance

- Bench: `tests/thermal_readiness.cpp` (189.0).
- Sky: three nights where the forecast ready time is compared with when the Detail meter stopped improving.

## Guesses to check

- The mirror factor of 2 and the 1.0 C readiness threshold (INFERRED; 189.1 calibrates the first).
- That the EAF's temperature tracks the tube air rather than the motor's own warmth (INFERRED; one indoor log with the motor idle and then busy answers it).

## Versioning

189.0 is 3.3.138. 189.1 and later carry no version of their own (versions come from git since 2026-12-05); see `docs/phase-history/189.1-thermal-readiness.md`.
