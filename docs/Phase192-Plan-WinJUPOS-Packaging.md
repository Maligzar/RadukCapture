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
- **192.1 Wired (2026-12-15).** rig.ini `ObserverCode`, `NameConvention=WinJUPOS|PVOL|off` (default off, so nothing changes for anyone who has not asked: phase 108's `WinJuposNames` stamp-in-front rename goes on as before) and `PackageRename=1|0`. With a convention set, `CaptureManager::PackageForMeasurers` runs where phase 108's rename did, before the observation record: a finished Light is renamed to the convention's name (`PackageRename=1`; the quality sidecar and the run's journal follow it) or keeps its plain name with the convention's name in the sidecar (`PackageRename=0`), and `<base>_winjupos.txt` is written beside it either way (`Convention`, `PackagedName`, `FileName`, `Renamed` added to 192.0's fields). The midpoint is the run's start plus half its duration, as phase 108 has it; the meridians are the ones phase 143 already computes for a Jupiter run; the derotation-free span is the recording controller's window for the target. WinJUPOS's Info field is the file prefix (the target's name in CAPTURE), cleaned of separators. Darks, flats and bias are never packaged. **PVOL checked:** PVOL's help page gives `oYYYY-MM-DD_hh-mm(-ss)_filter_obs` and PVOL2's paper (Hueso et al., arXiv 1701.01977) shows Jupiter images named `j2016-...`; no source was found for the other planets' letters (and Mercury and Mars cannot both be m), so PVOL names are made for Jupiter only, and any other target keeps its plain name and still gets the sidecar. Gated by `winjupos_package` (the setting, the name picked, the sidecar's new fields; 6 planted bugs caught) and `capture_thread_submit` section 1c (the rename, the sidecar, `PackageRename=0`, PVOL with no letter, a dark untouched). Owes: clear-night item 117, WinJUPOS opening a packaged night. Not covered: a run rebuilt at launch from its journal after a crash is not packaged (it keeps its plain name). Every Light that phase 108's rename reached is packaged instead: RECORD and autorun set it, and the Moon map, mosaic and mutual-event runs inherit the last RECORD's settings. Two runs whose midpoints fall in the same tenth of a minute cannot share a name: the second keeps its plain name and its sidecar says `Renamed=no`.
- **192.2 A derotation batch.** Groups a night's runs that fall inside one derotation window (108) and writes the list WinJUPOS needs.

## Acceptance

- Bench: `tests/winjupos_package.cpp` (192.0, 192.1) and `tests/capture_thread_submit.cpp` section 1c (192.1).
- By hand: WinJUPOS opens a packaged night and reads every time from the names with no edits.

## Versioning

192.0 is 3.3.141. 192.1 takes its number from git at merge (versions from git).
