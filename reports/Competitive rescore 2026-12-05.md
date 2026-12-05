# RadukCapture vs. the planetary field: rescore, 5 December 2026

Scored on the October 18 weighting from `reports/Astronomy capture software comparison.md`, against RadukCapture at `master` dcc2693 (3.3.128). Evidence labels: **sourced** (cited), **tested** (I checked it in the repo or on a live page today), **inferred** (my judgment). Unlabeled means settled.

## Bottom line

RadukCapture moves from **5.15 to 5.88** and stays **fourth of four**, but the gap to ASICap shrinks from 0.90 to 0.17. Most of the gain is in output fidelity, planetary depth and engineering posture. Throughput moves half a point on three real nights under the sky with no frame lost. Hardware barely moves, because nothing beyond the one rig has run, and the scoring rule does not let emulator-only or untested work count.

The finding that matters most: **one indoor run of about 30 minutes (Phase 146.2) is worth more than everything merged since October.** Moving throughput from 6.5 to 8 adds +0.375 and puts RadukCapture ahead of ASICap. It needs no sky. The wiki addendum says it "needs a clear night"; the Phase 146 plan says it does not. The plan is right (tested: `docs/Phase146-Plan-Real-Camera-Throughput.md:32`), and the wiki line is corrected in the same change as this report.

The second finding is strategic. **On this weighting, "best in class" is out of reach by policy, not by engineering.** With the license kept at PolyForm Noncommercial (decided 2026-11-01), the release marked "not open to testers," no binaries, and code contributions refused, distribution is capped near 3. Even with near-perfect scores elsewhere (throughput 9, output 9, depth 9, hardware 3, distribution 3, language 8) the ceiling is **7.10**, below FireCapture (7.35) and SharpCap (8.25). Either the distribution policy changes, or the project should say plainly that it is optimizing for a different goal (best instrument for one rig) and adopt a weighting that measures that. Both are legitimate. Mixing them is not. Confidence: high on the arithmetic, medium on whether the weighting fits the owner's actual goal.

## Scores

Weights unchanged: throughput 25, output 20, planetary depth 15, hardware 15, distribution 15, language/runtime 10. Half points are new this round, used only where a whole point would overstate the evidence.

| Rank | Product | Thru (25) | Output (20) | Depth (15) | HW (15) | Dist (15) | Lang (10) | **Dec 5** | Oct 18 | Change |
|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| 1 | SharpCap | 8 | 8 | 9 | 9 | 9 | 6 | **8.25** | 8.25 | 0 |
| 2 | FireCapture | 7 | 8 | 9 | 8 | **5** | 7 | **7.35** | 7.50 | -0.15 |
| 3 | ASICap | 9 | 6 | 4 | 3 | 7 | 5 | **6.05** | 6.05 | 0 |
| 4 | RadukCapture | **6.5** | **8.5** | **8** | **2** | **2** | **7.5** | **5.88** | 5.15 | +0.73 |

N.I.N.A. and SGPro stay excluded from the planetary ranking for the October reasons (no SER/AVI writer; vendor says SGPro is not for planetary cameras). Current versions are noted below for completeness.

## What changed for the competitors

The October report worked through a network block on most vendor sites. Today **sharpcap.co.uk, firecapture.de, zwoastro.com and nighttime-imaging.eu all loaded directly**; only the SharpCap forums and ZWO's release log did not.

