# Phase 196: one telemetry database that GoTo, autofocus, lock, and seeing all learn from

Drafted and **approved by the owner 2026-12-05**, with one 300-frame clip per target per night (section 4). Owner additions the same day: the emulator never writes the database and the importer never imports emulator data (section 2a); all `_quality.txt` and `_observation.txt` files are still in `D:\RadukCapture\captures`, so every night, 11-07 and 11-21 included, can be backfilled.

## Bottom line

RadukCapture already keeps about a dozen learning stores, each written by one feature and read by at most one tool. None of them can answer "did focus walk because the tube cooled, or because the target dropped 30 degrees, and was the GoTo miss on that slew related?" because the rows never meet. Phase 196 adds **one SQLite file, `telemetry.db`**, that every feature writes to with a shared key (session, run, and UTC time), plus an importer that pulls in everything still on disk. The existing files keep being written for now, because tools and people read them, but the database becomes the thing that survives when the SER is deleted.

It also keeps **small pixel samples per run** (a short cropped clip, best and worst crops, and the stack thumbnail), because telemetry can tune autofocus, lock, seeing, and exposure, but it cannot regression-test a stacker. With those, a 20 GB SER can go and the run is still useful.

## 1. What we already keep (inventory, from the code at master f62470e)

| Store | Written by | Holds | Read by |
|---|---|---|---|
| `object_knowledge.db` (SQLite) | `tools/build_knowledge_db.py` | Star Professor object facts | `core/ObjectKnowledgeDB.h` (loads `sqlite3.dll` at runtime) |
| `logs/raduk_log.txt` + `logs/history/` | every feature, `SessionLog`, `CoreLog` | everything, as text: GoTo, lock, seeing every few seconds, recordings, `[SELFTEST]` | `SessionStats` (phase 124), `guide_report.py`, `af_log_to_history.py`. **Only the newest 30 are kept** (`kHistoryKeep`) |
| `<name>_quality.txt` | SER/AVI/FITS writers | per-frame sharpness | spreadsheets, AS!3 users |
| `<name>_observation.txt` | phase 48 | per-run target, alt, exposure, gain, start, duration | `SessionStats`, `check_recordings.py` |
| `data/pointing_log.csv` | phase 176.0 `PointingRecord` | every goto, arrive, sync, locked: mount readout vs true position, LST, alt/az | 176.x fits |
| `pointing_model.csv` / `_emu.csv` | plate-solve | pointing errors | `AltAzPointingModel` (176.2), sky map layer (176.6), `SessionStats` |
| `logs/focus_history.jsonl` | phase 174.0 | every AF sweep (curve, verdict, temps, alt, seeing) and the hand followup | `FocusTempModel` (174.1), focus replay (174.2), `focus_mcp.py` (174.3) |
| `focus_calibration.ini`, `focuser_position.ini` | 161.3, EAF | steps per micron, last position | autofocus |
| `profiles/*.ini`, `planet_focus.ini` | per-target profiles | exposure, gain, focus per target | profile manager |
| Drop ledger (146.0) | `DropLedger` | SDK, skipped, buffer, unexplained drops per run | **log lines only; no file of its own** |
| Seeing tally (138) | `SeeingTally` | forecast vs measured seeing per hour | **in memory and log only** |
| RUNS baseline (182) | `RunsBaseline` | the "centered and in focus" anchor state | log |
| Sky run / self-test | 156, 195 (PR 282) | `results.json`, confirmations | REPORT, app-opened PRs |
| `docs/sky_sessions.json`, `docs/sky_confirmations.jsonl` | repo, `report_confirm.py` | which build ran each sky night, what was proven | `feature_table.py` in CI |
| Moon map projects (162) | `MoonMapProject` | small text file per project, section to capture file | the stitcher |
| `weather_cache.txt` | `SiteWeather` | forecast cache | weather view |

**Finding (inferred from the code):** the drop ledger, seeing tally, and RUNS baseline only survive as log text, and logs roll off after 30 launches. That is a second way to lose tuning data, separate from deleting SERs.

## 2. The design

**One file, one writer, one key.**

- `telemetry.db`, SQLite in WAL mode, loaded at runtime through the same `sqlite3.dll` loader `ObjectKnowledgeDB` already uses (no new dependency, no build change).
- Location from a new rig.ini key `TelemetryDir`, default `<DataRoot>\telemetry`. On StarMachine you set it to the S drive. Retention: forever.
- A single writer thread owns the connection. Features post small records to a lock-free queue; the thread commits a batch every 2 seconds. Nothing touches the disk on the capture thread. **If the S drive is missing or slow**, records spool to `<DataRoot>\telemetry\spool\*.jsonl` and replay when the database is back, so a sleeping USB drive never costs a frame.
- Every row carries `session_id` (one launch), `run_file` where there is a recording, and `t_utc_ms` (ms). The emulator never writes here at all (section 2a); the `rig` column only makes a row's origin explicit.

