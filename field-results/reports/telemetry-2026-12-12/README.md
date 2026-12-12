# Telemetry bundle: night of 2026-12-11/12 (Saturn, Jupiter GRS transit, Venus, Mars)

Collected read-only on StarMachine at about 05:37 MST (12:37 UTC) on 2026-12-12, while RadukCapture was
still running. No app settings were changed, the mount was not moved, and no .ser was opened.
All times are MST (Arizona, UTC-7) unless they are marked UTC.

Start with `summary.md` for the Jupiter tracking failure at about 69 deg altitude (04:56 MST) and what
followed. The REPORT button filed the same night as `report/20261212_050221`.

## Contents
| Path | What |
|---|---|
| `summary.md` | The tracking failure and the night's facts, with log quotes |
| `failure_window_0440-0535_MST.txt.gz` | Every log line 04:40-05:35 MST, unfiltered |
| `applogs/tonight/` | raduk_log.txt as of 05:37 (`raduk_log_20261212-live-snapshot.txt.gz`), the Dec 11 evening log (`raduk_log_20261211-223608.txt.gz`), session logs, focus_history.jsonl |
| `applogs/night-2026-12-05/` | The full Dec 5/6 night (17:11 Dec 5 to 05:52 Dec 6): every raduk_log history file and session log, for the lost-alignment item |
| `telemetry/*.csv` | telemetry.db rows since 2026-12-11 19:00 UTC (opened `mode=ro`): `track_sample` (gzipped), `lock_event`, `pointing`, `mount_move`, `eaf_move`, `run`, `drop_ledger`, `frame_summary_per_run`, `session`, `temperature`, `usb_device`, `usb_event`, `focus_*`, `runs_baseline`, `seeing` (`selftest` and `report` are empty). Each has a `utc` column. |
| `observations/` | Every `_observation.txt` and `autorun_*.txt` written tonight: E:\Captures_E\Jupiter (34), E:\Captures_E\Saturn (18), S:\Captures\Jup (26), S:\Captures\venus (4) |
| `screenshots_20261212_052859/` | 8 of the 9 screenshots from REPORT 20261212_052859, for the left-panel fix |
| `MANIFEST.txt` | Source path of every file, and telemetry row counts (written before the trim below; `.gz` names and `applogs/` are the only renames) |

Big logs and `track_sample.csv` are gzipped; the small session logs are plain text.
The folder is `applogs/`, not `logs/`, because the repo's .gitignore ignores `logs/`.

## Left out, kept on StarMachine
In `D:\RadukCapture\reports\telemetry-2026-12-12_left-out\`:
- `telemetry/frame_failure_window_runs.csv` (29.0 MB): every per-frame row (centroid, lock error, sharpness) for the 11 runs between 11:40 and 12:20 UTC. Per-run summaries are kept in `telemetry/frame_summary_per_run.csv`.
- `telemetry/mount_cmd.csv` (20.3 MB): all 204,975 mount commands and replies tonight. The command stream in the failure window is in `failure_window_0440-0535_MST.txt.gz` (`[MOUNT-IO]` and `[NexStarMount]` lines).
- Validation JSONs (2.9 MB): `validation_20261211_000538.json`, `validation_20261211_174727.json`, and seven `validation_20261205_*.json` from the Dec 5/6 night.
- No `sequence.txt` was collected for this bundle; the REPORT bundles carry their own.

Not collected at all: .ser recordings, `_quality.txt` sidecars (about 0.7 MB each), ALPO submission files, and the
log after 05:37 MST (the app was closed after collection).

## Redaction
The repository is public. As with `rig_redacted.ini` in REPORT bundles, site coordinates were removed:
`site_lat_deg` / `site_lon_deg` in observation files and the `Site: ...N ...W` log lines (206 redactions).
`screen_Sky_Map_0.png` was left out because it shows the site's latitude, longitude and elevation.
The other 8 screenshots were checked by eye.
