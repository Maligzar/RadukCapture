# Phase 185 plan: the Detail meter

Planned 2026-12-05 from the best-in-class feature review, first of release 3.5's new phases. The owner's direction puts surface detail above all; until this phase nothing in the app measured it in physical units.

## Why

Every quality figure today is relative. The seeing score compares a frame with the best of the last few seconds; sharpness depends on the target, focus and exposure. None of them can say whether tonight carried finer detail than last week, or how close the rig came to what an 8-inch telescope can resolve.

## The measure

The radial power spectrum of a square, Hann-windowed patch around the target. Detail gives power that falls with spatial frequency, and noise gives a flat floor. The finest period recorded is where the signal meets the floor: its period in pixels, times the solved plate scale (phase 110), in arcseconds. It is set against the optical cutoff, lambda/D (0.56" for 203 mm at 550 nm), and reported as a fraction of it.

Method choices, all inferred until 185.2 calibrates them: the floor is the median power of the outer quarter of the band; the signal meets it where a 3-bin running mean falls below 4 times the floor (twice in amplitude); bins 0 and 1 are skipped.

## Stages

- **185.0 The metric (written, 3.3.134).** `core/DetailMeter.h`, pure, with its own radix-2 FFT. `tests/detail_meter.cpp`: the finest period rises with blur, noise hides fine detail, noise alone is not detail, the optical limit is 0.558" for 203.2 mm at 550 nm, and small or flat frames are handled. Synthetic texture at sigma 1, 2 and 4 px measures 0.53", 0.87" and 1.62" at 0.203"/px.
- **185.1a On screen and in the log (written, 3.3.154).** While a STACK mode runs, the aligned quick-look stack is measured every 2 s around the stacker's own reference (`MeasureDetailRgb8`, a 256 px window, Rec. 601 luminance), shown under LIVE/STACK as `DETAIL 0.71"  limit 0.56"`, logged as `[DETAIL]`, and each recording's best is logged when it ends. The optics come from rig.ini's effective plate scale and `ApertureMm`, re-read every tick. Since 183.1b the stack behind it is 16-bit and sub-pixel registered; the meter reads its unsharpened 8-bit preview (the same buffer the STACK score uses), so 8-bit quantisation still joins the noise floor and 185.1b may read the 16-bit mean directly. `tests/detail_meter.cpp` section 6 (an 8-bit frame, cropped around an off-centre target).
- **185.1b Per run, on record (written, 2026-12-15).** While a run records, the meter keeps its own small stack (`core/DetailRunStack.h`), so every run is measured the same way whether a STACK mode is on, which depth it has, or none: the quick-look stack's gate and centroid registration, the last 10 admitted frames in 16 bits on the superpixel grid, only a 192-superpixel square around the target (about 4 MB at any sensor size, where a full-frame ring of ten at 3840x2160 is 250 MB), at most 20 frames a second, a reading every 2 s once the ring is full. The crop moves, and the stack starts again, only when the target drifts 48 px from its centre. Each reading goes to the capture (`CaptureManager::NoteDetail`), which keeps the run's best (`DetailRunBest`: the finest period, with that same reading's fraction) and writes it at the stop into the observation record (`detail_arcsec`, `detail_fraction`) and the FITS header (`DETAIL`, `DETAILFR`); `[STATS]` gives each target's best run, its fraction, its night and how many runs were measured. The log has `[DETAIL] run` for each reading and `[DETAIL] run best ... on record` at the stop. 185.1a's on-screen figure now reads the display stack's 16-bit mean the same way (`MeasureDetailSuper`), not its 8-bit preview: that preview writes each superpixel to a 2x2 block, so the outer quarter of its band, where the floor is read, held the block lattice's images of the spectrum, not noise. Colour (debayered) preview only; a mono preview gets no figure. Bench: `tests/detail_meter.cpp` sections 7 to 9 (section 9 is the 185.1 acceptance on the bench: a jittered, noisy textured disc on an RGGB sensor at defocus 1, 3, 5 and 7 px gives a run best of 1.08", 1.37", 2.17" and 3.06"), `tests/fits_writer.cpp` (a run's readings reach the header and the record; one before the run does not), `observation_record`, `fits_format`, `session_stats`.
  - **The sampling limit, found while writing it (inferred, for 185.2).** On the superpixel grid the finest period that can be recorded at all is two superpixels, four sensor pixels: 0.81" at 0.203"/px, against a 0.56" optical limit. So at this plate scale `detail_fraction` cannot exceed about 0.69, and defocus below about 1 px does not move the figure (the bench's sharpest scene reads 1.08", not 0.56"). 185.1a's 8-bit preview had the same limit in disguise. The figure ranks runs; it cannot say a run reached the telescope's limit. A full-resolution debayer, or a mono camera, would lift the cap; that is 185.2's call once runs are ranked against AutoStakkert.
- **185.2 Calibration (3 to 5 nights).** Rank a night's runs by the meter and by the owner's finished AutoStakkert images. If the two orders disagree, the meter becomes a relative index and says so.

## Acceptance

- Bench: `tests/detail_meter.cpp` (185.0).
- Emulator: the defocus blur (94.4a) raised step by step gives a monotonic rise in the per-run figure (185.1). Stood in for on the bench by `tests/detail_meter.cpp` section 9 (185.1b); the emulator run itself is not done.
- Sky: 185.2.

## Versioning

185.0 is 3.3.134.
