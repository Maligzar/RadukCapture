# Phase 188 plan: seeing in arcseconds, and a shake detector

Planned 2026-12-05 from the best-in-class feature review. Release 3.5.

## Why

Every seeing figure in the app (phase 114's SeeingMonitor, the seeing score) is relative to tonight's best, so a poor night still reaches 10. Forecasts, other observers, and the Detail meter's limit all speak arcseconds. A star's centroid jitter through the full aperture gives r0 and the seeing directly; the catch is that the mount's own shake reads as seeing, which is why DIMMs use a two-hole mask.

## Stages

- **188.0 The measure (written, 3.3.137).** `core/SeeingArcsec.h`: from a run of centroids (at least 128 frames), a quadratic drift is removed, the spectrum is searched for a narrow peak that holds a real share of the motion (shake, reported with its frequency and size, and left out), and the rest gives r0 and the seeing FWHM from the G-tilt formula (sigma^2 = 0.170 (lambda/D)^2 (D/r0)^(5/3), recalled from Tyler 1994). Exposures over 10 ms are marked as reading low. A planet's disc averages several isoplanatic patches (reads better than the truth) while leftover tracking reads worse, so a planet figure is marked rough rather than a bound either way. `tests/seeing_arcsec.cpp`: r0 10 cm comes back as 10.0 cm (1.11"), with drift, and with a 6.3 Hz shake larger than the seeing.
- **188.1 Wired.** Fed from the centroid the lock already computes (CentroidTracker), at the capture rate. Shown in the status window and the Dash next to the relative score; written to the observation record and the run's REPORT line. A shake warning names the frequency ("6 Hz: the tube or tripod is ringing").
- **188.2 The mask option.** If the owner wants a figure that the mount cannot touch: a printed two-hole DIMM mask and the differential formula. Open question to the owner.

## Acceptance

- Bench: `tests/seeing_arcsec.cpp` (188.0).
- Sky: on a star, the figure compared with a forecast (Meteoblue's seeing index) and with the FWHM of a long exposure on the same night. Calibration nights decide whether the 0.170 coefficient needs a site factor.

## Guesses to check

- The 10 ms exposure limit and the size of the planet-disc bias (INFERRED).
- That the shake detector's thresholds (peak 12 times the band median, 15% of the motion) do not flag real seeing (bench only so far).

## Versioning

188.0 is 3.3.137.
