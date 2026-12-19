# Phase 174: a focus history that learns

Written 2026-11-22 at the owner's request, imaging through cloud: "a big learning opportunity for my autofocus so I want to make sure that I capture the meta data in a way that I can build a history of focusing so that my autofocuser starts to learn ... maybe we even build a skill, an MCP server, and allow an LLM or SLM to get involved with the auto focusing." Status: 174.0 `WRITTEN` (3.3.54); 174.2 `WRITTEN` (3.3.56); 174.1 `WRITTEN` (3.3.58); 174.3 `WRITTEN` (3.3.59); 174.4 `WRITTEN` (next).

## The principle
**The model reads the history and proposes; the deterministic routine focuses; replay judges every proposal against real sweeps before it reaches the sky.**

A language model in the focus loop itself would be slow, would not answer the same way twice, and would read pixels no better than the metrics already do. Where it is good:
- reading hundreds of sweeps for patterns;
- explaining a failure;
- proposing a rule, which replay then tests.

The one live decision it could own is **when** to refocus (from temperature, time and the sharpness trend), which is slow, low-risk and explainable. That is 174.3's optional stage, behind the owner's approval.

## 174.0: record everything, as data (`WRITTEN` 3.3.54)
`<logs>\focus_history.jsonl` holds one JSON line per event (`core/FocusHistory.h`, gated by `focus_history`). It is in the night bundle.

**`"kind":"sweep"`** records:
- **The conditions just before the sweep:** target, filter, profile, exposure, gain, frame, bit depth, focuser and sensor temperatures, altitude, seeing and live sharpness.
- **The result:** start, result, success, message, and backlash measured and in use.
- **The coarse pass:** each position's score **going out and coming back** and the planet's **peak brightness at each step**. A fade shows in the peak before the score: on 2026-11-22 it went from about 200 to about 55. Also the coarse peak and the out/back disagreement.
- **The fine pass:** positions, scores, frame spread and the fade check.
- **The same-sky A/B:** start before, start now, fit, both edge scores and the verdict.
- **Whether the sky changed.**

**`"kind":"followup"`** records the 15 minutes after a sweep:
- each place the owner brought the focuser to rest by hand (still for 5 s), with the best sharpness read there;
- where it settled, and how far that was from autofocus's result.

A new sweep or the app closing ends it. Leaving the result alone is recorded too. The settled position is the ground truth. On 2026-11-22 it was 168,893 against autofocus's 165,984.

## 174.1: a temperature model (`WRITTEN` 3.3.58, first half)
**What is written.**
- `core/FocusTempModel.h` joins each sweep to its followup and makes a point: the focuser's temperature and where the owner settled. A sweep with no followup or no temperature gives no point, so settled focus is never guessed.
- The fit is per target and filter. The slope is the median of pairwise slopes, taken only between two sweeps of the **same night** that differ by at least **1 C** (2026-12-12; it was any two sweeps 0.5 C apart). Each night has its own intercept, the median of its points' intercepts, and the scatter is 1.4826 x the median absolute residual about each night's own line. One bad sweep does not bend it.
- Why per night: an SCT's absolute focuser count moves between nights (the mirror knob, the diagonal, the T-adapter fitted on 2026-12-12), by thousands of steps. Pooling nights fitted that, not temperature: on 2026-12-12 at 03:59 local the old fit gave 2,947 steps/C and the keeper was asked for -2,947 steps after the focuser went from 10 to 9 C. The EAF on the rig reports whole degrees, so a pair 1 C apart is the smallest real change.
- Emulator sweeps go to the same `focus_history.jsonl` and are left out: by `"rig":"emulator"` on sweeps written from 2026-12-12, and on older lines by the emulator's fixed readings (focuser 18.2 to 18.4 C with the camera at exactly 22.4 C).
- Before anything may act on the fit, it needs **6 points, 2 nights that each gave a pair, and 2 C inside one night**. Below that it still fits and reports what it lacks. `Predict` holds for the latest night only; `Shift(fromC, toC)` is the walk between two temperatures on any night.
- `RefocusSuggested(fit, tempAtFocus, tempNow, zoneSteps)` gives true only for a confident fit and a known zone.
- `focus_replay <history> --temp` prints the fit for every target and filter.
- The app logs `[FOCUSTEMP]` beside every sweep: the model's prediction against the sweep's result. That puts the evidence into the history before the model is used.
- Gated by `focus_temp_model`: a -120 steps/C fit over three nights at different absolute focus with an outlier, the one-night case, missing data, flat temperature, separate keys, the night boundary, the 2026-12-12 regression (not confident, small slope, no refocus), and the emulator's sweeps.

