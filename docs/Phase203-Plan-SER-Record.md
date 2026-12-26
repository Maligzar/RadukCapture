# Phase 203: the SER record, stages A.0 and A.1

Roadmap phase A ("RadukCapture roadmap: next phase", item 3 of the coding slate the owner approved on 2026-12-13 with "ok all 5"). Builds on phase 196's `telemetry.db`; no new database.

## Bottom line

A SER is 5 to 20 GB and gets deleted for space. Phase 196 already keeps each run's frame sharpness, drop ledger and observation record. What it does not keep is what the file itself held: its header, its frame timestamps, how its timing looked, and a hash that proves which file a record describes. Phase 203 adds that as one row per SER (`ser_record`), plus two small tables the later stages fill (`stack`, `run_tag`), and a **list** of SERs that would be safe to delete. **Nothing is ever deleted by the app or the tool.**

## Schema 7 (`core/Telemetry.h`, `tools/telemetry_import.py`)

| Table | Key | Holds |
|---|---|---|
| `ser_record` | `run_file` | path, machine, size, mtime, sha256; colour, size, depth, frame count (header and counted), whether it was an unclosed recording; observer, instrument, telescope, header time; trailer present, first and last frame time, median interval, fps, gaps (> 1.5x the median, the same rule as the drop ledger), longest gap; frame scores count, sharpness p10/p50/p90, the best one-second window and its mean; central meridians I/II/III; `complete`; when it was read and by whom (`app`, `import:ser:<machine>`, `import:file:<name>`) |
| `stack` | `id` (unique run, machine, path) | stacks made from a run: tool, frames used, path, sha256 (stage A.2 fills it) |
| `run_tag` | `run_file, tag` | tags such as `no_stack` and `golden`, who set them and when |

`ser_record` is its own table, not new `run` columns as the roadmap first sketched: the app writes `run` with `INSERT OR REPLACE`, which would wipe any column it does not set. A version 6 database (StarMachine today) gains the three tables the first time 3.3.x with schema 7 opens it, rows kept; the importer does the same, and `--check` holds the two in step.

## A.0: the backfill reader (`tools/ser_record.py`)

Reads only the 178-byte header and the timestamp trailer of each SER, never the pixels, so a 20 GB file costs a seek and a 50 KB read (plus the sha256 read, which `--no-hash` skips). An unclosed recording (frame count 0 in the header) is counted from its size and marked not complete. Frame scores come from the `frame` table the 196.1 importer filled from `_quality.txt`; central meridians from the observation record.

- `python tools\ser_record.py --db <TelemetryDir>\telemetry.db --scan D:\RadukCapture\captures` on StarMachine: records every SER whose run is in the database. A second scan rereads only files whose size or time changed.
- On Elminster, which never writes the database: `python tools\ser_record.py --scan E:\captures --export ser_records.jsonl`, then on StarMachine `--db ... --load ser_records.jsonl`. Records for runs the database does not know are skipped and counted.
- `telemetry_import.py` runs the same scan at its end, over its `--captures` folders (`--no-ser-hash` to skip hashing).

## A.1: the end-of-run summary and the safe-to-delete list

`core/SerRecord.h` builds the same row in the app: `SerFileFor(observation, serPath, qualityPath, machine)` posts one `ser_file` pseudo-record, and the writer thread (`TelemetryStore::SqlFor`) reads the header and trailer and the `_quality.txt` and writes the row, off the capture and UI threads, through the spool like `frame_file`. The app does not hash (it would reread 20 GB right after a run); the tool adds the hash later and keeps the rest of the app's row.

**Hooked into the end of a run (2026-12-14)**, after roadmap item 1 (the writer and shutdown fixes) reached master: `CaptureManager::WriteObservationRecord` posts it beside `FrameFile(...)` for a `.ser` run, and a run rebuilt at launch from its journal posts it from `main.cpp` ([RECOVER]). A FITS run posts none.

`python tools\ser_record.py --db ... --safe-to-delete [--why]` lists, for this machine only, SERs whose record is complete, hashed and unchanged since it was read, with every frame scored, a best-frames clip kept (203.4), a stack linked or the run tagged `no_stack`, and no other tag (such as `golden`). The list counts what is held only for want of a clip. `--tag RUN no_stack`, `--untag RUN TAG` set tags.

## 203.3: golden SERs, the archive, and SERs the database never saw (the owner, 2026-12-13)

His words: "a Golden SER to keep is one that has a flash, moon transits with GRS on Excellent viewing, a transition caught such as a satellight, airplane, NEO etc." The golden archive is on S: for now.

