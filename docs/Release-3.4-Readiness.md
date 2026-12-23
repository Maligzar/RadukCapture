# Release 3.4 readiness (2026-12-15, cut 2026-12-20)

**Bottom line.** Release 3.4's version was cut on 2026-12-20 (3.4.1), and the
release is taken as v3.4.15-alpha.1 after the work of 2026-12-20/21, at the
owner's word: he is the only user, and the release lets anyone interested
pull the current build. The code is written, every fault in phase 157's
table has a check on CI (#384), and the real camera has now recorded at full
sensor with no dropped frames, under the sky on 2026-12-17/18. One part of
the acceptance is still open: an unattended run under the sky (156). The
feature freeze and regression soak that the doc rule asks for were not run;
the owner put the soak off on 2026-12-14 and kept developing.

The milestone, its acceptance and its items are in
[ROADMAP-Next.md, *Release 3.4: reliability and validation*](ROADMAP-Next.md#release-34-reliability-and-validation).
This page says where each one stands and what is left, by where it can be done.

## Acceptance

| Criterion | Where it stands | What closes it |
|---|---|---|
| No unexplained drops in the qualification runs | **Holds.** Emulator: the 4-hour soak `soak_20261117_055136` passed with 0 unexplained frames in 51 recordings ([QUALIFICATION.md](QUALIFICATION.md)). Real camera: on 2026-12-17/18, 48 full-sensor 8-bit runs of 188 s, about 52,000 frames each, dropped 0 frames at about 289 MB/s ([results](Sky-Night-2026-12-17-results.md)) | 146.2's indoor THROUGHPUT TEST (`Ctrl+Shift+T`) adds the 16-bit and smaller-frame rows; the sky night already covers full-sensor 8-bit |
| The safety paths pass fault injection | **Holds on CI.** Every row of phase 157's table has a check (below) | Nothing, unless a new fault is added to the table |
| One unattended sky run completes | **Not run.** SKY RUN is in the app (156.2c), with the tracking and planet groups (156.2a, 156.2b), the bundle and the hand-off (156.3, 156.4) | One SKY RUN under a clear sky that parks itself and hands its bundle to Claude Code on StarMachine. Thursday 2026-12-17 at the earliest |

### Fault injection, row by row

| Fault (phase 157's table) | Safe outcome checked by | Since |
|---|---|---|
| Mount stops answering | `mount_link` sections 2 to 5: three missed position reads lose the link and lock moves until STOP | #354 (debt S5) |
| Garbled mount reply | `mount_link` sections 8 and 9: a reply that is not 8 hex digits, a comma, 8 hex digits and `#` is refused, counts as a miss, and never becomes the position | #384 (157.0f) |
| A slew that never finishes | `fault_injection` (`slew-stuck`), `SlewWatch` | 157.0b |
| Focuser stalls | `fault_injection` (`eaf-stall`), `focuser_safety` | 157.0, 161.0a |
| Camera unplugged mid-run | `fault_injection` (`camera-drop`) | 157.0 |
| Disk fills or slows | `capture_write_fail`, `fault_injection` (`disk-slow`) | 157.0d |
| Leoben drops off | `site_weather`: a stale Leoben reading is said and not used | 165.2 |

## The 3.4 items

| Item | Status | Left |
|---|---|---|
| 16b. Phase 165, weather without Leoben | 165.0, 165.1, 165.2 and 165.4 written | A run on the PC; five parity nights (clear-night item 64); Open-Meteo's hourly parser; 165.3, the planetary verdict |
| 17. Phase 146, throughput, with 155.1 and 155.2 | 146.0, 146.1, 146.4, 155.1 and 155.2 written; full-sensor 8-bit with 0 drops on the sky, 2026-12-17/18 | 146.2, the owner's indoor run, for the 16-bit and smaller-frame rows |
| 18. 149.0 and 149.0b | Done | |
| 19. 153.0, `AppCore` and the headless harness | Done | |
| 20. Phase 151, airplane mode | 151.0 and 151.4 written | 151.1, each cache's age on screen; `offline.scn` run on Windows and start-up timed with the network adapter disabled |
| 21. 155.3 to 155.5 | 155.4a and 155.4b written (the validation log) | 155.3, the plate scale from agreeing solves; 155.5, the replay camera with real clips in CI (needs clips cut from real recordings) |
| 22. 153.1 and 153.2 | Done | |
| 23. Phase 157, qualification | 157.0 to 157.0f, 157.1, 157.2 and 157.3 written; the 4-hour soak passed | The regression soak before the cut (put off by the owner, 2026-12-14) |
| 24. Phase 156, the unattended sky run | 156.1 to 156.4 written | **The run itself (acceptance)**; one real hand-off on StarMachine; 156.2d (the star field) and 156.2e (Jupiter and the Moon) |
| 24a. 161.0 to 161.2, focuser safety | Done | |
| 24b. 154.0a, the hardware-command token | Done | |
| 24c. 157.0d and 157.0e | Done | |
| 24d. Phase 166, the app first | Done (166.5 waits on 165.3) | |

Whether 156.2d and 156.2e must exist before the first sky run counts is a
reading of the acceptance, not something the roadmap says: the run can
complete with the tracking and planet groups alone (inferred).

## What is left, by where it can be done

**In the cloud, with CI and the emulator.** 151.1 (cache ages); 155.3 (plate
scale from agreeing solves); 156.2d and 156.2e (the remaining SKY RUN groups);
165.3 (the planetary verdict) and the hourly parser, which waits on a captured
reply. None of these is named by the acceptance; they finish the milestone's
list.

**On StarMachine, indoors.** 146.2, the THROUGHPUT TEST, for its 16-bit
and smaller-frame rows; 151's offline start-up with the adapter disabled; 165's first
run on the PC; one real 156.4 hand-off (`gh` and Claude Code signed in there);
clips cut from real recordings for 155.5; and the regression soak, when the
owner calls it.

**Under the sky.** One unattended SKY RUN (acceptance), and 165.2's parity
nights.

## How it was cut

One pull request raised `RADUK_VERSION_MINOR` to 4 in `src/Version.h` and set
`RADUK_PATCH_ZERO_COUNT` to what `python tools/app_version.py --zero-count`
printed on an up-to-date, unshallow checkout, so its merge builds as 3.4.1.
The release is tagged `v3.4.15-alpha.1`, on the merge that brought the
notes up to date with the work of 2026-12-20/21. The release notes are
[`releases/v3.4.15-alpha.1.md`](releases/v3.4.15-alpha.1.md),
in the shape of [`releases/v3.3.125-alpha.1.md`](releases/v3.3.125-alpha.1.md).
