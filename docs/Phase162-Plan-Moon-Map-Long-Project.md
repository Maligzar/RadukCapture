# Phase 162c to 162g plan: the Moon map as a project of many months

Added 2026-11-18 from the owner's request. Status: `PLANNED`. See [`PHASE-STATUS.md`](PHASE-STATUS.md), row 162.

## The request

The owner, 2026-11-18: opening the Moon map should pick up the last session and carry on until the map is complete. The only thing that changes the project is a button that starts a new one. The Sky map and the Moon map should be tied together. A local copy of public Moon data should be explored. The aim is a map that is intuitive, easy, fun, and something to do over a long period.

The owner chose, the same day:
- **"Start map" means the Sky map.** Clicking the Moon there opens the Moon map, and the Sky map shows the project's progress.
- **All three kinds of Moon data:**
  - real imagery under the grid
  - the full IAU names
  - tonight's lighting drawn on the disc
- **All four ways of making it fun:**
  - captured tiles show the owner's own pictures
  - tonight's suggestion
  - a journal with milestones
  - a card for each section

## What is wrong with 162 as built

- **The active project is a guess.** `MoonMapController::Open` takes the newest file by modification time. PREV and NEXT make another project active without saving the choice. NEW, PREV and NEXT sit in the same row as GOTO and START.
- **Nothing says where the last session stopped**, or what to do tonight.
- **The disc is flat squares.** It has no surface and no names, and only about 70 features are stored (`LunarFeatures.h`).
- **The Sky map's Moon knows nothing of the project.** It is a 12 px disc with an unclipped fake shadow (`SkyMapWindow.h`, the Moon block).
- **Nothing shows progress across nights:** no pictures of the owner's own captures, no journal, no milestones.

## Stages

Each stage is its own branch, version and PR, and is useful on its own.

### 162c: always resume; a new project only by a confirmed button

- **The active project is stored.** `moonmaps\active.txt` names its file. `Open()` reads it, and falls back to the newest file only when it is missing. Only `NewProject` writes it.
- **PREV and NEXT become a read-only archive view.** The window draws the archived project, but GOTO, MARK, CLEAR and START act only on the active one. They are refused while an archived project is on screen ("viewing an archived map").
- **NEW asks to be confirmed in the window** before it acts: "Start a new map? 'Moon 2026-11-02' (31 of 84) is kept in the archive."
  - When the active map is complete, the header offers NEW PROJECT as the next thing to do.
- **The layout:** the main row is GOTO, MARK, CLEAR, START. A header strip holds NEW PROJECT and ARCHIVE ◂ ▸.
  - Scenario presses keep their names; `CONFIRM` is added.
- **A resume banner on opening:** "Night 5 of *Moon 2026-11-02*, 31 of 84, 12 ready now → START".
- **Gate (`tests/moon_map_run.cpp`):**
  - a reopen keeps the active project after another file is touched
  - the archive view does not change it, and START is refused there
  - NEW without CONFIRM does nothing

**162c, as built (2026-11-18, 3.3.29).**
- The archive is sorted by each project's `created_jd`, not by file time: saving a capture rewrites a file, so its write time is not its age.
- Without `active.txt` (a folder from before 162c), the project last written to is active, the old rule.
- The night count is derived from the captures (`MoonMapProject::Nights`, 12 h apart), so nothing new is stored. Phase 162f's journal reuses it.
- A scenario `expect` matches after the line the previous one matched, so two expects on one log line fail; `moon-map-resume.scn` checks each line once.

### 162d: the Moon's data, kept locally

Both downloads are asked of the owner first, with the source and the size.
- **Imagery:** the LRO WAC map from NASA SVS's CGI Moon Kit (public domain), the 4k equirectangular version, as an 8-bit grey PNG: `data/moon_wac_4k.png`.
- **Names:** the IAU/USGS Gazetteer of Planetary Nomenclature for the Moon (public domain), about 9,000 approved features, cut to `name,lat,lon,diameter_km,type`: `data/moon_gazetteer.csv`.
- Each file has a `SOURCE.txt` giving its URL, the date it was read and its licence.
- **Copying:** a `copy_moon_data` target in CMake, as `copy_knowledge_db`. The app finds the files through `Paths::Data()`.
- **`src/sky/LunarGazetteer.h`:**
  - It reads the CSV once.
  - `FeaturesIn(section)` lists the biggest features first. `Nearest(lat, lon)` and `Search(name)` complete it.
  - With no CSV it falls back to `kLunarFeatures`, which stays the GoTo panel's shortlist.
