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
| 183.1 | The live stack, finished: float accumulator from the raw frame, sub-pixel shift, optional exponential weighting, a trous wavelets (4 to 6 layers) with sliders, SAVE as PNG and 16-bit FITS | 2 | 3.5 | The saved live stack scores above the best single frame in 183.0's replay |
| 183.2 | QUICK STACK in PLAY: every frame ranked globally, registered (centroid for a disc, `SurfaceLock` for Moon and Sun), best N% averaged, darks applied, 16-bit FITS and a sidecar of the frames used | 3 | 3.5 | The Jupiter SER stacked in under a minute |
| 183.3 | The harness: the same SER through QUICK STACK and AutoStakkert, scored on high-frequency power and an edge profile | 1 | 3.5 | Gate G1 decided on three real recordings (Jupiter, Saturn or Mars, Moon) |
| 183.4 | Multi-point alignment: a grid of alignment points with low-contrast rejection, per-point sub-pixel correlation and quality ranking, raised-cosine patch blend with brightness matching | 5 | after 3.5 | The harness within an agreed margin of AutoStakkert on the same three files |
| 183.5 | Deconvolution: Richardson-Lucy, Gaussian or measured PSF, damped at the limb | 2 | after 3.5 | Limb ringing below a threshold on the harness |
| 183.6 | Speed, and a second route: threads and SIMD; a `siril-cli mpp` runner beside the AutoStakkert one once Siril ships multi-point (documented for 1.5; 1.4.3 is the newest release found) | 2 | after 3.5 | A 4K-frame SER stacked in AutoStakkert's time or better |

183.0 to 183.3 is about 7 sessions; through 183.6 about 16. **The months are
in the tuning, not the code:** every round of 183.4 needs real recordings, and
the sky decides when those come.

**Gate G1 now sets the order, not whether.** Stacking is a goal, so 183.4 is
built either way. G1 decides whether it comes straight after 183.3 (QUICK
STACK loses visibly to AutoStakkert) or after the planetary release's other
work (it does not).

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

Each stage bumps PATCH and adds its Help row. This plan itself is 3.3.131.
