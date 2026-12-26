# Configuration Reference

Two configuration systems. `rig.ini` describes **the rig** — one per
installation, never committed. Target profiles describe **a target** — eight
built-ins, versioned in the repository.

Both use `GetPrivateProfileString` / `WritePrivateProfileString`, the Win32
INI API, so both are hand-editable.

---

## `rig.ini`

Sits next to the executable. **Not tracked by git**, and the only place your
real observing site is stored. Created on first save. A singleton loaded on
first access:

```cpp
static RigConfig& Get() {
    static RigConfig cfg = LoadFromDisk();
    return cfg;
}
```

### Minimal working file

```ini
[Rig]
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

### Full key reference

#### Site

| Key | Meaning |
|-----|---------|
| `SiteLatDeg` / `SiteLonDeg` | Observing site, +N and +E. Auto-detected if absent |
| `SiteElevationM` | Metres above sea level. **Sets the [ADC](Advisors#atmospheric-dispersion-advisor) pressure model** |
| `SiteSource` | `manual`, `windows`, `gps`, or `mount`. **A `manual` site is never overwritten by an automatic one** |

> **`siteValid` is tracked separately from the coordinates, and that is not
> redundancy.** 0,0 is both the default *and* a legal coordinate — a real
> spot in the Gulf of Guinea. So the two were indistinguishable, an absent
> `rig.ini` looked exactly like a deliberate site on the equator, and a
> wrong site was pushed to the mount in silence.

#### Optics and guiding

| Key | Default | Meaning |
|-----|---------|---------|
| `PlateScaleArcsecPx` | 0.203 | **Nominal** image scale. Seeds overlays and the ASTAP FOV hint. **The correction loop never uses it** — see [Tracking](Tracking-and-Guiding) |
| `GuideRateArcsecPerSec` | 7.5 | Assumed guide rate. Calibration **measures** the real one and warns if they disagree by more than 2× |
| `DataRoot` | *(empty)* | Where the application keeps its own tree: captures, logs, profiles, data, and the crash log. Empty resolves at runtime, and the order is deliberate: an existing `D:\RadukCapture` is kept so the rig this was written on needs no edit and nothing moves, and only a machine that has no such directory falls back to the executable's own folder. Resolved once by [`src/core/Paths.h`](https://github.com/RadukIRL/RadukCapture/blob/master/src/core/Paths.h) |
| `TelemetryDir` | *(empty)* | Where `telemetry.db` lives, the database every recording, drop ledger, hourly seeing and RUNS baseline goes into and that is kept forever (phase 196). Empty means `<DataRoot>\telemetry`. Point it at a big local drive; a network folder is refused (SQLite can corrupt over a share) and rows then wait in `<DataRoot>\telemetry\spool`. The daily backup goes to `<DataRoot>\telemetry\backup`. The emulator never writes it |
| `AscomProgId` | *(empty)* | Pin an ASCOM telescope driver by ProgID, skipping discovery. Empty discovers and prefers CPWI. Discovery refuses the simulators on purpose, so an unattended start cannot silently point at a pretend mount; naming one here is how the generic ASCOM path gets exercised indoors. Also the way to reach a driver this rig refuses by default, such as `ASCOM.DeviceHub.Telescope` to share the mount with PHD2, or `ASCOM.ASIMount.Telescope` on a rig that has one |
| `MountPort` | *(empty)* | Pin a COM port. Empty means auto-detect; a stale value falls back to auto-detect rather than failing |
| `DewHeaterPort` | *(empty)* | Pin the Celestron Smart DewHeater Controller 2x's COM port. Empty means the USB serial port with its USB id (15A2:A50F); a pinned port that does not answer as a 2x is skipped. No other port is ever probed |
| `HeaterControllerOn` | *(empty)* | Where the dew heater controller is mounted tonight: `tube` (the front of the tube, which adds weight to the altitude axis) or `tripod`. Only recorded: the startup log and the `[LIMITS]` summary name it beside the measured stick-slip, azimuth creep and azimuth lag, so nights can be compared by mounting. Empty logs "not recorded" |
| `DewHeater1Name` / `DewHeater2Name` | `RING` / `CAMERA` | What is plugged into each of the dew heater's ports. Labels the DEW tab, the TEMP lane and the log, and names the telemetry sensor (`dew_heater_ring`) |
| `WsToken` | *(generated)* | The [dashboard's](Telemetry-and-Dashboard) access token: 64 hex characters, made on first launch. Under 32 hex characters and the server admits nobody. Delete it to get a new one |
| `WsLan` | 0 | `1` = bind `0.0.0.0` instead of loopback. Same as `RADUK_WS_LAN=1`; either turns it on |
| `WsLanOpen` | 0 | `1` = a peer on a **private** address (10/8, 172.16/12, 192.168/16, 169.254/16) is admitted without the token. Needs `WsLan`. Loopback and public peers still need it -- `ws::PeerExemptFromToken` is the whole rule. The owner's decision for a trusted home network, 2026-10-25 |
| `LeobenUrl` | *(empty)* | `http://host:port` of Leoben, the source of [weather and sky conditions](Telemetry-and-Dashboard#weather-from-leoben). Empty = off. https, paths and users are refused |
| `LeobenToken` | *(empty)* | Leoben's `LEOBEN_API_TOKEN`, sent as `Authorization: Bearer`. Never logged |
| `FlightSource` | internet | Phase 204.0: where live aircraft come from. `internet` = adsb.fi's open data (through `Offline`), `receiver` = a local ADS-B receiver, `off`. Never Leoben. Shown as `FLIGHTS` on the status strip, green while it answers, red while it does not |
| `FlightReceiverUrl` | *(empty)* | `http://host:port/path` of a local receiver's `aircraft.json`, for `FlightSource=receiver` |
| `FlightRadiusKm` | 40 | The circle round the site whose aircraft are kept, 1 to 400 km |
| `FlightWarn` | 1 | Phase 204.4: a countdown on the notification bar before an aircraft crosses the camera's field, with a cue when `AudioCues=1`; 0 = off |
| `SolveExposureMs` | 2000 | Phase 209.1: POINT SOLVE (and SOLVE TO ALIGN) takes its own frame on the full sensor, 8-bit, at this exposure, then puts the frame size, bit depth, exposure, gain and AE back before solving it. Guiding is held for the shot. `0` = off: the live frame is solved as it is. Up to 30000 |
| `SolveGain` | 350 | The gain of that frame. Clamped to what the camera allows |

