# Focus baselines

Each file is one night of focus that the owner judged good, kept as the target
autofocus has to match. `focus` says whose focus it was: `manual` for the
owner's own, `autofocus` for a sweep the owner accepted.

The metric is each run's mean frame sharpness (`core/Sharpness.h`). It scales
with brightness squared and with gain noise, so a baseline only compares with
runs at the same target, exposure, gain and frame size.
`tools/focus_baseline.py compare` refuses any other pairing and says why.

To score a later night against one:

    python tools/focus_baseline.py compare data/focus_baselines/2026-12-12_jupiter_manual.json \
        --runs <bundle>/telemetry/run.csv --frames <bundle>/telemetry/frame_summary_per_run.csv

A ratio near 1.00 is as sharp as the baseline night. Seeing moves the number
too, so read a low ratio against that night's seeing before calling it focus.

| File | Target | Settings | Reference sharp_mean | Runs |
|---|---|---|---|---|
| `2026-12-12_jupiter_manual.json` | Jupiter, owner's focus at EAF 152689 | 3.305 ms, gain 264, 640x480 | 77.95 (76.84 to 78.63) | 27 |
