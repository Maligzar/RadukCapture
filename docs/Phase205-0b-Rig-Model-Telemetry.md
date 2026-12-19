# Phase 205.0b: the telemetry the rig model was missing

Beside [`Phase205-Plan-Rig-Model.md`](Phase205-Plan-Rig-Model.md). The 205.0 export of StarMachine's `telemetry.db` (2026-12-19, schema 7, 73 hardware sessions, branch `report/rigmodel-2026-12-19`) was checked column by column for what the model's terms need. Measured on that export:

| Term | Column | Filled | Cause | Done here |
|---|---|---|---|---|
| lock losses by target | `lock_event.target` | 0 of 740 | `CentroidTracker` passed an empty name; it never knew the target | **filled** |
| lock error against seeing and exposure | anything beside `track_sample` | not recorded | the lock knows neither; the seeing was only in the hourly `seeing` row | **recorded** (`env_sample`, below) |
| who drove the axes when the error was taken | (app-driven guiding vs hand-control tracking) | not recorded | | **recorded** |
| GoTo miss against alignment | ALIGN / lock points | none | the model's points go only to `data/pointing_model.csv` (keeps 40, merges within a degree) | left to PR #420 (`align_point`, schema 8); the inventory reports its coverage once it lands |
| focus against temperature | `temperature` (focuser) | 2,006 of 2,006 whole degrees | inferred: the EAF's probe reports whole degrees (the app passes the SDK's float through unrounded). A sensor limit | the inventory says so |
| seeing against the jet stream | `seeing.jet200_kmh` | 0 of 46 | the Leoben weather service sends no `wind_200hpa_kmh` | not the app's; the service's |
| per-frame timing | `frame.t_utc_ms` | 0 of 11,078,280 | `_quality.txt` has no times; the SER record (203) keeps first, last and best-second times | none |

Not gaps: `mount_move.cause` is empty for hand-control moves by design, and the `run` rows with no target are runs found only in old session logs.

## What 205.0b records

No schema change (PR #420 takes schema 8), so this merges in any order with it.

- `lock_event.target`: the target the app is on, from `telemetry::Context` (`core/Telemetry.h`), which `main.cpp` sets once a second (target, exposure, gain) and on each fresh analysis outside a sweep (seeing, stale after 10 s).
- Beside each `track_sample`, at the same `session_id` and `t_utc_ms`, `env_sample` rows (`LockContextSampler`, `core/TelemetryRecords.h`): `lock_seeing` (score 0..10) every sample while fresh; `lock_exposure_ms`, `lock_gain` and `lock_app_driving` (1: this app drives the axes, 0: the hand control tracks) on a change and once a minute. Join on `session_id, t_utc_ms` for the seeing, and take the latest value at or before a sample for the other three.
- `tools/rig_model_inventory.py` prints a coverage table of the columns the model leans on, the lock-context rows and nights, and the focuser probe's whole-degree count, so the next gap shows in the printout.

Bench: `tests/telemetry.cpp` section 24. On the rig: clear-night item 143.