**SharpCap (unchanged, 8.25).** Stable is still 4.1; the 4.2 beta is now **build 4.2.15420.0, dated 2 December 2026**, and Pro is still **£14 a year** on the live page (tested, [4.2 beta page](https://www.sharpcap.co.uk/sharpcap/sharpcap-downloads/sharpcap-4-2-beta)). That resolves October's open price question. A 4.2 beta running more than three years with active builds reads as a rolling-release model, not stagnation, so distribution holds at 9 (inferred).
*Correction to October:* the earlier report missed that **SharpCap 4.1 added Planetary Live Stacking**, live stacking and wavelet sharpening during capture, announced around early 2024 (sourced, [Astronomy Technology Today](https://astronomytechnologytoday.com/?p=46716)). Its depth score of 9 already covered it, so the score holds. RadukCapture has a **weaker equivalent**: Phase 74's quick-look stacker (`src/core/QuickLookStacker.h`, the preview's STACK 3/5/10 BEST modes) keeps the best of recent preview frames and aligns them on the centroid, but it is display-only, 8-bit, cannot be saved, has no sharpening, and has not been checked on the sky (tested: repo). It changes no score: depth was already set at 8 on breadth with thin evidence, and an unsaved, sky-unchecked display mode does not move that. A SharpCap forum thread titled "Coming soon... Satellite forecasting" exists ([forum t=9513](https://forums.sharpcap.co.uk/viewtopic.php?t=9513)), but I could not open it, so nothing is claimed about it.

**FireCapture (down 0.15, to 7.35).** The vendor page now settles October's three-way date dispute: **v2.7.15, March 2025**, and no release since (tested, [firecapture.de](https://www.firecapture.de/)). That is 21 months without a release, and the 2.7 line dates to 2020 (beta) and 2022 (final). Platforms are confirmed as Windows, macOS, Linux .deb/PPA/RPM, and Raspberry Pi aarch64. Distribution drops one point, 6 to 5, on confirmed inactivity (inferred judgment; this is the one competitor score I changed).

**ASICap (unchanged, 6.05).** ASIStudio is at **V1.23, 12 November 2026**, on Windows x64/x86, macOS and Linux (tested, [zwoastro.com](https://www.zwoastro.com/software/asistudio/)), up from V1.19 in March, so ZWO is shipping roughly every two months. The changelog page would not render, so I cannot say whether any of those releases touched ASICap. Scores hold.

**N.I.N.A. (note only).** Stable 3.2 (build 3.2.0.9001), 3.2 HF1 RC2 in beta, 3.3 nightly #70 at 3.3.0.1070, barely moved from 1068 in October (tested, [download page](https://nighttime-imaging.eu/download/)).

**SGPro (note only).** Not re-verified. The vendor forum's announcements category shows nothing after 2019, which is a forum-structure quirk, not evidence. October's 4.5.0.1652 (3 Aug 2026) stands as recalled.

**One to watch: PHD2 planetary fork.** [Eyeke2/phd2.planetary](https://github.com/Eyeke2/phd2.planetary/releases) (v2.6.13-planet.dev7.rc4) does planet and solar disc guiding, writes SER video logs, and reports sharpness metrics. It is not merged into mainline PHD2 (sourced). It overlaps RadukCapture's closed-loop planet lock more directly than any capture app does, and it is free with any camera. It belongs in the next full comparison.

## RadukCapture, criterion by criterion

### Throughput: 6 → 6.5 (second pass, on the sky evidence)
The first version of this review counted one night. The owner has had **three nights under the sky** with the app, and the project's own records only knew about two: `docs/sky_sessions.json` and the README list 2026-11-07 and 2026-11-24, and **leave out 2026-11-21 completely** (tested). Reading the logs as the phase plans quote them:

| Night (local) | Target | What the record shows | Source |
|---|---|---|---|
| 2026-11-07 | Saturn, then Uranus | **20,374 frames, 0 dropped, 0 timestamp gaps** in three Uranus runs at 51.1 and 37.0 fps (640x480 16-bit), re-audited from the SER trailers | `docs/QUALIFICATION.md` §2.1 |
| 2026-11-21 | Saturn (hazy) | **0 drops in 63,891 recorded frames**, at 25 ms and gain 230 | `docs/Phase172-Plan-Gamepad-And-Night-Findings.md:7`, `docs/Phase170-Plan-AE-Rebalance.md:3` |
| 2026-11-23/24 | Saturn | The app froze on STOP with RAM nearly full | Help 3.3.80, `docs/PHASE-STATUS.md` row 157 |

That comes to **about 84,000 frames recorded on real hardware across two nights with none lost**, which is more than one lucky run. It earns half a point. It does not earn more, for two reasons. **Every run was exposure-limited**, at roughly 22 to 40 fps and a tenth of the camera's USB rate, so behaviour at the ceiling, which is what this criterion weights, is still unmeasured. And the third night's **freeze on STOP with RAM nearly full** is the one real-world look at the app under memory pressure, and it failed. It is fixed in 3.3.80, but the fix has not been tested on hardware. The 63,891 figure is quoted from a plan document, not re-audited from the SER files the way `QUALIFICATION.md` audited 11-07, so it is labeled sourced, not tested. Adding it to `QUALIFICATION.md` with `ser_drop_audit` would make it tested.

### Output fidelity: 8 → 8.5
- **Exposure-midpoint SER timestamps (P5.1)** are in and gated by `tests/ser_timestamp_midpoint.cpp`, now built through MSVC in CI. October named this the one differentiator within reach: RadukCapture is the only product here known to stamp midpoints.
- **FITS writer** shipped (Phase 106), with frame times in a `FRAMES` table, and `fits2ser` builds SER from it.
- **Independent readback in CI**: `tests/run-file-checks.ps1` writes SER and FITS through the app's own writers and reads them back with a SER reader written from the spec and with astropy, including a crashed SER. Format correctness is legitimately a bench property, so this counts.

Why not 9: still no AVI or TIFF (Phases 147 and 148 are planned), and FireCapture writes four formats.
**Caveat on the midpoint claim (inferred):** the stamp is arrival time minus half the exposure. That assumes arrival equals end of exposure. USB transfer and SDK buffering add a latency that is roughly constant but has not been measured, so the "midpoint" carries an unknown offset. For WinJUPOS derotation that offset is irrelevant. For occultation or mutual-event timing (Phase 141), it is the whole question. The claim should stay "midpoint by construction" until a GPS-timed LED, or a known event, measures the offset.

### Planetary depth: 7 → 8
The feature surface has grown well past FireCapture's on paper: sensor analysis and smart histogram, ROI following, surface lock, derotation limit, seeing-aware runs, Autorun, Jupiter event planning (Red Spot, moon transits, prime-spell deferral), Galilean mutual events, DeTeCt impact-flash handoff, RGB ALIGN on computed dispersion, PLANET LOCK fed by sky-model rates through the meridian, and focus stated with an error bar.
The evidence is thin but real. The feature table shows **0 sky-confirmed, 1 rig-tested, 41 emulator-tested, 35 written-only** (tested, `wiki/Feature-Status.md`). That "0" is a bookkeeping rule: a feature counts as confirmed only when the owner marks it in REPORT's checklist, and no REPORT has been filed (`docs/sky_confirmations.jsonl` is empty). The logs say more. Across the three nights:

- **Worked under the sky:** PLANET LOCK rate guiding (1 to 2" on Saturn on 11-07; **1.5" mean on a hazy 11-21**), the area-flux target finder, the NexStar command sender and tracking kept across stops, SER and FITS recording with frame times, and the app's own hand jog suspending and restoring the lock.
- **Ran and failed, now fixed but unproven:** PLANET LOCK lost Saturn at its meridian transit (11-24; fixed in 175); the lock overshot and gave up after a long centring, and took about 40 s to return after ALIGN (11-21; Phase 172 items 11 and 12); autofocus reported SUCCESS about 11,000 steps from focus (11-23; fixed in 3.3.91) and ended 2,909 steps from where the owner settled (11-21); the seeing score read blur as steadiness (11-21); an absolute focuser move sent mid-move was silently dropped (11-21); a centroid locked onto a hot pixel, and closing a FITS recording crashed (11-07).

So the headline planetary feature, the closed-loop lock, works on the sky, and the second, autofocus, has failed on the sky every time it has been recorded. Breadth earns one point, and the sky record supports keeping it rather than adding to it. The field-proven competitors keep the 9 that RadukCapture has not earned (inferred judgment).

#### The owner's review of the three nights (2026-12-05)
The owner went through a checklist of 20 features that plausibly ran on the three nights and accepted these statuses. This is the owner's word, not a REPORT bundle, so `docs/sky_confirmations.jsonl` still needs it filed.

| Status | Features |
|---|---|
| **Confirmed under the sky** | SER recording; FITS recording with frame times; NexStar control, GoTo and tracking kept across stops; area-flux target finder; PLANET LOCK guiding; the app's jog during a lock |
| **Partly** | Auto-exposure (ran, but held 25 ms at gain 230 where shorter would have given more frames) |
| **Failed under the sky** (fixes written, unproven) | STOP during a recording; PLANET LOCK through the meridian; the lock after ALIGN or a long centring; autofocus; manual focus; the seeing score; the CENTROID acquisition view |
| **Unconfirmed** (no evidence either way; scored neither for nor against) | AutoStakkert handoff at night; click to recentre, ROI following, surface lock; plate solve and the plate scale check; RUNS/Autorun; night plan, sky map, Jupiter and mutual-event planning; Dash |

**Effect on the scores: none beyond the second pass.** The confirmed set is exactly what throughput 6.5, output 8.5 and depth 8 already credit. The failures are why depth stays at 8. Six features confirmed under the sky against seven failed is an honest picture for an alpha. It also says where the next clear night is best spent: autofocus and the meridian lock, not new features.

### Hardware breadth: 1 → 2
`ICamera` and `IFocuser` now exist, the callers have been migrated, a CI step keeps ZWO names inside the backend, the ASI678MC literals are gone (149.0), and a generic ASCOM mount is reachable by ProgId. That is real architecture.
What has actually run is still **one camera, one focuser, one mount** (`QUALIFICATION.md` H1). There is **no QHY or Player One backend in the tree** (tested: no source files, and Phases 159/160 are still planned in `PHASE-STATUS.md`). The one point covers two things: October's own admitted error (the ASCOM mount path already existed, so the 1 was partly a baseline mistake), and the whole ZWO camera line becoming reachable through the same SDK. Both are untested. Strictly applied, the rule would hold this at 1. I chose 2 because part of the original 1 was an error, not because of new evidence (inferred).

### Distribution, continuity, support: 1 → 2
Gained: **CI on `windows-latest` with MSVC proving a fresh clone builds and passes about 200 test files** (October counted 13 tests over 5 translation units). The `D:/` paths and the CMake 4.2 floor are gone. Version bumps are enforced. A tagged pre-release exists, **v3.3.125-alpha.1**.
Holding it down: the license stays PolyForm Noncommercial by decision. No installer. **The release has 0 binary assets.** It says "Not open to testers" and "code contributions are not accepted." The bus factor is 1, and the repo has 2 stars and 0 forks.
Small defect worth fixing (tested): **the GitHub release body is a pasted HTML fragment** with inline GitHub dark-mode styles, not Markdown, so it renders as a wall of `<div style=…>` for anyone who reads it on GitHub. It should be replaced with the contents of `docs/releases/v3.3.125-alpha.1.md`.

### Language and runtime: 7 → 7.5
The WebSocket parser is now fuzzed (`ws_fuzz.cpp`) and token-gated, which closes the one concrete memory-safety exposure October named. A stricter toolchain (mingw) found real header bugs. Still Windows-only by construction, which is a deliberate trade, so no further move.

## What would move the score, ranked by points per hour

1. **Run 146.2 indoors** (about 30 min, owner): throughput 6.5 → 8 is **+0.375** and passes ASICap. If the camera holds full-sensor RAW8 at the USB ceiling with zero drops, 9 is defensible (+0.625).
2. **Run a second ZWO camera, or any ASCOM mount other than the 8SE, and add a `QUALIFICATION.md` row**: hardware 2 → 3 or 4, **+0.15 to +0.30**. It needs a borrowed camera, not code.
3. **Attach a binary to the alpha release** (zip of `build/Release`, unsigned is fine for an alpha): distribution 2 → 3, **+0.15**. It costs nothing, and it is reversible.
4. **File REPORT confirmations for what already worked** (PLANET LOCK, the target finder, recording), and add 2026-11-21 to `docs/sky_sessions.json` and `QUALIFICATION.md`. No new night is needed for that. It does not move a score by itself, but it ends the "0 sky-confirmed" headline every reader sees first. A clean autofocus result on the next clear night is what moves depth toward 9 (+0.15).
5. **License**: not re-litigated here. The owner decided, and the ceiling arithmetic above is the cost of that decision.

Doing items 1 through 3 alone takes the score to about **6.55 to 6.95**: third place, clear of ASICap, still 0.4 to 0.8 behind FireCapture.

## New features worth adding (beyond score)

These are aimed at being better, not merely at parity. Each one builds on something the project already has.

- **Promote the quick-look stack to a real live stack.** SharpCap stacks and wavelet-sharpens live. Phase 74 already selects and aligns the best preview frames, so the gap is 16-bit accumulation, wavelet sharpening, and a SAVE that writes a FITS or TIFF with the frame list it used. It turns "is this seeing worth recording?" into something you can see and keep.
- **Measured timing offset ("TIMING CHECK").** A GPS-PPS-driven LED in the optical path, and a tool that reads the SER and reports the stamp's true offset and jitter. No consumer capture app publishes a measured offset (inferred: none found). It turns the midpoint differentiator into a quantified one, and it is what occultation and mutual-event observers actually need.
- **Throughput self-qualification.** Ship 146.2 as a button, like SharpCap's disk Speed Test but end to end: it drives the camera to its USB ceiling and writes a `QUALIFICATION.md` row automatically. Every future user then generates hardware evidence, which is exactly what the scoring rule rewards.
- **WinJUPOS-ready packaging.** Output already carries midpoint stamps and disc metadata. Emitting the WinJUPOS image-measurement header and a derotation-ready batch would close the loop from capture to measurement, a step every competitor leaves to the user.

## Since this was written (later on 2026-12-05)

Three of the features proposed above became phases the same day: **146.4 THROUGHPUT TEST**, **191 TIMING CHECK** (191.0 gated on the bench, 3.3.140) and **192 WinJUPOS-ready packaging** (192.0 gated on the bench, 3.3.141). Phase **183.1** turned the quick-look stack into a real one (16-bit, sub-pixel shifts, wavelets, SAVE; written in 3.3.148, untested), which closes the live-stack gap on paper but not yet in evidence. Other merges moved the feature table to **53 emulator-tested and 34 written-only**, from the 41 and 35 counted above. None of that changes a score: bench-gated work does not raise throughput or hardware under this review's rule, and none of it has run on the sky. The counts above are left as they were at 3.3.128, the build this review scored.

## What this review could not establish
- What ASIStudio V1.20 to V1.23 changed in ASICap (release log did not render).
- What SharpCap's 4.2 betas added since October (forum unreachable; home page undated).
- SGPro's current build.
- Whether 146.2's procedure has already been run off-repo. If it has, the throughput score should be redone from its numbers.
