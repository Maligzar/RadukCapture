# Phase 185 plan: the Detail meter

Planned 2026-12-05 from the best-in-class feature review, first of release 3.5's new phases. The owner's direction puts surface detail above all; until this phase nothing in the app measured it in physical units.

## Why

Every quality figure today is relative. The seeing score compares a frame with the best of the last few seconds; sharpness depends on the target, focus and exposure. None of them can say whether tonight carried finer detail than last week, or how close the rig came to what an 8-inch telescope can resolve.

## The measure

The radial power spectrum of a square, Hann-windowed patch around the target. Detail gives power that falls with spatial frequency, and noise gives a flat floor. The finest period recorded is where the signal meets the floor: its period in pixels, times the solved plate scale (phase 110), in arcseconds. It is set against the optical cutoff, lambda/D (0.56" for 203 mm at 550 nm), and reported as a fraction of it.

Method choices, all inferred until 185.2 calibrates them: the floor is the median power of the outer quarter of the band; the signal meets it where a 3-bin running mean falls below 4 times the floor (twice in amplitude); bins 0 and 1 are skipped.

## Stages

- **185.0 The metric (written, 3.3.134).** `core/DetailMeter.h`, pure, with its own radix-2 FFT. `tests/detail_meter.cpp`: the finest period rises with blur, noise hides fine detail, noise alone is not detail, the optical limit is 0.558" for 203.2 mm at 550 nm, and small or flat frames are handled. Synthetic texture at sigma 1, 2 and 4 px measures 0.53", 0.87" and 1.62" at 0.203"/px.
- **185.1 Per run (next).** Measured on the quick-look stack at the end of each run (on 183.0's 16-bit stack once it lands), written to the observation record (`detail_arcsec`, `detail_fraction`), the FITS header and `[STATS]`, and shown on the status window beside the seeing score.
- **185.2 Calibration (3 to 5 nights).** Rank a night's runs by the meter and by the owner's finished AutoStakkert images. If the two orders disagree, the meter becomes a relative index and says so.

## Acceptance

- Bench: `tests/detail_meter.cpp` (185.0).
- Emulator: the defocus blur (94.4a) raised step by step gives a monotonic rise in the per-run figure (185.1).
- Sky: 185.2.

## Versioning

185.0 is 3.3.134.
