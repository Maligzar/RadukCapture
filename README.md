# RadukCapture: Planetary Capture Software for the ZWO ASI678MC

**RadukCapture is a native Windows planetary astrophotography capture
application, written in C++20 on pure Win32 and Direct2D, built for the ZWO
ASI678MC camera (Sony IMX678 sensor), the ZWO EAF electronic focuser, and the
Celestron NexStar 8SE telescope.** It records lucky-imaging video of Jupiter,
Saturn, Mars, the Moon and the Sun as SER, FITS or AVI, takes TIFF stills,
controls the focuser and
the mount, plate-solves, tracks the planet on the sensor, and follows
satellites, rocket bodies and near-Earth asteroids across the sky.

It is a custom, source-available alternative (free for noncommercial use,
under the PolyForm Noncommercial license) in the space occupied by FireCapture
and SharpCap, aimed at one goal: the most surface detail a planetary rig can
deliver. No frameworks, no .NET, no Qt. The whole application runs with no
hardware attached, through device emulators that follow the real ZWO SDK and
NexStar semantics. It never needs an internet connection: everything it fetches
online is an optional extra with a local cache.

Planetary imaging comes first. Deep-sky objects and stars, with the ASI678MC
and the ZWO cameras that follow it, are planned (see [Status](#status)).

**Alpha.** The current release is
[`v3.4.15-alpha.1`](https://github.com/RadukIRL/RadukCapture/releases/tag/v3.4.15-alpha.1),
release 3.4, reliability and validation (a source pre-release, no binaries;
[notes](docs/releases/v3.4.15-alpha.1.md)); the first Alpha was
`v3.3.125-alpha.1`. The title bar shows the exact build and the stage, for
example "RadukCapture v3.4.16 alpha". It is not open to
testers yet, and code contributions are not accepted. First used under the sky
on 2026-11-07. What has been shown, and how, is in
[Status](#status): every feature is labelled by its evidence, from a script.

## Gallery

[![Jupiter with the Great Red Spot, 2026-12-12, captured with RadukCapture](gallery/images/2026-12-12_jupiter_great-red-spot.png)](gallery)

Jupiter and the Great Red Spot, 2026-12-12 11:07.7 UT, captured with
RadukCapture on a Celestron NexStar 8SE and a ZWO ASI678MC, stacked in
AutoStakkert and sharpened in waveSharp. More results, with the gear and
processing for each, are in the **[Gallery](gallery)**.

## Who this is for

- Planetary imagers using a **ZWO ASI678MC**, or another ZWO ASI USB 3 camera,
  who want capture software they can read and change.
- Owners of a **Celestron NexStar / StarSense** alt-az mount, driven directly
  over serial or through **ASCOM** (CPWI preferred).
- Anyone controlling a **ZWO EAF** focuser who wants a V-curve autofocus that
  reports honestly when it made focus worse.
- Developers looking for a working C++ example of the **ZWO ASI Camera SDK**
  (`ASICamera2`) and **EAF SDK**, SER v3 writing, D3D11 compute-shader
  debayering, SGP4 satellite prediction, or JPL Horizons integration.

## Features

### Capture and recording

- **SER v3 recording** with per-frame trailer timestamps at the exposure
  midpoint (WinJUPOS-ready), a RAM-first write buffer, and a lucky-imaging
  quality score for every frame
- **FITS output**: one cube per run with a `FRAMES` table of mid-exposure MJD
  and sharpness
- **AVI output**: uncompressed 8-bit (Y800, the Bayer mosaic untouched),
  OpenDML past 1 GB, for tools that take AVI but not SER
- **TIFF stills**: TAKE TIFF saves the next frame as a baseline TIFF at the
  camera's own bit depth, as RAW or debayered RGB, greyed out while recording
- **GPU debayering** of RAW8 and RAW16 through a Direct3D 11 compute shader,
  drawn by Direct2D with no CPU readback
- **Capture format on the toolbar**: resolution presets from the full
  3840x2160 sensor down to 640x480, 8 or 16 bit, through one reconfigure path
  so an ROI crop is always recoverable
- **Target profiles** that apply gain, exposure, resolution, bit depth, focus
  position and capture limit when a target is chosen. A planet set to record in
  16-bit is pointed out (`16b!`, and a notice at each recording start) and
  left as it is
- **Autorun sequences** that repeat check, focus, record and gap, hold for the
  seeing, stop at the derotation limit, and rank their runs
- **Derotation limit** computed from tonight's apparent diameter and the
  aperture (Jupiter at 44 arcseconds comes to 176 s)
- **SER player** ([PLAY]): step through any SER recording with a per-frame
  quality trace on the slider, jump to the best frame, zoom and pan; drop a
  `.ser` on the window to open it
- **FITS to SER**: [TO SER] converts one or many FITS cubes for PIPP and
  AutoStakkert, and the `fits2ser` command rescues a cube left unclosed by a
  crash by recovering every whole frame on disk
- **Fade warning** when the target dims steadily during autofocus or a
  recording, naming dew when the weather feed's dew risk is up
- **Recording that survives the disk and the process**: a failed or filling
  disk stops the run cleanly and says so, the file's frame count is kept
  current on disk during the run, a stalled camera restarts in about 1.5 s,
  and an empty run leaves nothing behind
- **A safety stop on the recording's memory cache** (210.0): when a disk
  that cannot keep up fills the RAM cache to 95% (set in PREFS, 50 to
  100%), the run stops and writes every frame in the cache, so nothing is
  dropped; the RAM line says how long until the stop (not yet tried on the
  rig)
- **Records good enough to submit**: the filter, Jupiter's central meridians,
  the clock check and what was on the disc in every observation record and
  FITS header, and a nightly submission sheet

### Tracking and pointing

- **Closed-loop planet tracking**: three-stage acquisition with PHD2-style
  measured guide calibration (camera rotation, plate scale and guide rate are
  measured, never assumed). The target is found by light gathered over an
  area with a local background, so a hot pixel at high gain cannot capture
  the lock
- **ROI following and surface lock**: the camera's crop window follows the
  planet on the capture thread, and on a Moon or Sun that fills the frame the
  lock holds a patch of the surface instead of a centroid. A box dragged on
  the preview becomes the ROI centred on the planet inside it, and with
  PLANET LOCK off the window takes the drift when the mount cannot keep up,
  warning before it runs out of sensor. Pressing FOLLOW again picks who
  centres a locked planet: the mount (the default), AUTO (the window takes
  over smoothly high in the sky) or WIN (the mount gets no corrections). A
  480x360 preset gives a tighter centre crop than 640 (not yet sky tested)
- **GoTo, sky map and plate solving**: Messier and planet catalogue, planet
  positions with the planets' pull on each other (Simon et al. 1994), a Direct2D sky map, ASTAP plate solving with mount sync, a plate
  scale check on every solve, push-to guidance, and a measured pointing map
- **Lunar feature targeting**: 99 named features, with libration and
  topocentric parallax
- **Lunar and solar mosaics** planned and executed, re-aiming every panel at
  the target's live position so the mosaic closes
- **The Moon map**: the whole Moon by quadrant and section, filled in over as
  many nights as it takes, green when every section is captured and ready
  for a stitching program
- **Mount safety**: runaway watchdog, cord-wrap veto, keep-out sector and an
  unconditional stop
- **HOME that survives a Quick Align made before launch**: the app works out
  a home from where the hand control reads alt 0 az 0, shows it as `HOME ?`
  and asks before its first move; one misread "aligned" reply no longer
  drops the alignment, and every real change is logged (199.2; not yet sky
  tested)
- **A pointing model you can build on the sky**: with `AltAzModel=1` each
  ALIGN adds a point (ALIGN on Saturn, slew to Uranus, ALIGN again) instead of
  replacing the last sync. Every ALIGN, plate solve and centred lock is a row
  in `telemetry.db`, and points saved on another night wait until tonight's
  first point agrees with them (not yet sky tested)
- **PLANET LOCK high in the sky**: past the meridian, where the altitude rate
  runs fast, corrections stay within half the tracking rate so the motor
  never stops or doubles, and with the pointing model on the base rates come
  from where the model says the tube points (not yet sky tested)
- **Sky map with North up and East right** at every zoom, so a scope pointed
  east shows on the right when you face north
- **PLANET LOCK through a lagging altitude motor** (218.0): the lock reads
  the altitude encoder, adds the shortfall when the motor falls behind, and
  keeps its calibration through a loss so it can resume (not yet sky tested)
- **PLANET LOCK on the Moon** (211): it holds a patch of surface at the
  Moon's own rate, rides out 45 s with no surface in view, and a Moon
  recording started without it puts up a reminder; with the Moon map as the
  reference (216), frames are matched against tonight's Moon so a picked
  crater stays centred and each recording's footprint is drawn where the
  picture says (not yet sky tested)
- **A GoTo to a planet opens the full frame** (217.0): the profile's ROI
  comes back when the lock takes hold, so a GoTo that lands off centre still
  shows the planet (PREFS: Full or Profile ROI)
- **The Sky Map's wall view** (213.0): a sky that follows the Sun, aircraft
  with headings and contrails, satellites, nearby rocket launches with a
  countdown, and the Tesla Roadster

### Fast targets

- **Satellite passes** predicted from CelesTrak elements with SGP4 (verified
  against Vallado's test output) and flown at up to 3 deg/s, with an image
  lock that corrects the prediction once the satellite is on the sensor
- **Satellite night plan**: queue passes, pick the best set, fly them in turn
- **Satellite transits** across the Moon, Sun and planets from your site,
  with the drive to the band and a countdown that points, locks exposure
  and saves the retro clip (phase 190.1; not yet sky tested)
- **Aircraft near the site**: a `FLIGHTS` field on the status strip counts
  aircraft within 40 km from adsb.fi's open ADS-B data or a local receiver,
  turns red when the feed stops answering, and is off with
  `FlightSource=off` (phase 204.0; not yet tried on the rig)
- **Satellites and rocket bodies on the sky map**, each clickable to FOLLOW
- **Near-Earth objects** from JPL's close-approach list, positioned through
  JPL Horizons and followed from the map
- **Any JPL Horizons target**, and **image-only tracking** that follows
  whatever is in the frame with no prediction at all
- **Satellite elements as OMM**, so objects with six-digit catalogue numbers
  (CelesTrak's five-digit numbers ran out in 2026) are not lost

### Jupiter and science

- **Jupiter's events**: the central meridians, the Great Red Spot's transits
  (from a longitude you keep current), and every moon's transits, shadow
  transits, occultations and eclipses, judged for your site on `J`
- **Autorun planned around them**: on Jupiter, a focus sweep waits while the
  Red Spot is near the meridian or a shadow is on the disc, and each run is
  noted with what it shows
- **Galilean mutual events** for IMCCE's PHEMU campaign: predictions, a
  recording mode with the PC clock checked by NTP and the settings locked,
  IMCCE's observation sheet, and a light-curve tool
- **Impact-flash coverage**: each Jupiter run listed for DeTeCt, with the
  night's minutes counted
- **Seeing forecast against the measured sky**: an hourly log line beside
  7Timer's seeing and the jet stream, when the Leoben weather service sends
  them

### Focus, exposure and quality

- **Two-stage autofocus** for the ZWO EAF: a coarse V-curve on the planet's
  half-flux diameter, then a fine pass on edge contrast (Tenengrad, noise-gated,
  20 frames a point at the 75th percentile) that sharpens a large disc and
  focuses a frame-filling Moon on its surface. The fine pass visits its points
  from the centre outward so a fade cannot tilt it, fits every point near the
  peak, and gives its result with an error bar (`pos=168214 ±9`).
  Auto-exposure settles before the sweep and again at the coarse focus, and
  an honest report says when focus got worse
- **Focus from far** (Shift+click AUTO FOCUS): for a planet the focuser is
  thousands of steps from, it walks on the disc's size in growing steps,
  turns if it went the wrong way, pins the smallest disc to about one focus
  zone and hands over to REFINE. It refuses, and puts the focuser back, when
  there is no disc to walk on. Not yet sky tested (clear-night item 108)
- **Backlash handled in software**: every focuser move ends one way, set so
  the last travel pushes the SCT's mirror against gravity, going past by an
  overshoot that only has to exceed the slack; the backlash is measured on
  every sweep, and AUTO FOCUS says NOT NOW, and why, when focus cannot work
- **A focuser that cannot be sent somewhere by accident**: no move from a
  position that could not be read, none longer than a travel guard without a
  second press, every move checked for arrival, and a stop that nothing can
  overtake
- **CALIBRATE FOCUS** (`Ctrl`+click AUTO FOCUS): measures the knob's slack,
  how well a position repeats, and the focal-plane travel of one step, so the
  focus zone in steps, and keeps every run in `focus_calibration.ini`
- **Your exposure back after AUTO FOCUS**: a run at the target's standard
  exposure puts the exposure and gain you had at the press back however it
  ends, and shortens the standard before it starts when it would clip (not
  yet sky tested)
- **A focus temperature model that knows its evidence**: autofocus results,
  hand touch-ups, hand searches and keeper holds are trusted differently, and
  a slope drives the focus keeper only when it is plausible, precise and
  agreed by the other targets on the same tube (174.11)
- **REFINE that walks to focus** (198.6): when its probes slope steadily it
  steps that way in doubling steps until sharpness stops rising, sizes its
  search from tonight's baseline, learns from hand corrections, and goes back
  if the result is worse (`AutofocusWalkSteps`; not yet sky tested)
- **Exposure set by the planet**: auto-exposure meters the target, not the
  frame, within a per-planet exposure band, and an automatic display stretch
  makes short exposures easy to see without touching the data
- **Typed values on every camera control**, and capture quality gating
- **Seeing score, sharpness graph, histograms and clipping**
- **Quick-look stacker**: an aligned, quality-gated preview stack while you
  record, plus a one-button handoff to AutoStakkert
- **Atmospheric dispersion (ADC) advisor** using the Edlen 1966 model over the
  band of the filter actually fitted, plus an ADC alignment window

### Operating at night

- **Instrument-style interface**: a single palette defined as tokens and
  shared with the browser pages, custom-drawn buttons, lists and tabs, and
  restrained motion that can be switched off
- **Night vision across the whole interface** that emits red and nothing
  else, with a designed luminance ladder so warnings stay brighter than
  labels once colour is gone
- **Command palette** (Ctrl+K): type part of any command; anything that
  moves the telescope or focuser asks for Enter twice
- **Audio cues** for record start, stop and fault (off by default)
- **Display aids**: stretch with black and white points, single-channel view,
  RGB alignment, movable and rotatable reticles (crosshair, circle,
  collimation rings, framing box), and a five-second framing boost
- **Five-monitor workspace** with a one-monitor fallback, an audience share
  view, and an object panel backed by a knowledge database
- **Panels that dock together**: they snap like building blocks, move and
  resize as a group, fill a monitor with F11, or go into a dock window by
  drag and drop, and the layout is remembered
- **A main view where everything has one home** (phase 207.0): a tool row
  above the image for the view buttons and state chips, the image area for
  what is drawn on the image, and a dock below or beside it for the
  histogram, sharpness, frame counts, seeing and telemetry plots on a clock
  axis. The dock stays through an ROI change, and no reading appears twice
  (`docs/View-Layout-Contract.md`; not yet seen on the rig)
- **Readiness check** that stays silent when the rig is fine
- **Local AI assistant** (Ollama) given the help file and a live session
  snapshot: mount position, camera settings, capture format, display modes
  altering the image, seeing, focus and tonight's imaging windows
- **WebSocket telemetry and Browser mode** (once called Dash), a page in
  any web browser for remote monitoring,
  loopback-only by default, token-protected on a LAN
- **Session statistics** across every night's logs, capture records and
  pointing results
- **The rig model** (TOOLS > RIG MODEL): reads the whole `telemetry.db`
  read-only and says what it shows about this scope, term by term, with how
  many nights each figure rests on; every REPORT carries it as
  `rig_model.md` (205.0)
- **The Telemetry deck** (212.0): one window on the spare screen with the
  night's focus, temperature and air lanes, the sky dome and the mount as 3D
  panels, kept to a small CPU budget and slowed further while recording
- **Databases** (DB on the rail): the size of each database, a checked
  backup of `telemetry.db` to a drive or a share, an optional automatic
  backup (off by default) and a warning as the database grows (206.0; not
  yet tried on the rig)

### Testing without a telescope

- **Full device emulators** for the camera, mount and focuser: closed tracking
  loop, fault injection, defocus and sensor noise, hot pixels, a real star
  field, per-planet rendering at tonight's apparent size, a textured Moon, and
  a mount mode that reproduces the NexStar 8SE as measured on the real rig
- **Scenario runner**: `--scenario` drives the emulator build end to end and
  reports pass or fail, so most indoor checks are automated
- **Bench tests** gate every merge (`tests\run-tests.bat`), and a screenshot
  baseline catches any window that changes when a stage did not mean it to
- **Crash diagnostics** that name the exception and the stack at the throw

## Supported hardware

| Item | Status |
|---|---|
| ZWO ASI678MC (Sony IMX678, 3840x2160, 2.0 um, RGGB, USB 3) | Primary camera. Other ZWO ASI cameras use the same SDK path but are untested. Reading every figure from the camera, cooled cameras, long exposures and a guide camera are planned (phase 149) |
| ZWO EFW filter wheel | Planned (phase 149) |
| ZWO EAF | Supported through the ZWO EAF SDK |
| Celestron NexStar 8SE, StarSense hand control | Direct serial protocol, or ASCOM (CPWI preferred) |
| Celestron T-Adapter for 8" SCT (part #93644) | In the owner's imaging train, in place of the stock visual back. It changes where the camera sits, so the true focal length can differ slightly from the nominal 2032 mm; a plate solve measures it |
| Other ASCOM telescopes | Through the ASCOM path; tested against the ASCOM telescope simulator |
| ASTAP | Plate solving and mount sync |
| Ollama | Optional local assistant |

The design calculates a plate scale of 0.203 arcseconds per pixel for this
rig (2032 mm at f/10 with 2.0 um pixels). That is nominal: an SCT focuses by
moving its primary mirror, so the T-adapter and the camera's position change
the working focal length a little. Since 2026-12-14 the app sets the focal
length once for each imaging train (telescope, adapter, camera, Barlow or
reducer, ADC) from an earlier night's Jupiter recordings, by measuring the
planet's width against its known size, and then leaves it alone until the
train changes. It switches from 2032 mm only when the measurement rules 2032
out; the Dec 12 recordings gave 2,086 ± 62 mm, so 2032 stays. SETUP shows the
figure in use beside nominal and takes your own. A plate-solved scale
(`PlateScaleMeasuredArcsecPx`) still wins over both. PLANET LOCK's
corrections do not depend on any of it: its calibration measures how the
image moves in pixels.

## Status

**Alpha, and labelled by evidence.** The table below is generated by
`tools/feature_table.py` from [docs/PHASE-STATUS.md](docs/PHASE-STATUS.md)
(the only file that asserts status), the owner's sky confirmations and the
Help history, so a feature written and tried only in the emulator can never
read like one shown under a real sky. Nobody edits it by hand. In short,
after the nights of 2026-12-11/12 and 2026-12-17/18 (builds 3.3.192, 3.3.197 and 3.3.277):

- **Confirmed under the sky, in part (3 phases).** Nothing is fully
  sky-proven yet: every confirmation so far is partial.
  - *RUNS (182).* On Jupiter on 2026-12-12, 55 runs over five sequences,
    51 of them full 191 s runs at 640x480 16-bit, 215 fps, about 41,180
    frames each, with **0 dropped frames in every run**. PLANET LOCK held a
    median error of 1.2 to 2.5 arcseconds through run 32 of the last
    sequence, and the focus checks between runs kept focus.
  - *Jupiter's events (144).* Each run in the list is labelled with the
    Great Red Spot's minutes past the meridian, through a complete transit.
  - *USB telemetry (197).* It reported on 2026-12-06, but its layout is
    still messy.
- **Failed at the scope, being iterated (4 phases).**
  - *PLANET LOCK through the meridian (175).* The lock degraded and then
    dropped Jupiter as it neared 69 degrees, after 37 runs. On Saturn at
    57 degrees it could not center the planet, though it got closer than
    on 2026-12-06.
  - *LOCATE and pointing over time (176).* One LOCATE found Saturn while
    the planet was still off center, and two later attempts failed. A slew
    away and back missed Saturn.
  - *REFINE focus (198).* REFINE on Saturn left the owner with worse focus.
    The log says it refused and went back to its start, because auto
    exposure changed the light while it ran.
  - *The sky self-test (195).* It failed on 2026-12-06. Its fix is not yet
    tried under the sky.
- **The night of 2026-12-17/18 (build 3.3.277), no phase confirmed yet**
  ([results](docs/Sky-Night-2026-12-17-results.md)). 48 full-sensor 8-bit
  runs of 188 s, about 52,000 frames each, dropped **0 frames**, writing
  about 289 MB/s. The focus keeper held focus from 1:50 to 5:04 AM without
  moving the focuser, and PLANET LOCK held Jupiter from 12:16 to 5:09 AM,
  through its meridian at 69 degrees. It failed on Saturn, on Uranus near
  its meridian and on Jupiter after 5:09 AM; REFINE refused twice; HOME
  recorded no home. The fixes merged on 2026-12-19 (199.2, the fast
  altitude band, the pointing model's rates, AUTO FOCUS exposure) answer
  these and are not yet sky tested.
- **Seen at the scope on 2026-12-11/12, no phase confirmed.**
  - The readiness check (*Before you start*) flagged an aligned mount, and
    its Re-check button did nothing.
  - Plate solving on Procyon was very slow and did not seem to finish.
- **Earlier nights.** On 2026-11-07, on Saturn, rate guiding and the
  area-flux target finder worked. That night also found defects since
  fixed: a hot-pixel centroid lock, jogging that could lock the hand
  control, and a crash closing a FITS recording.
- **Measured on the real rig indoors:** the AutoStakkert handoff.
- **Emulator and bench tests only:** 58 phases, among them FITS output,
  ROI following, surface lock, Autorun, the derotation limit, the Moon map,
  the night plan, click to recentre, push-to and the reliability soak.
- **Written, untested:** 31 phases where the code exists but no gate
  (an emulator scenario, a bench gate, or a rig run) is recorded yet.
- **Unverified figures:** 76 constants in the code (backlash, exposure bands,
  focus zones, thresholds) are marked UNVERIFIED across 48 items of
  [docs/CLEAR-NIGHT-CHECKLIST.md](docs/CLEAR-NIGHT-CHECKLIST.md) and listed
  in [docs/UNVERIFIED.md](docs/UNVERIFIED.md). Only a clear night settles
  them.

**Iterating now:** PLANET LOCK on a fast altitude axis and at the meridian
(175), LOCATE and pointing (176), REFINE (198), HOME after a Quick Align made
before launch (199.2) and the sky self-test (195). Their fixes through
2026-12-19 are on master and wait for the next clear night.

**What is next** is in [docs/ROADMAP-Next.md](docs/ROADMAP-Next.md), *Next, in
order*: the next clear night for the fixes above, then by release: 3.5
planetary, 3.6 hardware (any ZWO camera, then QHY and Player One), 3.7
science, then 4.0, with deep sky (150) after 4.0 and the AI assistant (152)
last. Release 3.4, and the one part of its acceptance still open (an
unattended sky run), is in
[docs/Release-3.4-Readiness.md](docs/Release-3.4-Readiness.md).

Not built: deep-sky sequences, multi-star FWHM, a Bahtinov
focus aid, deep-sky annotation and stellar photometry. Polar alignment is
backlogged because the mount is alt-az with no wedge. Calibration frames are a
preview aid only; recordings stay raw. Full stacking is deliberately out of
scope, since AutoStakkert does it better. There is no installer or binary
download.

### Feature status, by evidence

Every phase, labelled by what has actually been shown: under a real sky, on
the real rig indoors, only in the emulator and bench tests, or not run at all.

<!-- feature-table:start -->
*Generated by `tools/feature_table.py` from `docs/PHASE-STATUS.md`, the owner's sky confirmations and the Help history. Do not edit by hand.*

| Status | Phases |
|---|---|
| Partly sky-proven | 3 |
| Failed on the sky | 4 |
| Rig-tested | 1 |
| Emulator-tested | 72 |
| Written, untested | 29 |
| Planned | 11 |

**NEW** means changed since the last sky night's build (3.3.197).

| Phase | Feature | Status | New | Evidence |
|---|---|---|---|---|
| 197 | USB telemetry: what is plugged in, where, and whether it causes trouble | Partly sky-proven |  | gated 1, written 1; confirmed at the scope 2026-12-06 |
| 182 | RUNS that know when to stop, started from GoTo | Partly sky-proven |  | gated 1, written 1; confirmed at the scope 2026-12-12 |
| 144 | Jupiter's events put to work | Partly sky-proven | NEW | written 2; confirmed at the scope 2026-12-12 |
| 198 | Focus, gain and exposure as one system: REFINE a focused planet, keep focus through a run | Failed on the sky | NEW | gated 6; failed at the scope 2026-12-11 |
| 195 | The sky self-test: one feature, all in an hour, or all night | Failed on the sky | NEW | gated 2; failed at the scope 2026-12-06 |
| 176 | GoTo that is still right two hours later (pointing over time) | Failed on the sky | NEW | written 10; failed at the scope 2026-12-11 |
| 175 | PLANET LOCK through the meridian (feed-forward sky rates) | Failed on the sky | NEW | written 4; failed at the scope 2026-12-12 |
| 77 | AutoStakkert handoff | Rig-tested |  | measured rig 1 |
| 231 | Feature blocks out of `RunApp` (architecture A1.2, backlog 1.11) | Emulator-tested | NEW | gated 1 |
| 220 | One checklist before REC (roadmap row 13 of the platform review) | Emulator-tested | NEW | gated 1 |
| 216 | The Moon map as the reference: where a frame is, its angle, a place held | Emulator-tested | NEW | gated 1 |
| 215 | Jupiter turning on the object panel, from the owner's own images, and the Red Spot's next event always on screen | Emulator-tested | NEW | gated 1 |
| 211 | PLANET LOCK holds the Moon, at the Moon's own rate | Emulator-tested | NEW | gated 2 |
| 209 | POINT SOLVE: the live frame, and an answer you can see | Emulator-tested | NEW | gated 2 |
| 208 | CHASE: the planet followed back after it leaves the frame, and LOCATE refined | Emulator-tested | NEW | gated 2 |
| 205 | The rig model: what telemetry.db says about this scope, fitted ahead of time | Emulator-tested | NEW | gated 1 |
| 204 | Flights overhead: live aircraft near the site, named | Emulator-tested | NEW | gated 1 |
| 203 | Each SER's record kept after the file is deleted | Emulator-tested | NEW | gated 7 |
| 202 | Keep the planet on the crop through the meridian | Emulator-tested | NEW | gated 2 |
| 201 | Where the scope points from north and level, and drift since Quick Align | Emulator-tested | NEW | gated 1 |
| 200 | RIG CHECK: the camera, EAF and mount moved and read back, no sky needed | Emulator-tested | NEW | gated 1 |
| 199 | HOME: back to where Quick Align left the mount, the way it came | Emulator-tested | NEW | gated 5 |
| 196 | One telemetry database every feature learns from, kept after the recordings are deleted | Emulator-tested | NEW | gated 3 |
| 194 | Focus by ear | Emulator-tested |  | gated 1 |
| 193 | The apparition ledger | Emulator-tested |  | gated 1 |
| 192 | WinJUPOS-ready packaging | Emulator-tested | NEW | gated 1, wired 1 |
| 191 | TIMING CHECK: the stamps measured against GPS | Emulator-tested |  | gated 1 |
| 190 | The transit planner | Emulator-tested | NEW | gated 2 |
| 189 | Thermal readiness | Emulator-tested | NEW | gated 2 |
| 188 | Seeing in arcseconds, and a shake detector | Emulator-tested | NEW | gated 3, written 1 |
| 187 | The collimation coach | Emulator-tested | NEW | gated 1, wired 1 |
| 186 | Retro-record: the last minutes kept in RAM | Emulator-tested | NEW | gated 1, written 2 |
| 185 | The Detail meter: finest detail per run, in arcseconds | Emulator-tested | NEW | gated 2, written 1 |
| 184 | No slew ends at the Sun, or passes it (Sun guard) | Emulator-tested | NEW | gated 3 |
| 183 | Stacking: the live stack finished, QUICK STACK, then multi-point | Emulator-tested | NEW | gated 4, written 4 |
| 181 | A tooltip on every control, from the Help | Emulator-tested |  | gated 1, written 6 |
| 180 | What is proven, by evidence: the generated feature table, and REPORT confirmations | Emulator-tested | NEW | gated 1, written 1 |
| 178 | One look, and nothing clipped (UI cleanup) | Emulator-tested |  | gated 1, written 5 |
| 174 | A focus history that learns | Emulator-tested | NEW | gated 1, written 5 |
| 163 | A night plan for planets and stars | Emulator-tested |  | gated 1, wired 1 |
| 162 | The Moon map: by quadrant and section, over many nights | Emulator-tested | NEW | gated 1, wired 6 |
| 157 | Reliability qualification | Emulator-tested | NEW | gated 3, written 5 |
| 154 | The hand-written network code | Emulator-tested |  | gated 1 |
| 148 | TIFF: 16-bit snapshot, sequence recording, SER to TIFF | Emulator-tested | NEW | gated 1, written 1 |
| 147 | Uncompressed AVI recording | Emulator-tested | NEW | gated 1, written 1 |
| 146 | The real camera's throughput, measured indoors | Emulator-tested | NEW | gated 1, written 1 |
| 141 | Galilean mutual events, the 2026-27 season | Emulator-tested | NEW | gated 1, written 3 |
| 132 | The instrument UI | Emulator-tested |  | gated 1, written 16 |
| 114 | Seeing-aware runs | Emulator-tested |  | gated 1 |
| 113 | Autorun | Emulator-tested |  | gated 1 |
| 112 | The camera controls review | Emulator-tested |  | gated 1 |
| 111 | The toolbar's two rows | Emulator-tested |  | gated 1 |
| 110 | Plate scale check on every solve | Emulator-tested |  | gated 1 |
| 109 | Surface lock | Emulator-tested |  | gated 1 |
| 108 | The derotation limit | Emulator-tested |  | gated 1 |
| 107 | ROI following | Emulator-tested |  | gated 1 |
| 106 | FITS output | Emulator-tested |  | measured bench 1, wired 1 |
| 105 | The recording timer that never counted | Emulator-tested |  | wired 1, written 1 |
| 104 | The share view's caption, on the audience screen | Emulator-tested |  | gated 1, wired 1, written 1 |
| 103 | The object panel's narrative left the window | Emulator-tested |  | gated 1, wired 1, written 1 |
| 102 | The two buttons wired to nothing | Emulator-tested |  | wired 1, written 1 |
| 101 | The saved panel open/closed state, applied | Emulator-tested |  | gated 1 |
| 101b | The restore that startup overrode | Emulator-tested |  | wired 1, written 1 |
| 100 | Docking deleted, exposure rails enforced | Emulator-tested |  | gated 1 |
| 99 | Dead code sweep | Emulator-tested |  | gated 1 |
| 98 | Camera panel review | Emulator-tested |  | gated 1 |
| 97 | Solar / lunar framing | Emulator-tested |  | gated 1 |
| 96 | Visual system that survives the dark | Emulator-tested |  | gated 2 |
| 94 | Real sky in the emulator | Emulator-tested |  | backlogged 2, gated 1 |
| 93 | Variable-rate slew, and the render pass | Emulator-tested |  | gated 1 |
| 92 | Object panel | Emulator-tested |  | gated 1 |
| 91 | Emulator field of view | Emulator-tested |  | measured bench 1 |
| 48 | Framing recall ("go to previous image") | Emulator-tested |  | gated 1, wired 1 |
| 47 | Click to recentre | Emulator-tested |  | gated 1 |
| 47b | Pixel position readout + directional rose | Emulator-tested |  | gated 1, written 1 |
| 46 | Connect / disconnect all hardware | Emulator-tested |  | gated 1, wired 1, written 1 |
| 42 | Five-monitor workspace | Emulator-tested |  | wired 1 |
| 36 | Sensor analysis / smart histogram | Emulator-tested |  | gated 1 |
| 35 | ADC alignment tool | Emulator-tested |  | gated 1 |
| 30 | Push-to assistant | Emulator-tested |  | gated 1, written 1 |
| 179 | Alpha now, Beta later (release plan) | Written, untested |  | written 1 |
| 177 | One executable: the tools inside RadukCapture.exe | Written, untested |  | written 1 |
| 173 | RUN DARKS | Written, untested |  | written 1 |
| 172 | A game controller, and the night's tracking fixes | Written, untested |  | written 1 |
| 171 | Report a problem to Claude, from the app | Written, untested |  | written 1 |
| 170 | Auto-exposure settles on its own path | Written, untested |  | written 1 |
| 169 | Manual focus, one behaviour from every control | Written, untested |  | written 2 |
| 168 | RGB ALIGN corrects the dispersion it computes | Written, untested |  | written 1 |
| 167 | Autofocus that a donut cannot fool | Written, untested |  | written 2 |
| 166 | The app first, Dash second | Written, untested |  | written 5 |
| 165 | The sky's weather without Leoben | Written, untested |  | written 3 |
| 161 | Focus that is safe, calibrated and stated with an error bar | Written, untested |  | written 11 |
| 159 | QHY cameras | Written, untested |  | written 1 |
| 156 | An unattended live-sky test run, handed to Claude Code | Written, untested |  | written 5 |
| 155 | Turning "unproven" into a number, and hygiene | Written, untested |  | written 3 |
| 153 | Taking the wiring out of main.cpp | Written, untested |  | written 4 |
| 151 | Airplane mode: no internet, ever | Written, untested |  | written 2 |
| 149 | Ready for any ZWO camera | Written, untested |  | written 2 |
| 145 | Autofocus in two stages | Written, untested |  | written 2 |
| 143 | Records good enough to submit | Written, untested |  | written 1 |
| 142 | Jupiter impact flashes through DeTeCt | Written, untested |  | written 1 |
| 140 | Exposure set by the planet, and a view bright enough to use | Written, untested |  | written 4 |
| 139 | Focus that respects backlash, and says when it can work | Written, untested |  | written 2 |
| 138 | Seeing forecast against the measured sky | Written, untested |  | written 1 |
| 137 | Jupiter events: the moons and the Red Spot | Written, untested |  | written 1 |
| 136 | Satellite elements as OMM | Written, untested |  | written 1 |
| 135 | Recording that survives the disk and the process | Written, untested |  | written 5 |
| 134 | Panels that dock together | Written, untested |  | written 7 |
| 133 | Field proof for the 2026-11-07 night | Written, untested |  | written 4 |
| 164 | Does the night choose the exposure? | Planned |  | - |
| 160 | Player One cameras | Planned |  | - |
| 158 | Focus through the night | Planned |  | - |
| 152 | The AI assistant, solved rather than benched | Planned |  | - |
| 150 | Deep sky and stars | Planned |  | - |
| 43 | Deep sky image annotation | Planned |  | - |
| 34 | Solar / lunar framing | Planned |  | - |
| 33 | Stellar photometry | Planned |  | - |
| 20 | Distribution / ASCOM support | Planned |  | - |
| 19 | Multi-session stats dashboard | Planned |  | - |
| 18 | AVI output | Planned |  | - |
<!-- feature-table:end -->

## Getting started from a fresh clone

### Prerequisites

- Windows 10 or 11, x64
- Visual Studio 2022 or later with the **Desktop development with C++**
  workload (MSVC, C++20, and the Windows SDK)
- CMake 3.21 or later (the one bundled with Visual Studio works)

The ZWO camera and EAF SDKs and SQLite are already in `external/`. Nothing
else needs downloading to build.

### Try it with no hardware

The emulator build simulates the camera, focuser and mount, so the whole
application runs on any Windows PC.

```bat
git clone https://github.com/RadukIRL/RadukCapture.git
cd RadukCapture
build_emulator.bat
launch_emulator.bat
```

Or by hand:

```bat
cmake -S . -B build_emu -DRADUK_EMULATOR=ON
cmake --build build_emu --config Release
build_emu\Release\RadukCapture.exe
```

On first launch, set your observing site (latitude, longitude, elevation)
so the ephemeris, sky map and satellite passes are right. Until then the
site is 0,0.

### Build for the real rig

```bat
launch_hardware.bat
```

`launch_hardware.bat` builds the hardware configuration and then starts it,
and will not start an exe whose build failed, so the scope never runs an exe
older than the code you pulled. By hand: `cmake -S . -B build` then
`cmake --build build --config Release`. Both builds show the same panels
([docs/Build-Parity.md](docs/Build-Parity.md)); if the app finds it was
built from an older commit than its checkout, the title bar says
`[OUT OF DATE - rebuild]`.

`build_all.bat` builds both configurations and fails loudly if either
breaks. Before connecting hardware, install ZWO's camera driver and the
USB-serial driver for your mount's hand control, and set `FilterName`,
`FilterLowNm` and `FilterHighNm` in `rig.ini` to the filter actually fitted.

### Where your files go

With `DataRoot` blank, captures, logs, profiles and the object knowledge
database live beside the executable (for example
`build_emu\Release\captures`). Set `DataRoot` in `rig.ini` to keep them on
another disk. Nothing in those folders is tracked by git.

### Optional companions

| Tool | Enables | Without it |
|---|---|---|
| [ASTAP](https://www.hnsky.org/astap.htm) with the D80 star database (the full-sensor field, about 0.12° high, is under even D80's rated 0.15°; smaller databases fare worse) | Plate solving and mount sync | Solves fail with a clear message |
| [Ollama](https://ollama.com) on `localhost:11434` | The local AI assistant | The chat panel reports no model |
| AutoStakkert! 4 | One-button handoff of a finished recording | The button reports it could not find it |

### Running the tests

```bat
tests\run-tests.bat
```

Bench tests need no hardware and exit non-zero on any failure. GitHub
Actions builds both configurations and runs them on every push and pull
request.

## Configuration

`rig.ini` sits next to the executable, is **not tracked by git**, and is the
only place your observing site is stored. It is created on first save and
defaults to latitude and longitude 0,0 until you set it (the app can also
auto-detect, and will refuse to overwrite a site you entered by hand).

```ini
[Rig]
; Where the app keeps captures, logs, profiles and data. Leave it
; blank and it resolves itself: an existing D:\RadukCapture is kept
; so the original rig needs no edit, otherwise it sits beside the
; executable. Set it to put the tree on the disk you want.
DataRoot=
; Pin an ASCOM telescope driver by ProgID and skip discovery.
; Empty discovers, preferring CPWI. Set it to
; ASCOM.Simulator.Telescope to exercise the ASCOM path with no
; mount attached, which discovery will not do on its own.
AscomProgId=
SiteLatDeg=0.0
SiteLonDeg=0.0
SiteElevationM=0.0
PlateScaleArcsecPx=0.203
GuideRateArcsecPerSec=7.5
; The filter physically fitted to the camera. Not detectable --
; the dispersion model computes across this band, so a wrong
; value moves the ADC figure by up to 4x.
FilterName=UV/IR cut
FilterLowNm=400
FilterHighNm=700
```

Full key reference, panel-by-panel documentation and a first-night
walkthrough are in [RadukCapture-Help.md](RadukCapture-Help.md), which the
app also loads as reference context for the AI assistant.

## Documentation

- **[Wiki](https://github.com/RadukIRL/RadukCapture/wiki)**: architecture,
  threading, the capture pipeline, every subsystem, and why each is built the
  way it is. Source lives in [`wiki/`](wiki) and is published with
  `wiki\publish-wiki.bat` (or `wiki/publish-wiki.sh` under bash).
- [docs/PRD.md](docs/PRD.md): the product requirements, what RadukCapture
  becomes across planetary, NEO and deep-sky imaging and the Public
  Observatory.
- [docs/ARCHITECTURE-PLAN.md](docs/ARCHITECTURE-PLAN.md): how the code
  evolves toward the PRD without breaking the capture engine: the engine's
  contract, the target module boundaries, and the staged migration.
- [docs/BACKLOG.md](docs/BACKLOG.md): the prioritized development backlog,
  the PRD's work ranked into phases with dependencies, hardware gates and
  acceptance criteria.
- [docs/UI-UX-Spec.md](docs/UI-UX-Spec.md): the UI/UX design specification,
  the screen layouts and flows for Operator Studio, Planetary Imaging, the NEO
  Observatory, Deep Sky and the Public Observatory.
- [docs/HARDWARE-LIMITS.md](docs/HARDWARE-LIMITS.md): the limits found in
  the 8SE mount, its hand control, the EAF and the ASI678MC, how each was
  measured, and what the app does about it, for other owners and the makers.
- [RadukCapture-Help.md](RadukCapture-Help.md): operator reference and
  first-night walkthrough.
- [RadukCapture-Architecture.md](RadukCapture-Architecture.md): how it is
  built, what has been done, and what is planned.
- [docs/](docs): phase plans, code and security reviews, tracking findings,
  and the clear-night checklist.
- [gallery/](gallery): images captured with RadukCapture under the sky.

## Keywords

Planetary imaging software, lucky imaging capture, astrophotography capture
software for Windows, ZWO ASI678MC capture, Sony IMX678 planetary camera,
ZWO ASI SDK C++ example, ZWO EAF autofocus, Celestron NexStar 8SE control,
StarSense, ASCOM telescope control, SER video recorder, FITS cube, WinJUPOS,
AutoStakkert, ASTAP plate solving, satellite tracking telescope, ISS imaging,
SGP4, JPL Horizons, near-Earth asteroid tracking, lunar mosaic, atmospheric
dispersion corrector, Win32, Direct2D, Direct3D 11.

## License

Copyright 2026 Kenneth C Wood Jr. Licensed under PolyForm Noncommercial 1.0.0;
see [LICENSE](LICENSE).

The ZWO SDKs under `external/` remain the property of Suzhou ZWO Co., Ltd.
under their own terms. Barlow Condensed and Space Mono are bundled under the
SIL Open Font License 1.1; their notices are in [assets/fonts](assets/fonts).