**Tables** (columns abbreviated):

- `session` (id, start, end, version, rig, site_hash, never the site itself) and `run` (id, session, target, filter, profile, exposure, gain, ROI, frames, fps, file path, file deleted yes/no, baseline from RUNS).
- `frame` (run, index, t, sharpness, centroid x/y, lock error x/y, brightness, kept or dropped). This is the big one; see sizing.
- `seeing` (t, measured score, forecast class, jet stream) replacing the tally that is lost today.
- `focus_sweep`, `focus_point`, `focus_followup` (the focus_history.jsonl schema, normalized), `eaf_move` (commanded, reached, backlash, duration).
- `mount_cmd` (command, args, response, latency, timeout yes/no) and `pointing` (the pointing_log.csv row, plus the alt-az model residual at that moment).
- `lock_event` (acquire, lost, re-acquire, reason), `drop_ledger` (per run, the four buckets), `temperature` (camera, focuser, ambient if known).
- `report` and `selftest` (REPORT submissions and sky self-test results, with their confirmations), `sky_night` (mirrors `docs/sky_sessions.json`).
- `sample` (run, kind, path, sha256) pointing at pixel files, and `import_source` (path, size, sha256, imported at) so imports are idempotent.

**Why this is the "leverage it all together" part.** Once rows share time and run, the questions that matter become one query instead of three tools:

- Focus vs focuser temperature **and** altitude **and** seeing, per target and filter. Today `FocusTempModel` fits temperature only; tube flexure with altitude and bad-seeing sweeps are confounders it cannot see.
- GoTo miss (from `pointing`) against the time since ALIGN, the alt/az, and the temperature, which tests the 176 account of why misses grow after two hours.
- Lock error per frame against seeing and exposure, so lock gains and exposure can be tuned on what a night actually did.
- Autofocus verdicts against the seeing at the time, so a "failed" sweep in bad seeing is not counted against the routine.
- `focus_mcp.py` grows into `telemetry_mcp.py` (same read-only, propose-only rule), so a model can ask these across every night.

**Unify, not another silo.** In 196.0 the existing files keep being written beside the database (dual write), because AS!3 users read `_quality.txt`, CI reads `docs/sky_sessions.json` in the repo, and `focus_mcp.py` reads the jsonl. Readers move to the database one at a time in later stages; a file is retired only when nothing reads it. The repo copies of `sky_sessions.json` and `sky_confirmations.jsonl` stay canonical for CI; the database holds a mirror.

## 2a. The emulator never writes it

The owner, 2026-12-05: "make sure it ignores emulator data." When the app runs as the emulator, `main.cpp` opens no store and installs no sink, so every `Emit` in core code does nothing. The importer skips a session log that says `Started -- EMULATOR` (or says neither, the phase 124 rule that doubt counts as the emulator), an observation record whose camera is `[EMU]` or that has no camera and falls in no HARDWARE session, `pointing_model_emu.csv`, a `results.json` or `report.json` with `"emulator": true`, and any focus-history or pointing row whose time is not inside a HARDWARE session (those files never said which they were; `--keep-unplaced` overrides). A scenario sandbox (`RADUK_DATA_ROOT`) never reaches `TelemetryDir`.

## 3. Sizing (inferred, to be measured on the first night)

At 150 fps for 3 hours of recording, a night is about 1.6 million frame rows. At roughly 40 to 60 bytes a row that is 65 to 100 MB a night, or about 5 to 10 GB a year at 100 nights. Fine on a 2 TB S drive, forever. If it proves larger, `frame` can switch to one compressed blob per 1,000 frames without changing any other table.

## 4. Pixel samples (so most raw files can go)

Telemetry tunes control loops. It cannot test a stacker: stage 183.3's fixed test set (PR 278) needs real frames, in sequence, with real seeing. Best and worst stills alone are not enough, because alignment and quality ranking need a run of consecutive frames. Per recording, the app keeps in `<TelemetryDir>\samples\<run>\`:

1. **A regression clip:** 300 consecutive frames, cropped to the planet ROI (about 256 x 256), as a small SER, taken around the run's best-seeing second. About 20 to 40 MB.
2. **Best 5 and worst 5 frames**, same crop, as 16-bit FITS (about 128 KB each).
3. **The run's stack thumbnail** (phase 74 quick-look, or 183's stack when it exists) as PNG.

A first-of-night clip per target is always kept; for later runs the same target, the clip is kept only if seeing beat the night's best so far. That holds samples to roughly 100 to 300 MB a night (inferred). The 183.3 test set then draws from samples instead of needing whole SERs.

## 5. Importer, and the 11-07 and 11-21 nights

