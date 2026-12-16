# Phase 188 plan: seeing in arcseconds, and a shake detector

Planned 2026-12-05 from the best-in-class feature review. Release 3.5.

## Why

Every seeing figure in the app (phase 114's SeeingMonitor, the seeing score) is relative to tonight's best, so a poor night still reaches 10. Forecasts, other observers, and the Detail meter's limit all speak arcseconds. A star's centroid jitter through the full aperture gives r0 and the seeing directly; the catch is that the mount's own shake reads as seeing, which is why DIMMs use a two-hole mask.

## Stages

- **188.0 The measure (written, 3.3.137).** `core/SeeingArcsec.h`: from a run of centroids (at least 128 frames), a quadratic drift is removed, the spectrum is searched for a narrow peak that holds a real share of the motion (shake, reported with its frequency and size, and left out), and the rest gives r0 and the seeing FWHM from the G-tilt formula (sigma^2 = 0.170 (lambda/D)^2 (D/r0)^(5/3), recalled from Tyler 1994). Exposures over 10 ms are marked as reading low. A planet's disc averages several isoplanatic patches (reads better than the truth) while leftover tracking reads worse, so a planet figure is marked rough rather than a bound either way. `tests/seeing_arcsec.cpp`: r0 10 cm comes back as 10.0 cm (1.11"), with drift, and with a 6.3 Hz shake larger than the seeing.
- **188.0b Two modes (written, 3.3.156), the owner's answer of 2026-12-05.** rig.ini `SeeingMode=planet|dimm`. *Planet only* is 188.0 on the planet's own centroid: no mask, rough. *Printed DIMM mask* is a two-hole mask (hole diameter and separation in rig.ini `DimmHoleMm`, `DimmSeparationMm`): the two images move together with the mount, so the mount drops out of their difference, and the longitudinal and transverse variances each give r0 by Sarazin and Roddier's relations (recalled). `MeasureSeeingDimm` in `core/SeeingArcsec.h`; `tests/seeing_arcsec.cpp` section 7: an 8 px mount shake plus jitter, r0 10 cm comes back as 10.3 along and 10.1 across.
- **188.1a Wired (written, 3.3.158).** rig.ini `SeeingMode=planet|dimm`, `DimmHoleMm`, `DimmSeparationMm`. `core/SeeingFeed.h`: planet mode takes the analyser's centroid on every fresh result at its frame's time; DIMM mode finds the two split images in the newest frame (`FindTwoSpots`: 2x2 blocks, which also cancels a Bayer pattern, the two brightest blobs above half the peak, the second at least 30% of the first; frames of 2.1 Mpx or less, so an ROI on the star). The newest 2048 samples are kept, a gap over 1 s starts again, and a figure is worked out every 5 s: `SEEING 1.10"  DIMM` (or `~1.10"  planet` when rough, `SHAKE` when a shake was found and left out) on the HUD, `[SEEING]` in the log. `tests/seeing_feed.cpp`. Not yet: the exposure is not passed in (so a long exposure is not flagged), and the analyser's samples are not evenly spaced, which blurs the shake detector's frequency but not the variance.
- **188.1b The figure everywhere (written, 2026-12-16).** The camera's exposure goes to the feed before each figure (`SeeingFeed::SetExposureMs`), so over 10 ms marks a DIMM figure rough too (a planet's always is). `core/SeeingRun.h`: the status window's `SEEING` row (bar coloured by the figure, red on a shake, `~` when rough); a `seeing` line in REPORT (the figure now, and the run's median while recording); telemetry fields for the Dash card (`seeing_arcsec`, `seeing_mode`, `seeing_rough`, `seeing_shake_hz`, `seeing_text`); the run's figures kept by the capture (`CaptureManager::NoteSeeing`) and at the stop their median written to the observation record (`seeing_arcsec`, `seeing_figures`, `seeing_mode`, `seeing_rough`, `seeing_shake_hz`) with a `[SEEING] run:` line. A shake now names its frequency and a likely cause in a notice, as the original plan asked: under 2 Hz the mount or tripod swaying, up to 20 Hz the tube or tripod ringing, above that a fan or motor (the bands are inferred, not measured on this rig), at most every 10 minutes. Bench: `tests/seeing_run.cpp`, `seeing_feed` section 4, `observation_record` section 12. Emulator: `seeing-arcsec.scn` (planet mode on the emulated Jupiter: a figure on the HUD, the status row, a 600-frame recording ending with `[SEEING] run: median`) gates CI. Clear-night item 132. Not yet: the DIMM mode has never seen a real star, and the analyser's samples are still unevenly spaced.
- **188.1 Wired (original plan).** Fed from the centroid the lock already computes (CentroidTracker), at the capture rate. Shown in the status window and the Dash next to the relative score; written to the observation record and the run's REPORT line. A shake warning names the frequency ("6 Hz: the tube or tripod is ringing").
- **188.2 The mask in use.** A printable mask template sized from `ApertureMm` (two holes, their size and spacing written on it), the two spots found automatically in the star image, and the mode's figure in the status window. The owner chose (2026-12-05) to have both modes configurable.

## Acceptance

- Bench: `tests/seeing_arcsec.cpp` (188.0).
- Sky: on a star, the figure compared with a forecast (Meteoblue's seeing index) and with the FWHM of a long exposure on the same night. Calibration nights decide whether the 0.170 coefficient needs a site factor.

## Guesses to check

- The 10 ms exposure limit and the size of the planet-disc bias (INFERRED).
- That the shake detector's thresholds (peak 12 times the band median, 15% of the motion) do not flag real seeing (bench only so far).

## Versioning

188.0 is 3.3.137.
