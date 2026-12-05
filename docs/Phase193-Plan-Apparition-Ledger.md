# Phase 193 plan: the apparition ledger

Planned 2026-12-05 from the best-in-class feature review. Release 3.7.

## Why

Every imager has beliefs about their site (the jet stream ruins it, the first hour is soft, cold nights are good), and almost none test them. A season of the app's own figures can: the finest detail each night against the seeing, the jet stream, the mirror's lag, the collimation and the altitude.

## Stages

- **193.0 The ledger and its analysis (written, 3.3.142).** `core/ApparitionLedger.h`: a CSV row per run (night, target, file, Detail meter arcsec, seeing arcsec, jet stream m/s, mirror lag C, collimation offset, altitude); the best run per target per night; each factor ranked against the detail with Spearman's rank correlation and a two-sided p-value; nothing ranked under 8 nights. `tests/apparition_ledger.cpp`: a 30-night season where the jet stream drives the detail and altitude does not is read that way (rho +0.99 against +0.09, p 0.63).
- **193.1 Wired.** Each run appends a row to `apparition_ledger.csv` from 185, 188, 189, 187 and the phase 160 weather, with unknowns left as unknown. A `[STATS]` view per target: the season's best night, and the factors that matter here, in plain words.
- **193.2 After a season.** The ranking feeds the night plan (182): "the jet stream is 45 m/s tonight; at this site that has meant soft detail".

## What it cannot say

Correlation is not cause. Seeing and the jet stream move together, so both will rank high when either drives the detail. The view says which factors matter at the site, not why.

## Acceptance

- Bench: `tests/apparition_ledger.cpp` (193.0).
- After a season: the ranking agrees, or usefully disagrees, with the owner's own sense of the site.

## Versioning

193.0 is 3.3.142.
