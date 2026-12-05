# Phase 195 plan: the sky self-test (Tools > SKY SELF-TEST)

Written 2026-12-05 at the owner's request. **Approved 2026-12-05, with the CI exemption** (section 4).

**Built in 195.0 (3.3.133):** `core/SelfTest.h` (the catalog, the hour's schedule, the evidence), the controller's run shapes (`RunShape` in `app/SkyRunController.h`: priority order, a cap per test, NIGHT's passes, ONE without a park), results.json version 2, the window (TOOLS > SKY SELF-TEST, and `Shift+R`), the outbox files, and `tools/feature_table.py` and `tools/report_confirm.py` reading `docs/sky_confirmations.d/` and `docs/sky_sessions.d/`. Gated by `self_test` and `sky_run_controller` section 8. Two things settled while building it:
- **A test past its cap is not reached, not failed** (section 1 said failed). Running out of time says nothing about the feature, and a failure would have marked it failed on the sky.
**Built in 195.2, first part (3.3.133, the same PR; the owner wants the hour usable on the rig the next night):** the steps of STOP under load, PLANET LOCK after ALIGN with the CENTROID view, EAF GO TO, auto-exposure and the seeing score. Settled while building:
- **A test that settles two features says each apart** (`Entry::checks`, a `PhaseLink` may name a check): a CENTROID view failure no longer fails the lock's phase, and a test that ended before a check (a GoTo refused) says nothing of that check's feature.
- **The STOP test needs no slew** and writes a real recording of up to 45 s; the buffer reaches 60% only on a disk slower than the camera, so the fill reached is recorded either way.
- **AE is judged against its own band** (73-84% of full scale, `AutoExposureAssistant`), not the plan's 70%.
- **The seeing score is defined from sharpness** (`FrameAnalyzer.cpp`), so its test checks the wiring: present, in range, moving, not pinned, following sharpness. Whether it says anything of the sky is phase 188's.
- **The hour's caps sum to about 59 minutes for the six failed-on-the-sky tests**; tracking does not fit and is said not run. On the emulator the six took 21 minutes, so the caps are generous until the first night measures them.

- **The CI exemption lands with 195.3**, with the pull request it exists for, so it can be tested against a real app-opened PR rather than written blind.

## The short version

- **It is the phase 156 sky run, finished and widened, not a second system.** `core/SkyRun.h` already has the pre-flight, the horizon and slew limits, the supervisor (clouds hold, a stall parks, STOP parks, dawn parks), `results.json`, and the honest `collected` status. Only two of its five groups have steps today (tracking, planet). This phase turns its groups into **tests keyed to feature phases**, adds the tests tonight's checklist failed, adds a time budget, a soak mode, healing, and results that open a PR on their own.
- **Three ways to run it**, from one window in TOOLS: **One test** (pick from the list, runs now), **All, in an hour** (failed features first, cut to fit 60 minutes), and **All night** (loops until dawn or STOP, then parks).
- **Every finished run opens a pull request from the app itself** (the owner, 2026-12-05): the run's results, the confirmations it earned, and the night's row in `sky_sessions.json`. Offline, it is queued and opened later.
- **Self-healing means detect, recover once where it is safe, and always record it.** A test that only passed because the app recovered is recorded as **healed**, and the feature it exercised is still marked as failed. The app getting through a fault is not the same as the feature working.
- **Every slew goes through the GoTo Sun guard** (PR 281). This branch is built on 281's branch and merges after it.

## 1. The tests (v1)

Ordered as the hour runs them: tonight's failures first, then the unsure items, then a short regression pass on what is confirmed. Each test names the phases it settles, its budget (a hard cap; past it the test ends `failed: over budget`), and whether a machine can pass it or only collect the evidence for your eye.

| # | Test | Settles | Budget | Machine verdict |
|---|---|---|---|---|
| 1 | **STOP under load.** Record at full rate until the write buffer is at least 60% full, then press STOP through the button's own path. A UI heartbeat measures the main loop the whole time. | STOP freeze (135, 3.3.80) | 5 min | Pass: STOP returns in under 0.5 s, the main loop never stalls over 1 s, FLUSHING ends, the SER reads back whole |
| 2 | **Lock after ALIGN.** ALIGN's sync on the target, then PLANET LOCK. | Lock after ALIGN (172) | 8 min | Pass: locked within 300 s and held 120 s |
| 3 | **CENTROID view.** Inside test 2: the preview's scale and the focus metric before, during and after acquisition widens to the full sensor. | CENTROID view (3.3.85) | (in 2) | Pass: view scale held, focus metric within 10% |
| 4 | **Recentre and ROI.** A programmatic click 200 px off centre, then the box change (full, 1/3, 1/6 width) and the edge refusal. Already the tracking group. | 47, 107, items 48-50 | 5 min | Pass/fail |
| 5 | **EAF GO TO.** Five absolute moves inside the travel guard, alternating direction so backlash is crossed, each read back. | EAF GO TO dropped (161) | 4 min | Pass: every move arrives exactly, no command dropped |
| 6 | **Auto-exposure.** Start from three exposures (too short, about right, too long); AE must settle each time. | 170 | 5 min | Pass: highlight within 70% plus or minus 7% inside 30 s |
| 7 | **Autofocus.** Defocus by 700 steps, two sweeps. Already the planet group. | 145, 161, 167 | 12 min | Pass on completion; repeatability **collected** |
| 8 | **Seeing score.** Two minutes of the seeing monitor against frame sharpness. | 114, 138 | 4 min | Pass: a score every second and it tracks sharpness (rank correlation above 0.3); its scale **collected** |
| 9 | **Throughput, SER and FITS.** 60 s in each format, read back by the app's own scanner, drop ledger zero unexplained. Already the planet group, plus FITS. | 146, 106, SER | 4 min | Pass/fail |
| 10 | **RUNS.** One 2-minute run with a stop rule. | 182 | 4 min | Pass: it stops by its rule, file whole |
| 11 | **AutoStakkert handoff.** Hand test 9's SER to AS!3. | 77 | 3 min | Pass: AS!3 exits 0 and writes its stack |
| 12 | **Plate solve.** Only with ASTAP present and a star in `SkyStars`. | 110, 53 | 4 min | Pass: solved, scale within 2% |
| 13 | **Meridian lock.** Only when a target transits within the window: lock held from 10 min before to 10 min after. Soak mode always tries it. | Meridian lock (175) | 25 min | Pass: lock held, error under 20 px |

The hour: tests 1 to 11 sum to about 54 minutes plus slews. If the night is shorter, or a test is not possible (no planet, no solver, no transit), the scheduler fills the hour with the next in priority and records the rest as `not run: budget` or `not available`, with the reason. Night plan and Dash are not sky tests and stay out of v1. Dash's Playwright witness (`specs/skyrun.spec.js`) still mirrors the run.

**All night** loops the list, each cycle choosing the tests longest since a pass, tries the meridian test at every transit, and samples the app's own health every minute: private bytes, handles, threads, the write buffer, frame stamps. Steady growth fails the soak, as `run-soak.ps1` does on the emulator. It parks at dawn (`SkyDarkSunAltDeg`) and sends one PR for the night, not one per cycle.

## 2. Self-healing in v1

| Failure | Detected by | The recovery (once) | If that fails |
|---|---|---|---|
| Lost lock | lock state Failed, or the target over 40% of the box off centre for 10 s | RESET, widen to the full sensor, re-acquire | GoTo the target again (Sun-guarded) and lock; then the test fails and the next starts |
| Stalled EAF move | moving past its limit, or the position not changing for 5 s | halt, re-issue the same move | reconnect through FocuserTrust, mark the position in doubt, and **no further focuser moves tonight** |
| Disk too slow | pre-flight: a 2 s write test against the planned rate; during: the write buffer above 80% and rising | stop the recording cleanly before a frame is lost, let it drain, retry at half the length | skip the remaining recording tests, recording the measured MB/s |
| Freeze on STOP | a watchdog thread sees the main loop silent for over 2 s | none in v1: a hang dump and a `[HANG]` line naming what was running. Unfreezing safely is not possible in general | if silent over 30 s, the watchdog stops the mount (the emergency stop's path) so nothing slews unattended |
| Slew that never ends | SlewWatch (157.0b) | stop the mount, retry the GoTo once | the test fails; two in a night stops the run and parks |
| Clouds, a dead device, dawn | the supervisor, already | hold, park, park | unchanged |

**Not in v1, on purpose:** healing never changes a saved setting, never re-tunes a parameter, and never retries anything twice. A recovery that adjusted itself would hide the very failure this tool exists to find.

## 3. How the results flow

1. Each test writes `[SELFTEST]` lines to the session log, and the run writes `results.json` (format version 2: the phases each test settles, its budget and time used, and every healing event).
2. At the end, the app builds a **confirmations file in REPORT's own format**: a machine pass is `pass` (`complete` only when every criterion was machine-checked); a failure, or a test that needed healing, is `fail`; `collected` writes nothing but is pre-marked in REPORT's checklist as "evidence collected, your mark owed", so REPORT and the self-test become one checklist.
3. **The app opens a PR** (section 4) containing `field-results/<night>/selftest-<stamp>/` (results.json, the log excerpt, the confirmations), a new file `docs/sky_confirmations.d/<stamp>.jsonl`, and the night's row added to `docs/sky_sessions.json` (so a night like 11-21 is never missing again; 11-21 itself needs your date details to backfill).
4. `tools/feature_table.py` learns to read `docs/sky_confirmations.d/` as well as the single file, so two PRs never conflict over one appended file. When you merge, CI regenerates `wiki/Feature-Status.md` and the README table.
5. **An emulator run never opens a PR or writes a confirmation**, the same rule as `sky_checklist_update.py`. It writes results.json locally only.

## 4. The app opens the PR

- **Path:** the GitHub REST API over WinHTTP, through `NetPolicy` (rule 7). Create a branch `selftest/<night>-<stamp>` from master, commit the files with the Git Data API, open a **draft** PR whose body is the results table (each test, verdict, measures, healing events). The app never merges and has no code that can.
- **The token:** a fine-grained personal access token for **this one repository only**, with Contents read/write and Pull requests read/write, nothing else. Without the Workflows permission it cannot edit CI.
- **Storage:** Windows Credential Manager (`CredWrite`, a generic credential, protected by DPAPI under your Windows account). Entered once in a GitHub box in Rig setup, never in rig.ini, profiles, results, REPORT or Dash.
- **Never logged:** the HTTP layer never logs headers, and the log sink and the REPORT bundler both redact anything matching `ghp_`, `github_pat_` or `Authorization:`. A test on CI fails if a token-shaped string reaches either.
- **Offline:** the PR's contents are written to `<data root>/selftest-outbox/<stamp>/` first, always. The outbox is sent at the next start and then every 10 minutes while online (NetPolicy's backoff). Sending is idempotent by stamp: if the branch already exists, it is not opened twice. Nothing in the night waits on it, and `Offline=1` means it waits until you turn that off.

**Two things you need to decide or set, outside the code:**
- **CI exemption.** Your rule is that every PR bumps the version and adds a Help row, so an app-opened results PR would fail CI. Proposal: a PR that only touches `field-results/**`, `docs/sky_confirmations.d/**` and `docs/sky_sessions.json` is evidence, not code, and is exempt from both checks. I recommend this. The alternative is that the app bumps Version.h itself, which collides with every open code PR.
- **Branch protection on master** (require a PR). A Contents-write token can technically push to master; the app never does, but protection makes that impossible rather than merely avoided.

## 5. Where it lives and how it is built

- **UI:** TOOLS gets a fifth entry, SKY SELF-TEST, which opens the existing SKY RUN window, extended with the mode, the test list (last verdict and date beside each), START and STOP. Dash mirrors it.
- **Code:** `core/SelfTest.h` (pure: the catalog, the hour's scheduler, the healing decisions, the soak's growth test, the confirmations builder, the token redactor), steps in `app/SkyRunController.h`, `core/GitHubOutbox.h` (pure: the outbox and the request plan) with a thin WinHTTP sender, all tested headless on CI against the simulated rig.
- **Stages,** each its own PR: **195.0** catalog, scheduler, modes, results v2, confirmations, the Tools entry; **195.1** healing; **195.2** the new tests (1, 2-3, 5, 6, 8, 10, 11); **195.3** the PR from the app and the outbox; **195.4** the soak's health sampling and the meridian test. About 6 to 8 sessions. Phase 195 is the next number after the reserved 184 to 194.
- **Honest status:** all of it is at best emulator-tested until it runs under the sky. Its own feature row starts at "Written, untested", and the first real night is its test.

Confidence: high that building on 156 is right (it already holds the hard parts, and a parallel system would split the rules). Medium on the hour fitting in practice: slews and acquisition on the 8SE may cost more than the 1 to 2 minutes a test I have allowed, and the first night will tell.
