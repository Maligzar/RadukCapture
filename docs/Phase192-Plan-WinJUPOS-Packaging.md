# Phase 192 plan: WinJUPOS-ready packaging

Planned 2026-12-05 from the rescore report. Release 3.7.

## Why

Jupiter imagers who derotate rename every file by hand so that WinJUPOS can read the time from the name, and look up central meridians separately. The app knows the midpoint of every run and already computes the meridians (phase 137), so it can write names and a sidecar that WinJUPOS reads with no hand edits.

## The conventions (sourced)

From WinJUPOS's own version history (grischa-hahn.hier-im-netz.de/astro/winjupos/history.txt, read 2026-12-05, latest listed 12.5.0 of 2026-11-23):

- `yyyy-mm-dd-hhmm_t-Observer-Info.ext`, where t is the tenth of a minute (7.2.2 introduced `.T`; 9.1.20 added `_t` for Registax).
- PVOL: `pyyyy-mm-dd_hh-mm[-ss]_Filter_Observer[_Info].ext` (10.0.20). That p is the planet's initial is recalled from PVOL's rules and is checked before 192.1 offers PVOL names.

## Stages

- **192.0 Names and sidecar (written, 3.3.141).** `core/WinJuposPackage.h`: both names from the run's midpoint in UT, rounded to the tenth of a minute (or the second for PVOL) with carries through the hour, day, month and year; observer and info cleaned of separators; a key=value sidecar with the midpoint, span, central meridians, filter, telescope, camera, observer and whether the span needs derotation (phase 108's limit). `tests/winjupos_package.cpp`.
- **192.1 Wired.** rig.ini `ObserverCode` and `NameConvention=WinJUPOS|PVOL|off` (default off, so nothing changes for anyone who has not asked). At the end of a run the file is renamed (or a copy of the name written into the sidecar, the owner's choice) and the sidecar written beside it. Meridians from phase 137 for Jupiter.
- **192.2 A derotation batch.** Groups a night's runs that fall inside one derotation window (108) and writes the list WinJUPOS needs.

## Acceptance

- Bench: `tests/winjupos_package.cpp` (192.0).
- By hand: WinJUPOS opens a packaged night and reads every time from the names with no edits.

## Versioning

192.0 is 3.3.141.