- **`src/gui/WicImage.h`:** a WIC PNG/JPEG decoder. The app encodes with WIC today and decodes nothing.
- **Gate (`tests/lunar_gazetteer.cpp`):**
  - Copernicus is in the right section on a 4 x 4 grid
  - quoted names parse
  - the fallback works when the file is absent

**162d, as built (2026-11-18, 3.3.30).**
- The imagery is `lroc_color_poles_4k.tif` (12.5 MB; the 2025 16-bit version is 59 MB at the same size), converted to 8-bit grey by WIC. Equirectangular, longitude 0 in the middle; the test checks Mare Crisium and Mare Imbrium dark (84, 85) against the southern highlands (150).
- The gazetteer is the shapefile's `.dbf` (the site offers no CSV), read with the standard library: all 9087 names are adopted. Longitude moved to -180..180 east; sorted largest first.
- Every one of the 6714 near-side names falls in a section on a 4 x 4 grid.
- On the map, a section shows its largest feature of 20 km or more whose name fits the cell whole, named ones before lettered satellite craters. Space Mono is monospaced, so the fit is counted in characters. On this rig's 5 x 5 grid the names show when the window is maximised.
- Python on this PC has no imaging library, so the conversion used WPF's WIC classes from PowerShell.

### 162e: tonight's Moon, with the owner's own captures on it

- **`src/sky/MoonRender.h`** (pure) draws the disc in the grid's frame: zero libration, north up, east right, the same frame as `MoonSection`.
  - **Brightness:** the WAC albedo at each pixel's latitude and longitude, times the body normal dotted with `LunarView::sunDir`, with a soft terminator.
  - **Past the limb tonight:** dimmed.
  - **Speed:** the per-pixel latitude, longitude and normal table is built once per size. The shading is redone on the existing 30 s sky refresh.
- **The window draws it under the grid.** The cells become tints and outlines: green for captured, an amber edge for ready now, dim for unlit. In night vision the states stay apart by brightness.
- **Zoom and pan** with the wheel and a drag. Gazetteer names appear once cells are big enough.
- **Tiles.** When a section is credited, a background job builds its tile:
  - it opens the SER (`SerReader.h`)
  - it takes the best frame by `SerScan::ScoreFrame`
  - it scales that frame to 256 px and writes `moonmaps\<project>\tiles\<section>.png` with the WIC encoder already used for snapshots
  - the capture line gains an optional `tile=` field, which older readers pass over

  A captured cell shows its tile, so the map slowly becomes the owner's own picture. A section marked by hand keeps the WAC look and a check.
  - The camera's angle to lunar north is not known, so a tile is drawn centred and clipped to its cell.
  - A tile is a progress picture and not the mosaic. Stitching stays another program's job.
- **Gate (`tests/moon_render.cpp`):**
  - a full Moon lights everything visible, and a new Moon nothing
  - at colongitude 0 the terminator lies near longitude 0
  - the pixel-to-section mapping agrees with `BuildMoonSections`

**162e, as built (2026-11-19, 3.3.32).**
- The sunlight ramp is a smooth step from 1 degree below the horizon to 6 above, so the soft terminator sits where `SectionSkyAt`'s 1 degree rule puts it. `moon_render` checks that on all 88 sections of a 5 x 5 grid at full Moon and first quarter: every section the map calls in sunlight is drawn lit, and every unlit one dark.
- At new Moon, libration turns a sliver near the limb toward the Sun but away from us. It is drawn at the past-limb level, which is right, and the test says so.
- The tile's frame is chosen by surface sharpness (mean squared gradient over the mean squared, on the frame binned 2 x 2), not `SerScan::ScoreFrame`, which looks for a planet on black sky. The score does not follow brightness: a sharp frame at 40% gain scores the same as at full.
- A recording with no lit surface makes no tile: frames whose mean is under 4% of full scale are not candidates, and with none left the cell stays plain green. A sharpness floor would not do: sharpness is divided by the mean squared, so noise on black sky scores high.
- `moon-map-picture.scn` files a recording by hand (GOTO, then RECORD), so it does not need the emulated Moon above the horizon. `moon-map.scn` does: its lock fails while the Moon is down at the PC's clock (found 2026-11-19 at 06:00, on master as well as this branch). Run it in the evening.
- Seen in passing, not touched: the run's log line says "runs of 1844674407370955 s" when the profile limits by frames, the time limit's "none" printed as a number.
- No `tile=` field: a tile is found by its name, `moonmaps\<project>\tiles\<section>.png`, so the project file is unchanged and an older app is not upset.
- The tile maker's notes reach the log through a queue the 500 ms tick drains, because `Log` also feeds the scenario recorder and is not for other threads.
- An archived map is drawn fully lit: it is a record of the surface, not of tonight.

