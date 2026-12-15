# Release 3.4 readiness (2026-12-15)

**Bottom line.** The code for release 3.4, reliability and validation, is
written, and as of #384 every fault in phase 157's table has a check on CI.
The release is not cut yet, because its acceptance needs two things the cloud
cannot produce: the real camera's throughput at full sensor, measured indoors
on StarMachine (146.2), and one unattended run under the sky (156). The doc
rule also asks for a feature freeze and a regression run before a MINOR, and
the owner put the soak off on 2026-12-14 ("do not freeze the master, put the
soak off for at least 24 hours and keep developing"). So `RADUK_VERSION_MINOR`
stays at 3 until those hold, or until the owner waives them.

The milestone, its acceptance and its items are in
[ROADMAP-Next.md, *Release 3.4: reliability and validation*](ROADMAP-Next.md#release-34-reliability-and-validation).
This page says where each one stands and what is left, by where it can be done.

## Acceptance

| Criterion | Where it stands | What closes it |
|---|---|---|
| No unexplained drops in the qualification runs | **Emulator: holds.** The 4-hour soak `soak_20261117_055136` passed with 0 unexplained frames in 51 recordings ([QUALIFICATION.md](QUALIFICATION.md)). **Real camera: not measured at full sensor.** | 146.2: the THROUGHPUT TEST (`Ctrl+Shift+T`, press twice) on StarMachine at full sensor. It writes its rows to `data\qualification_throughput.md`. No sky needed |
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
| 17. Phase 146, throughput, with 155.1 and 155.2 | 146.0, 146.1, 146.4, 155.1 and 155.2 written | **146.2, the owner's indoor run (acceptance)** |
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

**On StarMachine, indoors.** 146.2, the full-sensor THROUGHPUT TEST
(acceptance); 151's offline start-up with the adapter disabled; 165's first
run on the PC; one real 156.4 hand-off (`gh` and Claude Code signed in there);
clips cut from real recordings for 155.5; and the regression soak before the
cut, when the owner calls it.

**Under the sky.** One unattended SKY RUN (acceptance), and 165.2's parity
nights.

## Cutting it

When the acceptance holds (or the owner waives part of it), one pull request
raises `RADUK_VERSION_MINOR` to 4 in `src/Version.h` and sets
`RADUK_PATCH_ZERO_COUNT` to what `python tools/app_version.py --zero-count`
prints on an up-to-date, unshallow checkout. The first build after it merges
is 3.4.1. A tag and a GitHub pre-release are the owner's call; the cloud
cannot push tags. The release notes follow
[`releases/v3.3.125-alpha.1.md`](releases/v3.3.125-alpha.1.md): what has been
shown and where, what is written but unverified, and how to build it.