**Still to do.** Start autofocus at the predicted position with a narrower sweep, and raise "refocus suggested". Both wait for the model to be confident on real nights and for a critical focus zone in steps (no code holds one yet).

### The original plan
1. **The fit.** Fit settled focus against focuser temperature, per target and filter, robustly: the median slope over pairs (Theil-Sen), with its spread.
2. **Using it.** Autofocus starts at the predicted position with a narrower sweep when the model is confident. A temperature change worth more than the critical focus zone (Phase 161's focus calibration) raises "refocus suggested".
3. **The amount of data needed.** It reports how many sweeps and nights it rests on, and acts only above a minimum.

## 174.2: replay (`WRITTEN` 3.3.56)
- **`core/FocusReplay.h`** reads `focus_history.jsonl`. It includes a small JSON reader, so it has no dependencies. For each sweep it re-runs the decisions that can be repeated from what was recorded:
  - the coarse fit (`FitDirections` on the recorded passes);
  - the same-sky A/B (`SweepSpoiledByFade`, `KeepAfterAB`).

  The fine pass cannot be re-run without its frames, so a replayed result is the recorded one or the start, as the A/B now decides. Each sweep with a followup is scored as recorded and replayed distance from where the owner settled. `Regressions()` lists any sweep that ends more than 50 steps further away.
- **`tools/focus_replay.exe <logs>\focus_history.jsonl`** prints the table and exits 1 on a regression. It is built beside the app.
- **`tools/af_log_to_history.py`** turns a `raduk_log` from before 3.3.54 into history lines. The night and the settled positions are given on the command line (`--night 20261121 --settled 23:10=168893`); a log carries neither.
- **Gated by `focus_replay`**, which holds two sweeps:
  - **The night of 2026-11-22.** The recorded result was 2,909 steps from where the owner settled; replayed today, the start stands, 228 steps away.
  - **CI's case 3.** The fit stays.

  It also checks that a wrong rule is caught as a regression. The converter's self-test runs in CI.

## 174.3: an MCP server for focus history (`WRITTEN` 3.3.59)
**What is written.** `tools/focus_mcp.py`: newline-delimited JSON-RPC on stdin/stdout, standard library only.
- **`list_sweeps(night?, target?)`, `get_sweep(id)`.** Each sweep comes with where the owner settled.
- **`failure_summary`.** Every failed or hand-corrected sweep (moved 200 or more steps) is classified from the record:
  - fade (sky changed, or the start stood);
  - plateau (no peak, by `PassHasPeak`'s 1.15x rule);
  - edge (best at an end);
  - backlash (measured against in use);
  - otherwise unclassified.

  Donut and seeing are not in the record yet, so they are not guessed.
- **`temperature_model(target?, filter?)`.** The same Theil-Sen fit and minimums as `core/FocusTempModel.h`.
- **`replay()`.** Runs the built `focus_replay` over the history. A rule change is a code change: rebuild, then replay. No free-form `rule_change` argument is accepted, because one could not be checked.
- **`propose(change, why)`.** The only writer. It appends to `focus_proposals.md` beside the history with `Status: proposed`.
- **There is no tool that moves the focuser or changes a setting.**

**Connecting it:**
```
claude mcp add focus-history -- python tools/focus_mcp.py --history <logs>\focus_history.jsonl
```

**The self-test runs in CI.** It covers every tool on the night's record, and the real stdio loop end to end.

### The original plan
`tools/focus_mcp.py` is a local MCP server, standard library only, needing nothing online (rule 7).

**Read-only tools:**
- `list_sweeps(night?, target?)`
- `get_sweep(id)`
- `failure_summary`, which classifies each failed or corrected sweep as fade, plateau (no peak), donut, backlash, edge of sweep or seeing
- `temperature_model(target, filter)`
- `replay(rule_change)`

**The one writing tool:** `propose(change, why)` appends to `focus_proposals.md` for the owner to accept. Nothing moves the focuser or changes a setting by itself.

It connects to Claude Code, or to Leoben's existing MCP tool loop and local Ollama model, so an SLM can work on the history on the capture PC. Optionally, and later: a refocus advisor that suggests "refocus now", with its reason, as a notice. It is never an actuator.

## 174.4: watching it (`WRITTEN`, next)

The owner, 2026-12-12: "As the temp changes, focus needs to adjust. Seeing this as a graphical line would help us establish telemetry between focus settings, temp, humidity, cloud conditions." The `Shift+T` window becomes **Focus and temperature** (`gui/TemperatureWindow.h`, drawing from the pure `core/FocusEnv.h`):

- One time axis, a point every 10 s for 12 h: focus position with AF and keeper marks; the focuser, the area's air and dew point (weather source), the camera (dim) and up to two plugged-in temperatures; humidity and cloud.
- Focus against the focuser's temperature with the model's line, each night shifted onto the latest night's offset (`BuildScatter`), and where focus is now.
- A header with tube minus air, the dew margin, the focuser's trend over an hour (`RateCPerHour`; whole degrees make it coarse) and the shift the model puts on the temperature change since the last autofocus.
- Each sweep's conditions gain `area_air_c`, `area_dew_point_c`, `area_humidity_pct`, `area_cloud_pct`, `weather_source`, `weather_age_s`, `tube_minus_air_c`, `focuser_rate_c_per_h`: the paired samples a lagged or tube-minus-air model would need. The model still fits the focuser's reading only.
- `telemetry.db` schema 6: `area_air` and `area_dew_point` rows in `temperature` (source the weather source), and `env_sample` (humidity, cloud, wind, focuser position, once a minute). A dew heater controller is one more `temperature` sensor name. The SER record planned as schema 6 in the roadmap becomes 7.
- A closed device and the EAF's -273 are gaps (they plotted as 0 C), on the preview's trace too.

Not done, on purpose: humidity and cloud are not model inputs, and no lag model is fitted until the paired samples exist.

## 174.6: every run, and whether to trust it (`WRITTEN`, next)

The owner, 2026-12-13, with another tool's autofocus panel and a forum thread on EAF backlash: "combine this autofocus panel example into the temperature panel to achieve what I truly want with autofocusing."

- Each sweep line gains `run_kind` (sweep, fine only, refine, keep, trim, calibrate), `duration_s`, `settings` (step, points, range, frames per point, settle, backlash, overshoot, `backlash_method`, approach direction, the EAF driver's own `driver_backlash`, fine points and frames, `min_r2`), `at.train` (telescope, camera and effective focal length) and `fit` (`core/AfRun.h`: method, metric, minimum, value there, R², left and right trend lines and their crossing, samples used and set aside, verdict and why).
- The fit: a hyperbola through the coarse HFD, a parabola through the fine edge score; up to three far-off samples set aside by trying each set; poor below R² 0.8, unbracketed, a sky change, or out and back visits a quarter apart.
- The model gate: a failed or poor run teaches the temperature model nothing unless the owner moved the focuser afterwards (`TeachesModel`), in the app and in `tools/focus_mcp.py`.
- The window's AUTOFOCUS RUN panel, the runs of this rig and train, stepped with the arrow keys; the FOCUS lane adds the sharpness readout.
- Read against three papers the owner sent; nothing in their searches or operators beat what the routine has (`focus_metric_compare` section 5, and the wiki's Autofocus page).

Not done, on purpose: no automatic retry on a poor run yet, and no Start button in the window; both are next if the panel earns them on Thursday's sky.

## 174.11: kinds of evidence (`WRITTEN` 2026-12-19, next)

- Why: the rig model (phase 205.0) found Saturn at -827 steps/C and Jupiter at -3, both confident. Saturn rested on hand hunts believed like sweeps; Jupiter on the keeper's own non-moves. The keeper would have taken Saturn's, held back only by its 30-step and 100-step caps.
- Owner, 2026-12-19: "Both types are valid, they are just to be trusted in different ways." So each point carries a `Source` (sweep, hand touch, hand search, hold, keeper move) and a sigma; holds never draw a slope but bound it; keeper moves are circular and never used.
- Gates added: a ceiling of 200 steps/C (four times the derived 40 to 50), the slope clear of zero by 2 SE, inside the holds' bound, and agreeing with other targets on the filter. Segments are night and train. The keeper passes the current train and uses the fit's SE as its slope sigma.
- Owner, 2026-12-19: the computer, the EAF and the camera are the only real temperature sensors. The fit uses the EAF's probe.
- Gated by `focus_temp_model` section 11 (synthetic cases and the rig's history in `tests/data/focus_temp`) and `tools/focus_mcp.py --self-test`. Clear-night item 142.

## Owes
- **174.11:** clear-night item 142.
- **174.0:** one night's file read back. Check that the sweep lines carry the coarse curve and the followups catch a hand correction.
- **174.1 to 174.3:** as above.
- **174.4:** a night on StarMachine with the window open: the lanes fill, AF marks land where the sweeps ran, the air and dew point arrive from the weather source, and the header's "since autofocus" matches the log's `[FOCUSTEMP]`.