- `--scan E:\ --all` records SERs whose run is not in the database (the portable E: drive holds nights that were never imported). Run `telemetry_import.py --captures E:\` first where the sidecars are there, so the runs and frame scores come in with them.
- Every scan links stacks it finds beside a SER: AutoStakkert's `AS_Pnn` folders, the app's `<name>_AS` folder, QUICK STACK's `<name>_stack.png`, the tier mover's `_stack.fits`. Only images named after that SER count.
- `--find-golden` reads each recorded SER's pixels once (`tools/ser_events.py`: an 8x8 grid of block means from every second row and column, each block against its own running median and its own spread), and marks a **golden candidate** for a flash (most of the frame jumps for up to three frames), a crossing (a few blocks change and the change moves) or another short transient, and for a Jupiter run whose `jupiter_disc` names the Red Spot and a moon transit with sharpness in that target's top 10% (or seeing not known). A change that lasts over 3 s is weather or a slew and is left out. Each SER is read once; it is then tagged `scanned`.
- Phase 204.3 (2026-12-26): the app itself tags a run `golden_candidate` when an aircraft crossed the field while it recorded (from the flight feed, not the pixels), and `aircraft` whenever one came within 2 deg; `aircraft` alone does not hold the SER (it is in `RELEASING_TAGS`).
- A candidate holds its SER back until the owner marks it `--golden RUN` or `--not-golden RUN`. These are candidates, not verdicts: a false one only keeps a file.
- `--archive S:\GoldenArchive` copies each golden SER, its sidecars and its `<name>_AS` folder to `S:\GoldenArchive\<night>\`, reads the copy back and compares its sha256 with the record, and only then tags it `archived`. It copies; it never moves or deletes.
- The list adds: not checked for golden moments yet; a golden candidate waiting for his word; golden and not yet archived (an archived golden SER's E: copy may then go).

## 203.4: the best-frames clip (the owner's choice, 2026-12-13)

Asked which pixels should stay when a SER is deleted, he chose a best-frames clip. `--keep-clips S:\SerClips` writes, for each SER recorded on this machine with every frame scored, `S:\SerClips\<night>\<name>_best200.ser`: the 200 sharpest frames by the frame table's scores, in time order, with their own timestamps in the trailer, each cropped to a square round the planet in that frame (1.6 times the planet's width, at least 64 pixels, on even pixels so the Bayer pattern is kept). It can be stacked like any SER. The clip's sha256 goes in the `sample` table (kind `best_clip`), and the safe-to-delete list holds a SER back until its clip exists on disk. It reads the SER one frame at a time and never changes it. A 640x480 clip takes under a second; a 200-frame clip of a 300-pixel Jupiter is about 45 MB at 8 bits.

## 203.5: the delete guard and the delete, in the app (2026-12-14)

`core/SerDeleteGuard.h` is the app's copy of `safe_to_delete`: the same holds, in the same order and the same words (`tests/telemetry.cpp` 22 runs the tool's cases), read through a read-only connection (`TelemetrySqlite.h` `SqliteReader`) beside the writer. `DeleteCleared` deletes one SER only if, read again from the database and the disk at that moment, it is still cleared; sends it to the Recycle Bin; refuses a drive with no Recycle Bin (a USB stick, a share, or one Windows will not name) unless the owner confirmed a permanent delete of that file; checks the file is gone; and only then posts a `ser_deleted` record, which the store writes as `run.raw_deleted = 1` and a `deleted` tag saying how and when. The `ser_record` row stays. `core/SerDelete.h` is the Windows half (`SHQueryRecycleBinW`, `SHFileOperationW` with `FOF_ALLOWUNDO` and `FOF_WANTNUKEWARNING`, so a file too big for the bin makes Windows ask rather than destroy it).

The machine name now matches in any case in both the tool and the app: the app writes `COMPUTERNAME`, which Windows keeps upper-case, and the tool `platform.node()`, which keeps the name as typed, so before this a record the app wrote was invisible to the tool's list.

## 203.6: the delete screen (2026-12-14)

TOOLS > **DELETE SERS...** opens a window (`app/SerDeleteView.h`, painted by `gui/LinesWindow.h`). REFRESH lists, for this PC, the cleared SERs by drive with where a delete goes, and the held ones counted by reason in the tool's words. DELETE... shows a confirmation naming every SER it will delete, a snapshot taken at that press; only YES, DELETE deletes, to the Recycle Bin, one at a time through `DeleteCleared`. SERs on a drive with no Recycle Bin are never in that delete: they have their own button and a confirmation that says they go for good. A SER held between the list and the delete is kept, and the result says which and why. The work runs on its own thread; the window reads the view at the readout rate. The emulator never deletes. `tests/ser_delete_view.cpp` runs every step on fakes (and clean under ThreadSanitizer on the bench).

Not done on purpose: picking single SERs in the list (the list is every cleared SER; hold one back by tagging it, `--tag RUN keep`), and emptying the Recycle Bin (that stays yours). (lists only what the guard clears, deletes only on his confirmation, to the Recycle Bin, and refuses a drive with no Recycle Bin unless he confirms a permanent delete).

## 203.7: the golden candidate bar (2026-12-19)

The first real night (2026-12-17, 63 SERs on E:, 58 checked) flagged 53 as golden candidates. Nearly every flag was seeing: one or two blocks at 8 to 12 times their noise, and at most about 17 times across 5 blocks. Over about 50,000 frames of 64 blocks each, a tail that far out is ordinary. The three the owner kept for a look were 27, 44 to 59, and 69 times. So `ser_events.CANDIDATE_Z` (20) is the bar: a SER becomes a candidate only for a flash or an event at that strength or more (`worth_keeping`). Z (8) still finds events, `ser_events.py <file>` still lists them all, and the SER's `scanned` tag counts the ones below the bar. SERs already checked are not read again and keep their marks.

The same night, 11 of the app's own records pointed at E:\Captures_E\Jupiter after the owner had moved those SERs into the 640 and 3840 folders. A scan found the files but kept the app's record, old path and all, so the clips step, the golden check and the delete list passed over 124.6 GB without a word. Now a scan that finds an app-recorded SER at a new path, with nothing left at the old one, moves the record to it and keeps the app's data (`upsert`, "moved: path updated"), and `--keep-clips` counts any SER not at its recorded path.

## Left out, on purpose

- Detail in arcseconds and jet-stream speed: no source in the observation record yet.
- Per-frame scores for SERs with no `_quality.txt`: would need the app's sharpness metric over the pixels.
- Stack links: stage A.2.

## Tests

`tests/telemetry.cpp` sections 19 to 21 (the arithmetic matches the Python; a closed, an unclosed, a missing and a non-SER file; the spool; with real SQLite, version 6 to 7 and a SER's row through the store). `tools/ser_record.py --self-test` (header, trailer, gaps, best second, scan, export and load, upsert over the app's row, the list, tags, migration 6 to 7), run in CI with the other Python self-tests.