#### Filter — the one that silently changes a number

| Key | Meaning |
|-----|---------|
| `FilterName` | One of the presets, or your own label |
| `NameConvention` | `off` (default), `WinJUPOS` or `PVOL`. Phase 192.1: a finished Light is named the convention's way from the run's UT midpoint and gets a `_winjupos.txt` sidecar (midpoint, span, central meridians, derotation need). Takes the place of `WinJuposNames`' stamp. PVOL for Jupiter only |
| `PackageRename` | `1` (default) renames to the convention's name; `0` keeps the plain name, with the convention's name in the sidecar |
| `ObserverCode` | The name's observer field. Empty: left out |
| `FilterLowNm` / `FilterHighNm` | Band edges in nm. **These are what the ADC model actually uses** |

Edit the edges directly for a filter that is not a preset — the SETUP picker
will then show blank rather than overwrite them.

> **Both edges are reset to the UV/IR cut default** if either falls outside
> 300–1200 nm, or the band is narrower than 10 nm, because a nonsense band
> would push the Edlen model outside its domain and return an
> authoritative-looking meaningless figure.

#### Mount geometry

| Key | Default | Meaning |
|-----|---------|---------|
| `WrapLimitDeg` | 360 | Cumulative azimuth travel before the [cord-wrap warning](Mount-Control#cord-wrap) |
| `KeepOutStartDeg` / `KeepOutEndDeg` | 0 / 0 | Obstruction sector, **clockwise from start to end**. Equal values = none |
| `ObserverBearingDeg` | −1 | Mount → observer, degrees true. Used by the [align helper](Mount-Control#align-helper). `−1` means unasked; **0 is a legal bearing** (due north) |

> Equal keep-out values mean no arc, which is the default: most sites do not
> need one, and **an accidental sector would be worse than none.**

#### Behaviour switches

| Key | Default | Meaning |
|-----|---------|---------|
| `ShowAlignHelper` | 1 | `0` suppresses the align helper (set by "Don't show again") |
| `ShowReadinessCheck` | 1 | `0` suppresses the [readiness dialog](Advisors#readiness-check); the log line and the READY button remain |
| `NightVision` | 0 | `1` restores [night vision](Rendering-and-UI#night-vision-n) at launch |
| `TempUnit` | F | Every temperature on screen and in Browser mode: `F` (Fahrenheit) or `C` (Celsius). Set by Settings (PREFS on the rail); logs and recorded data stay in Celsius |
| `CacheStopPct` | 95 | The recording cache safety stop (phase 210.0): a recording stops, and writes every frame still in memory to disk, when its RAM write buffer is this full, in percent. 50 to 100; anything outside is held to that range and a value that is not a number reads as 95, so the file cannot turn it off. Set by Settings (PREFS on the rail), in 5% steps |
| `SlewFrame` | Full | The frame after a GoTo to a planet (phase 217.0): `Full` opens the whole sensor and narrows to the profile's frame on the planet once PLANET LOCK locks; `ProfileROI` sets the profile's frame straight away. Anything else reads as `Full`. Set by Settings (PREFS on the rail) |
| `AdvisoryEnabled` | 0 | `1` turns on [occasional AI advice](Advisors#advisory-loop) (`W`) |
| `AdvisoryIntervalS` | 180 | Seconds between advice checks, 30–3600 |
| `AutoStackOnStop` | 0 | Hand each finished recording to [AutoStakkert](Image-Analysis#autostakkert-handoff) automatically |
| `AutoStakkertPath` | *(empty)* | Blank probes the usual places |

#### Last session state (Phase 88)

| Key | Meaning |
|-----|---------|
| `LastRoiWidth` / `LastRoiHeight` / `LastBitDepth` | Capture format to restore at launch |
| `LastGain` / `LastExposureMs` / `LastGamma` / `LastWbRed` / `LastWbBlue` / `LastUsb` | Camera state to restore |

> **Why these exist.** Startup used to write hardcoded values over whatever
> the rig was last doing — gain 100, 8 ms, full frame, 8-bit. A night's
> tuning survived only if it had been saved into a profile first, and **the
> capture format did not survive at all.**

`-1` / `0` means "never stored", and then the old defaults apply, so a first
run and an upgrade both behave as before. `HasLastCamera()` and
`HasLastFormat()` test this.

**Each value is validated and ignored individually** if out of range, rather
than discarding the whole stored session — so one bad number does not reset
everything.

**This is not the same as a profile.** The session is where you left off; a
profile is a named set of settings for a target that you choose to load.

### Keys added in phases 134 to 145

The full list, with every key, is the help file's
[rig.ini reference](https://github.com/RadukIRL/RadukCapture/blob/master/RadukCapture-Help.md#rigini-reference).

| Key | Default | Meaning |
|-----|---------|---------|
| `CaptureFormat` | `ser` | `ser`, `fits` or `avi`, as CAPTURE's Format dropdown leaves it |
| `StillMode` | `raw` | `raw` or `rgb`, the data TAKE TIFF writes |
| `PanelSnap` | `1` | Panels snap together and to the screen edges (134); Shift does it per drag |
| `DashboardAppWindow` | `1` | The dashboard opens as an app window; `0` uses the default browser |
| `FocuserBacklashSteps` | `-1` | The focuser's backlash; `-1` uses the EAF's own figure, else 200 (139) |
| `FocuserOneSidedMoves` | `1` | Every focuser move ends travelling one way by at least the backlash (139) |
| `SeeingMode` | `planet` | Seeing in arcseconds from the target's motion (`planet`) or a printed two-hole DIMM mask (`dimm`) (188.1) |
| `DimmHoleMm` / `DimmSeparationMm` | `0` / `0` | The DIMM mask's hole diameter and centre spacing, mm (188.1) |
| `RetroSeconds` | `0` | Seconds of every frame kept in RAM for retro-record, `Ctrl+Shift+K` saves them; 0 is off (186.1) |
| `RetroRamPercent` | `25` | The most of the free RAM retro-record may take, percent (186.1) |
| `CentralObstruction` | `0.34` | Obstruction as a fraction of the aperture's diameter, for CALIBRATE FOCUS (161.3) |
| `FocuserOvershootSteps` | `-1` | How far a one-sided move goes past before coming back; `-1` is three times the backlash figure, at least 1500 (161.2) |
| `FocuserMaxTravelSteps` | `12000` | The furthest one focuser command may travel; a longer one is refused, and GO TO asks twice. `0` off (161.0a) |
| `CollimateDefocusSteps` | `400` | How far COLLIMATE takes the focuser out from the last autofocus so a star is a ring; it goes back when the tool stops (187.1) |
| `FocuserFinalDirection` | `out` | `out` (rising numbers) or `in`; set so the last travel pushes the SCT's primary toward the corrector (145) |
| `AutofocusFineStage` | `1` | The edge-contrast fine pass after the coarse sweep, and alone on the Moon (145) |
| `AutofocusChannel` | `luminance` | What the fine pass scores: `luminance` or `green` (the two green Bayer sites) (161.5b) |
| `AutofocusMode` | `refine` | What AUTO FOCUS does: `refine` takes probes one focus zone apart around a planet already in focus and moves only when the fit calls for it, and the in-run keeper makes micro moves during RUNS; `sweep` is the old coarse-and-fine sweep. Not yet sky tested (198) |
| `AutofocusRefineFit` | `parabola` | How REFINE turns its probes into a position: `parabola` is the weighted parabola through 1/score (198); `asymmetric` takes 7 probes and fits the asymmetric Lorentzian with a floor that the sweep's fine pass uses. Off by default until a night compares them, clear-night item 82 (2026-12-13) |
| `AutofocusWalkSteps` | `8000` | How far REFINE may walk from where it began when its probes slope steadily with no peak, or it starts far from tonight's baseline (phase 198.6). `0` never walks: REFINE refuses as before. Clear-night item 161 (2026-12-20) |
| `AutofocusFineBatches` | `4` | The sweep's fine pass takes each point's frames in this many batches spread over time, and its error from the scatter between them; `1` is one burst (2026-12-13) |
| `AutofocusFineBatchGapMs` | `250` | The wait between those batches, ms (2026-12-13) |
| `AutofocusVerifyAlways` | `0` | `1`: after every sweep, re-measure the start and the result under the same sky and keep the better, not only when the result reads under 90% of the start (2026-12-13) |
| `FocuserRepeatSteps` | `-1` | How well the focuser returns to a step, 1 sigma, for the mechanical part of autofocus's error. `-1`: not measured (2026-12-13) |
| `AutofocusExposure` | `standard` | What exposure AUTO FOCUS focuses at: `standard` sets the target's standard exposure and gain on the seven planets and the Moon and holds it for the run (any other target settles AE first); `auto` settles AE first on every target. With `standard`, the standard is shortened when the frames on screen say it would clip, checked for clipping once it is on, and your own exposure and gain go back when focus ends (2026-12-19). Not yet sky tested (items 96, 139) |
| `AltAzModel` | `1` | `1` runs the multi-point alt-az pointing model: an ALIGN adds a model point instead of syncing the hand control, and PLANET LOCK takes its base rates from the corrected position. `0` makes every ALIGN a hand-control sync. Every ALIGN is stamped in `telemetry.db` either way (2026-12-19). Not yet sky tested |
| `PointingModelMaxRmsArcmin` | `10` | Over this rms the pointing model is held back (GoTos use the hand control) and the next ALIGN starts it again, archiving the old points as `data\pointing_model_<date>.csv` (phase 218.0). Not yet sky tested (item 169) |
| `LockAltCatchup` | `1` | PLANET LOCK adds the altitude motor's measured shortfall (its own reading against the command, every 2 s) to the altitude command, up to the axis's rate and 8 "/s, and keeps the calibration when a lock is lost that way; `0` is the law before (phase 218.0). Not yet sky tested (item 166) |
| `LockAltPreloadMs` | `1500` | Before PLANET LOCK's setup measurement, the altitude axis turns 10 "/s faster for this long the way it is turning, to load its gears; `0` turns it off (phase 218.0) |
| `LockAltSlackTakeUpAs` | `0` | Arcseconds the altitude motor is driven the new way, at 30 "/s, when the sky model says the axis reverses during a lock, to cross the gears' slack at once; `0` (the default) is off, at most 120. Set it near your slack (20 to start); more than the slack pushes the planet off by the difference (phase 218.0). Not yet sky tested (item 167) |
| `FocusPresets` | (empty) | Overrides of those standard figures, `name:ms:gain` comma separated, e.g. `Jupiter:6:320,Saturn:14:350`; each is held inside the target's range. `Star:ms:gain` covers every star profile. Empty: the built-in figures in the Help's Autofocus Routine (2026-12-12) |
| `FocusZoneSteps` | `0` | The critical focus zone in focuser steps; `0` takes it from CALIBRATE FOCUS, else estimates it from the focal ratio and the EAF's step size (198) |
| `GrsLonSys2` / `GrsEpoch` / `GrsDriftDegPerMonth` | `91` / `2026-06-01` / `1.75` | The Red Spot's System II longitude, its date, and its drift a month (137) |
| `AutorunPrimeDeferMin` | `30` | On Jupiter, how long `[RUNS]` puts a due focus sweep off for the Red Spot or a moon (144) |
| `TimeServer` | `pool.ntp.org` | The NTP server for the clock check (141); `host:port` names a port other than 123 |
| `LeobenUrl` / `LeobenToken` | empty | Weather, and the seeing forecast, from Leoben on the home network |
| `ArchiveFolder` | empty | A folder on the slow drive; finished recordings move there from the capture folder, verified before the original is deleted. Empty is off (183.7) |
| `ArchiveKeep` | `all` | `all` keeps every raw frame; `best N` (1 to 90) keeps the best N% of each SER plus a 16-bit stack (183.7) |
| `ArchiveAfterMinutes` | `30` | How old a recording must be before it moves (183.7) |
| `QuickStackPercent` | `25` | The share of frames PLAY's QUICK STACK keeps, 1 to 100 (183.2b) |
| `FactWording` | `1` | The object panel's facts (214.0): `1` lets the local AI choose and word each one, checked against its source; `0` shows the knowledge base's words only |
| `FactModel` | `llama3.2:3b` | The Ollama model that words them, on this PC (the assistant's server, localhost:11434) |
| `FactThreads` | `2` | The CPU threads the model may use for them, 1 to 16 |
| `FactRotateMinutes` | `0` | `0` changes the fact with the screen rotation (`ScreenRotateMinutes`, or every 15 minutes if that is off); a number changes it on its own timer |

### Databases (phase 206.0, section `[Databases]`)

Written by the DB window; edit only with the app closed.

| Key | Default | Meaning |
|-----|---------|---------|
| `Destination` | empty | The folder backups go to (a drive or `\\PC\share`); they land in `RadukCaptureBackups` inside it |
| `AutoBackup` | `0` | `1` backs up on its own (at most every `AutoEveryHours`, never while recording, only when the destination answers) |
| `AutoEveryHours` | `24` | How often auto backup may run |
| `WarnGb` | `25` | The size, in GB, the growing databases are warned at (80% of it shows in the window) |
| `Keep` | `5` | Backups kept at the destination; `0` keeps all |
| `LastBackupUtcMs`, `LastBackupBytes`, `LastBackupFile`, `LastTryUtcMs`, `LastResult` | | The last good backup and the last try, kept by the app |

### LOCATE, CHASE and the lock's offset (phase 208, section `[Rig]`)

| Key | Default | Meaning |
|-----|---------|---------|
| `LocateMaxDeg` | `1.0` | How far LOCATE searches round a GoTo's target, degrees on each axis |
| `LocateTimeLimitSec` | `900` | LOCATE's (and a chase's) time limit; it ends back at the starting point |
| `LocateSettleSec` | `1.0` | The settle after each step before it looks |
| `LocateReturnHome` | `point` | Back to the starting point, to look there, after every look (the owner's choice, 2026-12-20); `ring` only between rings; `off` never (208.0) |
| `ChaseMaxAgeSec` | `900` | How long after the planet left the frame LOCATE still chases it rather than searching round the target (208.0) |
| `ChaseMaxDeg` | `1.5` | How far a chase goes from where the planet was last seen, degrees (208.0) |
| `ChaseFallTauSec` | `3` | How fast an altitude runaway is taken to slow once the motor stops, seconds (208.0) |
| `GoToLockOffset` | `1` | `1` aims each GoTo, and LOCATE's centre, by the last centred lock's offset (the hand control against the sky) when the alt-az model is not applied; `0` off (208.1) |
| `GoToLockOffsetMaxMin` | `45` | How old that offset may be, minutes (208.1) |

### The imaging train (phase 149.0)

The plate scale is derived, not typed: 206.264806 x the camera's pixel size in
µm ÷ (`FocalLengthMm` x `FocalReducer`). A measured figure in
`PlateScaleMeasuredArcsecPx` overrides it. `PlateScaleArcsecPx` is still
written, so the figure in use can be read, but it is no longer read back. The
camera that last connected is remembered (`CameraName`, `CameraWidth`,
`CameraHeight`, `CameraPixelUm`, `CameraColor`), so the full-sensor size and
the names in files follow it. `TelescopeName` names the telescope.

`FocalLengthMm` is the telescope's nominal figure (2032 mm for an 8" SCT). The
spacing behind the scope changes the real one: on the owner's rig a Celestron
T-Adapter for 8" SCT (part #93644) replaces the stock visual back. Leave
`FocalLengthMm` at 2032 and put a solved figure in
`PlateScaleMeasuredArcsecPx`, because the solve measures the whole train as it
stands, and because an SCT's focal length also moves with focus. Typing a
guessed focal length gains nothing over the nominal one.

**Set once per train (2026-12-14).** The focal length in use is your own
figure if you gave one, else the one set for this train, else nominal. The
train is `TelescopeName`, `TrainOptics` (the adapter and anything else
between scope and camera, default `Celestron T-adapter`), the camera and
its pixel size, `FocalReducer` and `ADCFitted`. With nothing set for the
train, the app measures Jupiter's width in the newest earlier night's
recordings made with it and uses that figure only when it rules nominal out
by more than two of its uncertainties. The decision is written once and then
left alone until the train changes or you press **Measure again** in SETUP.

| Key | Meaning |
|-----|---------|
| `TrainOptics` | What sits between the telescope and the camera besides a reducer, Barlow or ADC. Part of the train. |
| `FocalLengthOverrideMm` | Your own focal length in mm; wins over everything. 0 = none. |
| `FocalLengthSetTrain` | The train the focal length was set for. Written by the app. |
| `FocalLengthSetAdopted` | 1 when the measured figure is in use, 0 when nominal was kept. Written by the app. |
| `FocalLengthSetMeasuredMm` / `FocalLengthSetSigmaMm` | What was measured, with its uncertainty; 0 when nothing could be. Written by the app. |
| `FocalLengthSetWhen` / `FocalLengthSetFrom` | The recordings it came from. Written by the app. |

### The three values that bias results and cannot be detected

Since Phase 77 these report themselves rather than sitting silent:

| Key | Getting it wrong costs |
|-----|------------------------|
| `SiteLatDeg` / `SiteLonDeg` | Alt/az maths, the sky map, and GoTo, entirely |
| `SiteElevationM` | ~10% high at sea level, ~15% low on a mountain, on every ADC figure |
| `FilterLowNm` / `FilterHighNm` | Up to **4×** on every ADC figure, in the direction that under-warns |

---

## Target profiles

`profiles/*.ini`, eight built-ins. Written with defaults on first launch if
absent.

`jupiter.ini`, `saturn.ini`, `mars.ini`, `venus.ini`, `moon.ini`,
`dso.ini`, `star.ini`, `planet_focus.ini`

### Format

```ini
[profile]
name=Jupiter
format_version=2
[camera]
gain=100
exposure_ms=8.0000
gamma=50
wb_red=52
wb_blue=47
usb_bandwidth=80
high_speed=true
[roi]
width=1280
height=960
binning=1
pixel_format=raw8
[focuser]
position=150000
step_coarse=100
step_fine=10
[mount]
tracking_mode=alt_az
slew_rate=9
goto_target=
[capture]
format=SER
limit_type=frames
limit_value=3000
file_prefix=Jupiter_
[notes]
text=
```

**Profile format version 2 (phase 149.0b).** The pixel format is written by name
(`raw8`, `raw16`, `rgb24`, `y8`) under `format_version=2`. Older files with no
version carry ZWO's integer in `img_type` (0 RAW8, 1 RGB24, 2 RAW16, 3 Y8). They
still load, and are rewritten at version 2 the next time the profile is saved.

A profile is everything the rig should be for one target: camera settings,
resolution, bit depth, focus position, focus step sizes, tracking mode, file
prefix, and capture limit.

### Loading

**Automatically.** Picking an object on the sky map, in the GoTo panel, or in
the object info panel loads the matching profile **before the slew starts**,
so the camera is ready when the mount arrives.

Matching is by name: `Jupiter` finds the Jupiter profile; anything starting
`M` plus a digit finds `DSO`; `Moon` finds `Moon`. **No match leaves the
current settings alone and says so in the log** — it does not fall back to a
default, which would silently reconfigure the camera for the wrong target.

**By hand.** Pick it under Target in the CAPTURE section and press `LOAD`.

Either way it applies the camera settings, drives the focuser to the
profile's focus position, sets the tracking mode, sets resolution and bit
depth, fills in prefix and capture limit — **and the panel updates to
match**, so what you see is what the camera is doing.

### Resolution: who wins

Three things can set resolution, and the last to act wins:

| Action | Effect |
|--------|--------|
| Startup | Full sensor, 8-bit — **always**, whatever the active profile says |
| Loading a profile | The profile's resolution and bit depth |
| A toolbar button | What you pressed, overriding either |

So the app always opens at the widest field, a target selection narrows it to
what that target wants, and `FULL` is always one press away.

**Loading a profile does not move the ROI on the sensor.** A profile says how
wide to read, not where to point; the mount and the tracker decide that.

### Saving

`SAVE` records the **live** rig, not the stored profile: actual gain,
exposure, gamma, white balance, USB bandwidth, resolution and bit depth, the
focuser's actual position, and prefix and limit as they stand in the boxes.

> **A caveat about the shipped profiles.** Because `SAVE` records the live
> resolution, and because the emulator used to force 1280×960 regardless of
> what was asked, **five of the eight profiles on disk — Jupiter, Saturn,
> Mars, Venus and Moon — hold 1280×960** rather than the 640×480 (or
> 1920×1080 for Moon) their defaults intend. That did nothing before,
> because loading a profile ignored resolution. **It does something now.**
>
> If you want Jupiter back at 640×480 for the frame rate: load it, press
> `640`, press `SAVE`.

### The EDIT modal

Eleven fields: Name, Gain, Exposure ms, Gamma, WB Red, WB Blue, USB BW%,
Focus Position, Limit Frames, File Prefix, Notes. Values are clamped to the
hardware rails on save, then `Save()` + `LoadAll()` + combo refresh.

Two safety mechanics in that dialog
([`src/main.cpp:1614`](https://github.com/RadukIRL/RadukCapture/blob/master/src/main.cpp#L1614)):
`SetWindowSubclass` + `IsDialogMessageW` rather than a hand-rolled message
loop, which never received `WM_COMMAND` and froze; and **both the main
window and the panel** are `EnableWindow(FALSE)` for the modal duration,
because otherwise the panel forwards arrow keys and **jogs the mount while
the dialog is open**.

### Focus steps

`+` / `-` move by the profile's **fine** step, `[` / `]` by its **coarse**
step — 10 and 100 by default. Phase 85 was the first time these reached the
keys at all.

### Hardware rails

Every value is clamped to these on load and save:

| Control | Range |
|---------|-------|
| Gain | 0 – 570 |
| Exposure | 0.032 ms – 2,000,000 ms |
| Gamma | 1 – 100 |
| WB Red / WB Blue | 0 – 100 |
| USB bandwidth | 40 – 100 |
| EAF position | 0 – 600,000 |

`GAIN_HCG_THRESHOLD = 182` also lives here, so the
[auto-exposure HCG floor](Advisors#auto-exposure-assistant) and the profile
defaults cannot disagree.

---

## Environment variables

| Variable | Effect |
|----------|--------|
| `RADUK_WS_LAN=1` | Expose the [telemetry server](Telemetry-and-Dashboard) on the LAN instead of loopback -- the same as `WsLan=1` in `rig.ini`. The command set can slew the mount; every connection needs `WsToken` unless `WsLanOpen=1` exempts private-network peers. Never port-forwarded |
| `RADUK_EMU_*` | Emulator simulation switches — see [Emulator and Testing](Emulator-and-Testing) |

---

## Paths

| Path | Contents |
|------|----------|
| `rig.ini` (beside the exe) | Rig configuration. **Untracked** |
| `profiles/*.ini` | Target profiles |
| `D:\RadukCapture\captures` | SER files, `_quality.txt`, PNG snapshots, `session_log.txt` |
| `D:\RadukCapture\logs` | `session_<timestamp>.log` |
| `raduk_log.txt` | Crash-safe application log |
| `data/pointing_model.csv` | [Pointing model](Sky-GoTo-and-Plate-Solving#pointing-model) history |
| `data/object_knowledge.db` | SQLite [knowledge base](AI-Assistant#object-knowledge-base) |
| `RadukCapture-Help.md` (beside the exe) | AI assistant reference — copied on every build |
| `sqlite3.dll` (beside the exe) | Optional; knowledge base |

The three `D:\RadukCapture\` directories are created by a `POST_BUILD` step.
The capture output directory is settable in `CaptureConfig`.

---

**Next:** [Emulator and Testing](Emulator-and-Testing) · [Operations Guide](Operations-Guide) · [Advisors](Advisors)
