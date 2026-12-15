# Phase 183 — Stacking: a goal, and a long one

**Status:** `PLANNED` 2026-12-05. No code yet.

**Why this exists.** The owner, 2026-12-04: stacking is a goal, "even if it
is a many years long effort and ultimately involves other people." Until
then this file's subject was a stated non-goal (ROADMAP-Next B2: "AutoStakkert
does it better and nothing here would beat it"). That sentence is retired.
AutoStakkert stays the default final stacker through [STACK] until this
phase's own measurements say RadukCapture's stack is as good on the owner's
recordings.

The fuller reasoning, with sources, is the planning document written the same
day: "RadukCapture planetary stacking plan" (Claude Docs). This file is the
repository's copy of the stages and gates.

## What already exists

The math is textbook; most of the primitives are already in the tree.

| Need | Already here | Gap |
|---|---|---|
| Frame quality | `QuickLookStacker::ScoreWindow` (gain- and offset-invariant gradient, noise floor removed); `FocusMetric` planet HFD | A score per alignment point |
| Global registration | Centroid in `QuickLookStacker`; zero-mean normalised correlation in `SurfaceLock.h` (109) | Sub-pixel; today's shift snaps to even pixels |
| Read and rank a recording | `SerReader.h`, `SerScan.h` (every frame scored in the background, drawn in PLAY) | Rank by the stacking score |
| 16-bit output | `FITSWriter`; TIFF in 148 | None for FITS |
| Calibration | `CalibrationFrames.h`, RUN DARKS (173) | Applied before stacking |
| Live stack | Phase 74: top ~15% of preview frames, aligned, averaged | 8-bit display buffer, whole pixels, no sharpening, cannot be saved, never checked on real seeing (UNVERIFIED item 6) |
| Sharpening | Nothing | All of it |
| Multi-point alignment | Nothing | All of it |

**Drizzle is not planned.** A 203 mm aperture resolves lambda/D = 0.56" at
550 nm; Nyquist wants 0.28" per pixel and the rig records at 0.203"/px, already
finer. There is nothing undersampled for drizzle to recover. Revisit only with
a focal reducer or a larger pixel.

## Stages

A session is one PR-sized stage with its tests and Help row. Counts are
estimates.

| Stage | What | Sessions | Release | Done when |
|---|---|---|---|---|
| 183.0 | Replay a real SER through `QuickLookStacker`: best-15% stack against the single best frame and AutoStakkert's output on the same file | 1 | 3.5 | Item 6's constants have a measured answer on the 158 MB Jupiter SER |
| 183.1 | (a, b written 3.3.148) The live stack, finished: float accumulator from the raw frame, sub-pixel shift, optional exponential weighting, a trous wavelets (4 to 6 layers) with sliders, SAVE as PNG and 16-bit FITS | 2 | 3.5 | The saved live stack scores above the best single frame in 183.0's replay |
| 183.2 | QUICK STACK in PLAY: every frame ranked globally, registered (centroid for a disc, `SurfaceLock` for Moon and Sun), best N% averaged, darks applied, 16-bit FITS and a sidecar of the frames used | 3 | 3.5 | The Jupiter SER stacked in under a minute |
| 183.3 | The harness: the same SER through QUICK STACK and AutoStakkert, scored on high-frequency power and an edge profile | 1 | 3.5 | Gate G1 decided on three real recordings (Jupiter, Saturn or Mars, Moon) |
| 183.4 | Multi-point alignment: a grid of alignment points with low-contrast rejection, per-point sub-pixel correlation and quality ranking, raised-cosine patch blend with brightness matching | 5 | after 3.5 | The harness within an agreed margin of AutoStakkert on the same three files |
| 183.5 | Deconvolution: Richardson-Lucy, Gaussian or measured PSF, damped at the limb | 2 | after 3.5 | Limb ringing below a threshold on the harness |
| 183.7 | Fast tier to slow tier, verified (below): a background mover from the capture drive to the archive drive, verify then free, paused while REC is armed; a warning when the capture folder is on the slow tier; tonight's free space as runs | 2 | 3.5, beside 183.2 | A night's recordings land on the slow tier, verified, with the fast tier freed and no frame dropped |
| 183.6 | Speed, and a second route: threads and SIMD; a `siril-cli mpp` runner beside the AutoStakkert one once Siril ships multi-point (documented for 1.5; 1.4.3 is the newest release found) | 2 | after 3.5 | A 4K-frame SER stacked in AutoStakkert's time or better |