### 162f: tonight's suggestion, the journal, milestones and the section card

- **`src/core/MoonMapJournal.h`** (pure) works from the captures alone, so nothing new is stored.
  - **Nights:** captures grouped by a gap of 12 h or more.
  - **Milestones:** the first capture, each quadrant complete, 25, 50 and 75%, and the map complete.
- **Tonight's suggestion:** first the "last chance" sections, which are lit now but will be past the terminator by tomorrow (`SectionSkyAt` on tomorrow's `LunarView`); then the best Sun angle (20 to 50 degrees, `LUNAR_LOW/HIGH_SUN_DEG`). The header shows the top three. START still takes every ready section, in serpentine order.
- **A milestone** gets a toast and a short highlight. READY FOR MOSAIC becomes a completion banner with the number of nights and the first and last dates.
- **JOURNAL** opens a list of nights, each with its date, the sections added and the milestones reached.
- **The section card** replaces the one-line footer. It shows:
  - the section's name, latitude and longitude, and its largest features
  - every capture: date, Sun height, frames, file
  - its light tonight
  - **the next good light**: the next 30 days searched at 6 h steps for the Sun at 20 to 50 degrees over the aim point with the section in view
- **Gate (`tests/moon_map_journal.cpp`):**
  - nights are grouped correctly
  - milestones come in the right order
  - the last-chance ranking is right against a fixed JD

### 162g: the Sky map and the Moon map, tied together

- **`SkyMapWindow`:**
  - `SetMoonMapProgress(captured, total, readyNow, name)` puts a progress ring on the Moon, and the tooltip says "Moon map: 31/84, 12 ready".
  - The Moon's click popup gains MOON MAP beside SLEW, through a new `m_onMoonMap` callback, on both sky maps.
  - The fake shadow is replaced by a small `MoonRender` image (the real phase and libration), turned by `poleAngleDeg`.
- **`MoonMapWindow`** shows the Moon's altitude, azimuth and setting time, and gains a SKY MAP button that brings the Sky map up centred on the Moon.
- **Scenario:** `SKYMAP:MOON` is a new scenario press, used by `tests/scenarios/skymap-moon.scn`.

### 162h: where you focused, what you recorded, and a map rebuilt from the files

Built 2026-12-13 at the owner's request: focused-on parts light up yellow, recorded parts green, and the recording's companion file says where on the Moon it was, so a map can be rebuilt later.

- **`src/sky/LunarFootprint.h`:** from the mount's RA/Dec (J2000, precessed to the date), the site, the frame size and the plate scale, the selenographic centre and a 24-point ring of the circle the frame covers at any camera angle (half the short side), with libration, pole and parallactic angles, the sub-solar point, colongitude, the lit fraction and the Sun's height at the centre. `FootprintLines` / `ParseFootprintLines` write and read the `moon_*` keys.
- **The record:** phase 133's `_observation.txt` gains the `moon_*` lines for every Moon light recording. Nothing else in the record changes.
- **The project:** `focus=` and `cover=` lines in the `.moonmap`; a recording credits each section it holds whole when the frame is fine enough for the grid, else the section it was filed under.
- **The window:** yellow for focused-not-captured, green rings for recordings, green over yellow; REBUILD on the toolbar.
- **Not done here:** the camera's angle on the sky (the ring is a circle for that reason); a plate solve of the picture, which would replace the mount's pointing (`moon_pointing_source` is there for it).

## How each stage is checked

1. **Bench tests:** `tests\run-tests.bat`, with the new tests added to its table. `moon_map`, `moon_map_run` and `lunar_features` must still pass.
2. **Emulator:** the `build_emu` build, then `.\tests\run-scenarios.ps1 moon`. The scenarios are `moon-map.scn` and `moon-map-buttons.scn`, extended, and `skymap-moon.scn`, which is new. Between them they check:
   - a reopen resumes
   - NEW asks for CONFIRM
   - the archive view refuses START
   - a `shot` of the drawn disc with `RADUK_EMU_MOONMAP_FULL=1`
   - tiles written for the sections an emulator run captured
3. **Release build:** run from `build\Release` and looked at on the five-screen layout.
4. **Clear night:** GoTo a section and check that its tile and the features its card lists match the frame. `MOON_MAP_PROVEN_ON_SKY` stays false until then (clear-night item 60).