`tools/telemetry_import.py` (Python standard library `sqlite3`, `--self-test` in CI) walks a data root and imports: logs and `logs/history/`, every `_quality.txt` and `_observation.txt` (even when the SER is gone), `pointing_log.csv`, `pointing_model*.csv`, `focus_history.jsonl`, self-test `results.json`, REPORT folders, and the repo's `sky_sessions.json` and `sky_confirmations.jsonl`. It reuses the parsing rules already proven in `SessionStats` and `af_log_to_history.py`, and skips any file whose hash is already in `import_source`.

The 11-07 and 11-21 SERs are gone, but their logs may still be in `logs/history/` (30 newest kept) and their sidecars may still be beside where the SERs were. **Until the importer runs, please delete only `.ser`/`.avi` files and keep the small `.txt` sidecars**, and avoid more than a few launches, because each launch can roll the oldest log off. Phase 196.0 also raises `kHistoryKeep` from 30 to 120 so the database is not racing the log rotation.

## 6. Self-test (phase 195, PR 282)

The self-test writes its results into `selftest` and its evidence samples through the same `sample` table, so a test's "collected" evidence is findable months later. The app-opened results PR stays exactly as PR 282 designs it; it gains nothing from the database except a `run_id` to point back to.

## 7. Stages

- **196.0 (3.3.155, bench):** `core/Telemetry.h` (schema, record, SQL, spool line, sink), `core/TelemetryStore.h` (queue, batch, spool and replay), `core/TelemetrySqlite.h` (sqlite3.dll at run time, network paths refused, online backup), `core/TelemetryRecords.h`; the app writes the session, each run (its observation record) with its drop ledger, the hourly seeing tally and the RUNS baseline; `TelemetryDir`; `kHistoryKeep` 30 to 120; `tools/telemetry_import.py` (`--self-test`, `--check` in CI); `tests/telemetry.cpp`.
- **196.1 (3.3.159, bench):** schema version 2 and migrations; per-frame sharpness from each run's `_quality.txt` (read on the writer thread); autofocus sweeps and followups; EAF moves from command to end; mount commands (polls only when slow or failed); lock stage changes and losses, and the lock's error once a second (`track_sample`); pointing events; temperatures once a minute. All dual write with the existing files.
- **196.2 (built 2026-12-15, bench only):** pixel samples. When a SER run ends (and when a run is finished at launch), the telemetry writer thread reads the closed SER and its `_quality.txt` and writes, under `<TelemetryDir>\samples\<UTC night>\<run>\`: a clip of 300 consecutive frames centred on the run's best one-second window (`<run>_clip300.ser`, the source's header and timestamps, cropped to a square about 1.6 times the planet's box, 64 to 512 px), the 5 best and 5 worst frames as 16-bit FITS, a stack thumbnail PNG of the clip (QuickStack, best 25%), and `<run>_samples.txt`. Each file gets a `sample` row with its sha256 (kinds `clip`, `best_frame`, `worst_frame`, `stack_thumb`). The keep rule, in `samples\<night>\keep.tsv`: the first clip of a target each night is kept; a later one only when its mean frame sharpness beats the best kept clip of that target that night at the same exposure and gain (a different exposure or gain counts as a first). Stills and thumbnail are always kept; nothing is ever deleted. The thumbnail has no `stack` row, so it never counts as a stack for 203.5's safe-to-delete guard. The emulator never writes samples. `core/PixelSamples.h`, `core/Sha256.h`, `core/PngWrite.h`; `tests/pixel_samples.cpp`. Not yet sky tested (clear-night item 110). 183.3's harness reads the clips: `--tool stack_harness --samples <TelemetryDir>\samples` runs every kept `_clipN.ser` against AutoStakkert, its target from the `_samples.txt` beside it, with a summary line of its own (gate G1 stays the fixed set's); `core/StackHarness.h` `FindSampleClips`, `tests/stack_harness.cpp`.
- **196.3:** `telemetry_mcp.py` and the first joined models: focus vs temperature plus altitude, GoTo miss vs time since ALIGN.
- **196.4:** move readers off the old files; retire a file only when nothing reads it.

## 8. Risks I would name

- **One drive, forever, is a single failure domain.** Years of tuning on one USB drive with no copy is the same loss as deleting SERs, just slower. Built: once a day, a minute after launch and in the background (so neither start nor exit waits on a large copy), the app uses SQLite's online backup to copy `telemetry.db` to `<DataRoot>\telemetry\backup\` on the D drive (keep the last 2). That is a fallback on a second drive; it costs as much space as the database itself (about 5 to 10 GB after a year, inferred), and 196.0 adds a bench test that restores from it.
- **Never on a network share.** SQLite in WAL mode over SMB can corrupt; the writer refuses a `\\server\` path and spools instead.
- **The site never leaves the PC.** The database stores a site hash, not coordinates, and REPORT never attaches the database.

## Decisions for you

1. Approve phase 196 as above, with the database on S and a backup copy to D. (Approved.)
2. The sample rule in section 4 (one clip per target per night, plus best-seeing replacements). (Approved.)