**In the sky self-test (183.8, 3.3.148).** A "stack" test runs 183.0 and
183.1 unattended on a locked planet, so every clear night measures them with
no one at the scope (phase 195's 1 HOUR and NIGHT modes, and ONE).

183.0 to 183.3 and 183.7 is about 9 sessions; through 183.7 about 18. **The months are
in the tuning, not the code:** every round of 183.4 needs real recordings, and
the sky decides when those come.

**The fixed test set (183.3).** Three to five recordings chosen from the
owner's existing captures (`captures\` under the RadukCapture root on
StarMachine; the owner, 2026-12-05: the data is already there): Jupiter,
Saturn or Mars, and the Moon, across good and poor seeing. Each keeps its raw
SER, its AutoStakkert result and that night's seeing figure. The set is never
trimmed by a retention rule and never moved off the fast tier for good, and
every change to the stacker re-stacks all of it, so a better number means a
better stacker, not a better night. New nights add to it; nothing leaves it.

The first set, chosen 2026-12-05 from the owner's listing of `captures\`
(all from the night of 2026-11-23/24, local time):

| Target | File | Size | Why |
|---|---|---|---|
| Saturn | `2026-11-24-0345_0-Saturn_20261123_204423_Light_1280x960_16bit_0001.ser` | 19.2 GB | The larger ROI: a disc with rings, 16-bit |
| Saturn | `2026-11-24-0548_7-Saturn_20261123_224503_Light_640x480_16bit_0001.ser` | 40.6 GB | Two hours later in the same night: the seeing changed, the target did not |
| Jupiter | `2026-11-24-0946_6-Jupiter_20261124_024456_Light_640x480_16bit_0001.ser` | 24.9 GB | Belt detail across a large disc, where multi-point should matter most |
| Moon | `2026-11-24-0442_0-Moon__20261123_214001_Light_1280x960_8bit_0001.ser` | 30.4 GB | A full field: surface registration (`SurfaceLock`), not a centroid |
| Moon | `2026-11-24-0423_2-Moon__20261123_212259_Light_3840x2160_8bit_0001.ser` | 7.7 GB | Full sensor: the cost of stacking at 3840x2160 |

Gaps: one night only, and no Mars. The 2026-11-07 and 2026-11-21 recordings
were deleted for space (the owner, 2026-12-05), so the second night comes from
the next session's captures. That loss is the case for 183.7's rule: the test
set is protected before anything else is moved or freed.

**183.3 built 2026-12-14, bench only.** `--tool stack_harness
<captures folder>` runs the set above through QUICK STACK and AutoStakkert
(headless, where its output is missing) and scores each pair on
noise-corrected detail power (0.08 to 0.35 cycles/px) and the blur width of
clean steps (limb, ring edges, crater shadows). "Loses visibly" is proposed
as detail power under 0.80 of AutoStakkert's or edges more than 10% wider,
G1 as losing on most of at least three recordings; both are proposals until
the real run (clear-night item 109) and the owner's look at the side-by-side
pictures. How to run it: the Help, "QUICK STACK against AutoStakkert".

