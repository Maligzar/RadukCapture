# focus_temp fixtures

`focus_history_2026-12-19.jsonl` is the rig's `focus_history.jsonl` as exported read-only from StarMachine on 2026-12-19 (branch `report/rigmodel-2026-12-19`, `field-results/reports/rigmodel-2026-12-19/`). Sweeps from 2026-11-23 to 2026-12-18, real and emulator.

`tests/focus_temp_model.cpp` section 11 replays it: the Saturn fit of -827 steps/C and the Jupiter fit of -3 that the rig model found both "confident" must no longer be trusted, and the keeper's holds must bound Jupiter's walk.
