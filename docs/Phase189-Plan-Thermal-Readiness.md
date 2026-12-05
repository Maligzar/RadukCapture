# Phase 189 plan: thermal readiness

Planned 2026-12-05 from the best-in-class feature review. Release 3.5.

## Why

A warm tube boils, and the first hour of a night is often lost to it, or captured anyway without anyone knowing why the runs are soft. The EAF reports a temperature on the tube and the app knows the outside air, so it can learn this tube's cooling and say when it will be ready, or that it will not catch up tonight.

## Stages

- **189.0 The model (written, 3.3.138).** `core/ThermalReadiness.h`: Newton cooling, with the tube's time constant fitted from the focuser's own readings (rate of change against the difference, which still works while the air falls). The mirror's lag is the fitted one times a factor (2, INFERRED). Ready is the mirror within 1.0 C of the air (INFERRED). A steady fall in the air gives a permanent trail of rate x tau, and the verdict says so instead of promising a time. `tests/thermal_readiness.cpp`: tau 20 min fitted as 20; a forecast of 100 min against a true 99.
- **189.1 Wired.** Fed every 10 s from the EAF temperature and the air (phase 160 weather, or a typed value). A line in the status window and the Dash ("mirror about +3 C, ready in about 40 min"); the observation record keeps the estimate at each run's start. The mirror factor calibrates itself: the Detail meter (185) and the seeing figure (188) settle when the mirror does, and the time that happens gives the true lag.
- **189.2 Advice.** If the air is falling faster than the tube can follow, say what helps (a cooling fan if fitted, taking the scope out earlier), and fold the expected ready time into the night plan (182).

## Acceptance

- Bench: `tests/thermal_readiness.cpp` (189.0).
- Sky: three nights where the forecast ready time is compared with when the Detail meter stopped improving.

## Guesses to check

- The mirror factor of 2 and the 1.0 C readiness threshold (INFERRED; 189.1 calibrates the first).
- That the EAF's temperature tracks the tube air rather than the motor's own warmth (INFERRED; one indoor log with the motor idle and then busy answers it).

## Versioning

189.0 is 3.3.138.
