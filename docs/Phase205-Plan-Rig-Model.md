# Phase 205 plan: the rig model

Planned 2026-12-19. The owner, choosing from three proposals that morning: "Start the rig model".

## Why

`telemetry.db` (phase 196) holds every locked tracking sample with its altitude and azimuth, every lock loss, every focus sweep with its temperature, the focuser probe's temperature through the night and every GoTo's miss. Each feature reads its own slice while it runs: the keeper reads the focus history, PLANET LOCK its own errors, the thermal model tonight's tube. Nothing asks what the whole history says about *this* scope, so every night starts reactive. The 2026-12-12 lock losses at Jupiter's meridian were the reactive law overcorrecting at an azimuth rate it had met before.

The rig model fits the history into a small set of terms, each with the evidence it rests on, so later stages can correct ahead of time instead of after.

## What is already recorded (inventory, 2026-12-19)

`tools/rig_model_inventory.py` read StarMachine's `D:\RadukCapture\telemetry\telemetry.db` read-only on 2026-12-19 (1.2 GB, schema 7, 73 hardware sessions) and exported it as branch `report/rigmodel-2026-12-19`. `core/RigModel.h` on that export:

| Term | Recorded in | What the history holds | Fit |
|---|---|---|---|
| Tracking by sky region | `track_sample` (locked, with alt/az), `lock_event` | 73,629 samples on three nights (2026-12-05, -11, -17), 20.9 h locked, 70 lost and 37 abandoned | Confident on 2-3 nights for most bands. East 20-70 and west 30-50 hold 1.3-1.8" median (90%: 2.5-4.5"). **West 50-60: 3.5" median, 13.4" at 90%, 13 losses an hour (three nights). West 60-70: 2.7", 8.8", 9 an hour (two nights).** East 70-80 2.7" / 11.3" on one night |
| Error against azimuth rate | the same samples, per locked minute (rates from the minute's ends) | 1,277 minutes, azimuth rate 11-39 deg/h | Confident, and small: 1.26" plus 0.22" per 10 deg/h. West 60-70 at 37 deg/h is far worse than east 60-70 at 31 deg/h, so the west-side trouble is the side of the meridian, not the rate: a feed-forward on rate alone would not fix it |
| Focus per degree | `focus_history.jsonl` / `focus_sweep` + `focus_followup` (FocusTempModel's rules) | 39 sweeps on four nights | **Not usable.** FocusTempModel calls both targets confident, but Jupiter says -3 and Saturn -827 steps per C. Jupiter's points are the keeper staying put (153,908-153,918 over 13-10 C on 2026-12-17); Saturn's pool nights the T-adapter change made incomparable (scatter 672 steps). One tube cannot do both |
| Focuser probe temperature (not the tube) | `temperature`, sensor `focuser` (the EAF's own probe, whole degrees) and `camera` | about 650 readings a night, three nights | Measured at the probe, confident: it fell -0.9, -0.8 and -0.5 C per hour (median -0.8 C, -1.4 F, per hour); the camera sensor ran 3.6-5.3 C above it. The rig's only real temperature sensors are the PC, the EAF and the camera (the owner, 2026-12-19), so the tube, the mirror and the air are never measured. That the probe follows the night air is inferred; thermal readiness (189) infers the mirror from this probe and the weather service's air figure, which is a forecast, not a sensor |
| GoTo arrival | `pointing` (arrive rows) | 56 arrivals on three nights | Median miss 0.007 deg, 90% 0.050 deg: hand-control-synced arrivals, since `AltAzModel=0` since 2026-12-05. `align_point` (176.9, schema 8) is not in this database yet |

The finding that matters most outside this phase: the keeper (198.2) takes FocusTempModel's slope whenever it says confident, so on a Saturn night it would predict -827 steps per C, held only by its caps (30 steps a move, 100 a sequence). That is a fix for FocusTempModel, not for this phase.

## Stages

- **205.0 Fit it and show it (read-only).** `core/RigModel.h` loads the terms with SELECTs only and fits them: per 10 deg altitude band and side of the meridian, the locked error's median and 90th percentile, hours locked, losses per hour and the mount's rates, with a band flagged as needing help past twice the best band's median or 6" at the 90th percentile; the error against azimuth rate by Theil-Sen over locked minutes; focus per degree by FocusTempModel's own rules, from the database; the focuser probe's temperature trend per night; GoTo arrival misses and the alignment points' count. Every term carries its samples, nights and a confidence: *not enough data*, *one night only*, or *confident* (two nights or more and the term's own minimums). Shown in TOOLS > **RIG MODEL...** (`app/RigModelView.h`, in the chosen temperature unit) and written into every REPORT as `rig_model.md` (Celsius). `tools/rig_model_inventory.py` inventories and exports the database read-only. Nothing in the app acts on the model.
- **205.1 Feed-forward tracking.** PLANET LOCK starts each band from the model's expected correction (the azimuth-rate term and the band's bias) instead of from zero, so the law only trims. Gated on: the 2026-12-19 tracking and alignment fixes (199.2, the map, 202 rate band, 176.9, the model-based lock rates) proven on a clear night, and the azimuth-rate term confident on at least two nights with a rate span past 40 deg/h.
- **205.2 Refocus ahead of the drift.** With a confident focus slope and a confident probe trend, the keeper is told when the predicted walk will pass the critical focus zone, and offers a refocus before the Detail meter shows it. Gated on: FocusTempModel confident (two nights with pairs, a 2 C span inside one night) on the current optical train.
- **205.3 The model in the night plan.** The night plan (182) and the transit planner (190) avoid, or warn about, the bands the model flags, for example by imaging the west side before the azimuth rate passes the band where tracking needs help.

## The contract (205.0)

- Read-only: SELECTs on a read-only connection; no app behaviour reads the model.
- Hardware only: rows count only from sessions whose rig is `sky`.
- Every figure carries its evidence; one night is never called confident.
- Bad values are dropped and counted, never guessed: altitude outside -5..95, error below 0 or past 3600", temperatures outside -60..80 C (the EAF's -273), a GoTo miss that is not a number.
- Failure: no database or a bad open shows the reason in the window and in `rig_model.md`; a failed query leaves its term empty with a note and the rest loads; a table an older schema lacks reads "not recorded"; each table is read newest first up to 2,000,000 rows, with a note when the cap is reached. REFRESH reads on a worker thread; a read that cannot start (the app closing) shows an error rather than a window stuck reading, and the job holds its state by value so it is safe if the window goes first.

## Acceptance

- Bench: `tests/rig_model.cpp` (built data with known answers, the Load contract on a fake database, and the recorded night of 2026-12-11/12 in `tests/data/rig_model/` against an independent numpy computation) and `tests/rig_model_view.cpp` (every window state, both temperature units, the job outliving the window).
- Indoors on StarMachine: clear-night item 140.

## Guesses to check

- That the probe's fall follows the night air (INFERRED: no sensor reads the air, the tube or the mirror; the rig's real temperature sensors are the PC, the EAF and the camera).
- That locked error per band is mostly the mount and not the seeing: the error includes the seeing, so the low bands are worse for that reason alone.
- The thresholds for "needs help" (twice the best band's median, or 6" at the 90th percentile) and the minimums (600 samples a band, 60 minutes and a 20 deg/h span for the rate term) are judgement, not measured.
- Side of the meridian is taken as azimuth below or above 180 deg, which holds for targets that culminate south of the zenith (every planet from this site).