**The test set also reads pixel samples (196.2, 2026-12-15).** `--samples
<TelemetryDir>\samples` runs every clip the app kept (300 frames round each
run's best second, one per target per night) the same way, so the set keeps
growing with real frames after the SERs are deleted. Their results get a
line of their own; G1 stays the five fixed recordings'.

**Gate G1 now sets the order, not whether.** Stacking is a goal, so 183.4 is
built either way. G1 decides whether it comes straight after 183.3 (QUICK
STACK loses visibly to AutoStakkert) or after the planetary release's other
work (it does not).

## Hardware: fast tier to slow tier

Added 2026-12-05 from the owner: "the pipeline should be D to S", and that
this is the shape most PCs have, one fast internal NVMe and everything else
slower, often USB.

**Live stacking never touches a disk.** It runs on frames already in RAM. Its
cost is CPU, GPU and memory. Drive speed constrains the recording, QUICK STACK
reading a recording back, and the archive.

**Two tiers, never two letters.** Setup names a fast tier (the capture drive)
and a slow tier (the archive), confirmed by each volume's own
`WriteSpeedMeter` figure and kept per volume. No drive letter in code (149's
rule, P5.4). One drive only: no slow tier, the mover is off, and the
free-space forecast does the work.

The pipeline, hot to cold:

1. Camera to RAM: unchanged.
2. RAM to fast tier: the recording, the critical path. The write buffer can
   hold a whole run in 64 GB, so the drive has to average the run's rate, not
   every peak. Nothing else writes to it or reads it heavily while REC is armed.
3. RAM to the live stack: no disk. A float RGB accumulator is 15 MB at
   1280x960 and 100 MB at 3840x2160.
4. Fast tier to RAM: QUICK STACK between runs, streamed, never loaded whole,
   because the write buffer may still own most of the RAM. The stack is written
   beside the SER.
5. Fast tier to slow tier: 183.7's mover. Copy, verify (size, SER frame count
   and trailer, a hash), and only then free the fast tier. Paused while REC is
   armed. Capture never writes to the slow tier: 2026-11-22's run to S at about
   280 MB/s filled the 9.6 GB buffer and dropped frames.

**Why the mover is required (inferred).** A 2-minute run at 280 MB/s is about
34 GB; twenty runs about 670 GB, more than StarMachine's free space on D (about
360 GB in October) or S (about 550 GB). A retention rule follows, and it is
the owner's: keep every raw frame, or the best N% plus a verified stack.
The owner chose (2026-12-05) to make it a setting: rig.ini `ArchiveKeep=all`
(the default) or `ArchiveKeep=best N`. Written in 3.3.168 (`core/TierMover.h`).

**Compute (inferred estimates).** At a 1280x960 ROI, a sub-pixel shift and
float accumulate is a few ms a frame and five wavelet layers about 50 ms on
one thread, so CPU at 2 to 5 sharpened updates a second is enough. Full frame
is about nine times that and wants the GPU through Direct3D 11 compute, not
CUDA (D4).

**Check D before buying anything.** D measured 292 MB/s with dips to 141 MB/s
(2026-10-14), low for an NVMe. The full-frame RAW8 rate is about 390 MB/s
(146's estimate). Phase 146.2's indoor run says whether the drive, its cache or
the write pattern is the limit.

## The long horizon: beyond one rig and one person

Matching AutoStakkert is the first milestone, not the end. What lies past it,
none of it scheduled:

- **A shared test corpus.** Recordings from other rigs, cameras, apertures and
  seeing, each with an AutoStakkert result beside it, so the harness measures
  more than this sky. This is the first place other people come in, and the
  cheapest: they contribute files, not code.
- **An outside reviewer for the method.** Someone who has built or studied a
  stacker reads 183.4's design before it is tuned.
- **Contributors.** Code from other people runs into P5.7: PolyForm
  Noncommercial stays (owner, 2026-11-01), and contributions need terms that
  fit it. A decision for the owner when the first contributor appears, not
  before.
- **No borrowed code.** PlanetarySystemStacker and Siril are GPL. Their
  published methods can be read; their code cannot be copied into this
  repository. Running a separate executable such as `siril-cli` is fine.

## Out of scope

Derotation stays with WinJUPOS, and colour and final processing stay with the
owner's existing tools. Phase 183 ends at a stacked, sharpened 16-bit file.

## Versioning

Each stage bumps PATCH and adds its Help row. This plan itself is 3.3.148.
