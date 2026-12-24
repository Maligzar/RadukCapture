# Roadmap and Phase History

What is built, what is not, and what was deliberately decided against.

The project uses two parallel records, and the distinction matters:

| Record | Is |
|--------|-----|
| [`RadukCapture-Architecture.md`](https://github.com/RadukIRL/RadukCapture/blob/master/RadukCapture-Architecture.md) sections 12 and 13 | What is built, and what is **planned** |
| [`RadukCapture-Help.md`](https://github.com/RadukIRL/RadukCapture/blob/master/RadukCapture-Help.md) phase history | The record of **what shipped** |

> **Phases 60–84 were never in the plan.** They were reactive work —
> reviews, defect fixes, and things the rig turned out to need — rather than
> items from the plan.

That split is worth keeping in mind when reading either document: roughly a
third of the development effort went into work that was never planned,
which is itself the honest shape of a project built against real hardware.

---

## Built and in use

**Core capture:** SER v3 or FITS cube recording with capture-time per-frame
timestamps,
RAM-first write buffering, per-frame lucky-imaging quality scores,
resolution and bit-depth presets on the toolbar through one shared
reconfigure path.

**Control:** closed-loop planet tracking with measured guide calibration,
GoTo with sky map and ASTAP plate solving, EAF V-curve autofocus with an
honest report, NexStar direct serial with a runaway watchdog, cord-wrap
tracking, keep-out sector.

**Analysis:** per-channel histograms, the shared Bayer sharpness metric,
relative seeing score, capture quality gate, quick-look stacker, dark and
flat masters (preview only).

**Guidance:** readiness check, atmospheric dispersion advisor over the
fitted filter's band, auto-exposure assistant, local AI assistant and
advisory loop.

**Display:** night vision across the whole interface, display stretch with
black and white points, single-channel R/G/B view, four-shape movable
reticle, framing shot, six display FX modes, clipping warning, quality bar
graph, RGB align, pixel readout.

**Infrastructure:** full device emulators with closed tracking loop, fault
injection, defocus and sensor noise; WebSocket telemetry and browser
dashboard; session logging; profile management.

**Added since v3.0 (phases 115 to 161, through v3.3.15).** Each phase's evidence,
and what it still owes, is in [`PHASE-STATUS.md`](https://github.com/RadukIRL/RadukCapture/blob/master/docs/PHASE-STATUS.md).
Most of these are proven on the bench and in the emulator, not yet under the
sky.
- **Fast targets:** lunar features (115); satellite passes, image lock and a
  night plan (116 to 118); JPL Horizons targets and image-only tracking (121,
  122); NEOs and satellites on the map (128, 130, 131); satellite elements as
  OMM (136).
- **Pointing and testing:** the measured pointing map (123); session statistics
  (124); the scenario runner and its scenarios (125, 127, 129); Moon lock (126).
- **The first field night** (2026-11-07) and its fixes and field proof (133).
- **Look and layout:** the instrument UI (132); panels that dock together (134).
- **Recording hardening** (135): disk failures and a full disk stop cleanly,
  the header counts frames during the run, a stalled camera restarts in about
  1.5 s, and empty runs leave nothing.
- **Jupiter and science:** the Red Spot, moons and shadows (137); mutual events
  for IMCCE (141); DeTeCt coverage (142); records good enough to submit (143);
  Autorun and the assistant using Jupiter's events, and the disc in every
  record (144).
- **The seeing forecast** logged against the measured sky (138).
- **Exposure set by the planet**, and an automatic display stretch (140).
- **Focus:** backlash handled in software, and a readiness indicator (139);
  two-stage autofocus with an edge-contrast fine pass, focus on the Moon's
  surface, a configurable final direction, and a fade check (145); a focuser
  that cannot be sent somewhere by accident, a stop nothing can overtake, an
  overshoot apart from the backlash, CALIBRATE FOCUS, auto-exposure at every
  stage, and a fine pass visited centre-out with an error bar (161).
- **Structure:** the core apart from the window, run headless in tests
  (153.0), and tested controllers for autofocus, recording and Autorun (153.1
  to 153.3); the app's own pixel format and versioned profiles (149.0b); one
  description of the imaging train (149.0); airplane mode (151.0); the
  register of constants never checked against the sky (155).

---

## Tier 0 — reliability, validated in emulation 2026-07-11

The reliability block, and the one place where the review references in the
source point:

| Phase | Feature | Effort |
|-------|---------|--------|
| 51 | Guide calibration and axis transform | Hard |
| 52 | Closed-loop tracking emulation | Medium |
| 53 | Correction-loop dynamics | Medium |
| 54 | Auto-sync repair (ASTAP + J2000) | Easy-Med |
| 55 | Rig configuration | Easy-Med |
| 56 | Frame-path memory safety | Medium |
| 57 | Mount safety and remote hardening | Medium |
| 58 | Camera fault recovery | Medium |
| 59 | Capture and assist reliability | Medium |

"Validated (emu)" is the honest claim: validated in emulation, which is not
the same as validated on sky. See
[what the emulator cannot tell you](Emulator-and-Testing#what-the-emulator-cannot-tell-you).

### Phase 58 — the self-healing path, in detail

Worth recording because it is the only automatic recovery in the system:

| Step | Behaviour |
|------|-----------|
| **Detection** | `CaptureThread` monitors consecutive `ASI_ERROR_TIMEOUT` returns |
| **Threshold** | 20 consecutive frames fail to arrive (~500 ms latency) → "pipeline wedge" |
| **Recovery** | `ASICamera::RestartCapture()`: `StopVideoCapture`, **100 ms sleep** to let the USB controller flush and the camera's 256 MB DDR3 buffer clear, then `StartVideoCapture` |
| **Telemetry** | Each reset increments a counter in `CaptureStats`, broadcast over WebSocket for health monitoring |

The 100 ms sleep is the load-bearing part: restarting immediately leaves the
camera's internal buffer in the state that wedged it.

---

## Planned from 2026-11-13

The order, and the reasons for it, are in
[`ROADMAP-Next.md`](https://github.com/RadukIRL/RadukCapture/blob/master/docs/ROADMAP-Next.md#next-in-order). Each phase has a
plan in [`docs/`](https://github.com/RadukIRL/RadukCapture/blob/master/docs/):

| Phase | What | Why now |
|---|---|---|
| 146 | The real camera's throughput, measured over real USB | The 293 MB/s run was the emulator; needs no sky |
| 149 | Ready for any ZWO camera: one description of the imaging train, the app's own pixel format with versioned profiles, capabilities not models, cooling, single long exposures, a second camera, the ZWO filter wheel | About 15 sites still assume the ASI678MC |
| 151 | Airplane mode proven, with cache ages and a prefetch for a trip | The owner's rule: no internet, ever |
| 147 | Uncompressed AVI recording (8-bit; OpenDML past 1 GB) | Asked for by the owner |
| 148 | TIFF: a 16-bit snapshot of the data, sequence recording, SER to TIFF | Asked for by the owner |
| 150 | Deep sky and stars (outline): sequences in FITS, calibration, star focus and guiding, dithering | After 149's single exposures |
| 153 | The wiring taken out of main.cpp: an `AppCore` driven headless, then a tested controller per subsystem | main.cpp is 9,000 lines no test compiles |
| 154 | The hand-written network code: coverage-guided fuzzing, then a decision with evidence | The only network-facing C++ moves a telescope |
| 155 | Unverified constants measured by the app, real recordings replayed in CI, and hygiene | Most constants were never checked against the sky |
| 152 | The AI assistant revisited: the best model the hardware allows, StarMachine's as the fallback, a written check | Lowest priority, by the owner's word |
| 156 | An unattended live-sky test run | The 3.4 milestone's acceptance |
| 157 | Reliability qualification: fault injection, a soak, independent file readers | The 3.4 milestone's acceptance |
| 158 | Focus through the night: a history, and a refocus when focus drifts | Release 3.5; builds on 161's calibration |
| 159, 160 | QHY and Player One cameras | Release 3.6 |
| 161 | Focus that is safe, calibrated and stated with an error bar | From the 2026-11-14 review. 161.0 to 161.3 merged (#160); 161.4a and 161.5b in #162; 161.4b waits on a calibration run on the sky |

Release 3.4's acceptance, item by item, and what is left before it is cut: [docs/Release-3.4-Readiness.md](https://github.com/RadukIRL/RadukCapture/blob/master/docs/Release-3.4-Readiness.md).

**Rules for every phase from 146 on** (from the
[Phase 149 plan](https://github.com/RadukIRL/RadukCapture/blob/master/docs/Phase149-Plan-Any-ZWO-Camera.md#rules-for-every-phase-from-146-on)):
1. No camera model, resolution, pixel size or plate scale in code.
2. Mono and colour alike.
3. Any bit depth from 8 to 16.
4. Frames that may take minutes.
5. More than one device of a kind.
6. SER and AVI for video, FITS for deep sky, TIFF for exchange.
7. **Nothing ever needs the internet.**

## Outstanding plan

> **Nothing in these rows is half-built: each is unstarted.** That claim is
> from the architecture document, and it is a useful property — there is no
> partially-wired feature waiting to surprise you, with one exception noted
> below.

### Review candidates (2026-12-23)

The owner's platform review of 2026-12-23 was aligned with the roadmap in
[`ROADMAP-Next.md`](https://github.com/RadukIRL/RadukCapture/blob/master/docs/ROADMAP-Next.md#platform-review-2026-12-23): 43 of its 63 items point at a phase that already
carries the work, and these 20 had no home. They are candidates, not queued
work, and not all will be built. The last column says whether the reference
rig limits the idea (see [Hardware Compatibility](Hardware-Compatibility#what-this-rig-limits)).

| Candidate | Review item | Idea | Limited by this rig |
|---|---|---|---|
| RC1 | 2 | Azimuth lag during calibration, and a refused ALIGN shown on screen | Alt-az |
| RC2 | 3 | Altitude anti-windup in the guide law (gear preload is mechanical) | Alt-az |
| RC3 | 18 | Raw frame, live stack and final image side by side | - |
| RC4 | 19 | Comparison against a labeled reference image | - |
| RC5 | 23 | Native multi-video derotation (WinJUPOS does it today) | - |
| RC6 | 29 | Presenter controls for an audience session | - |
| RC7 | 31 | A public image refreshed every 10 to 30 seconds | - |
| RC8 | 32 | Tonight's gallery with a QR take-home page | - |
| RC9 | 34 | Telescope Tour Mode | - |
| RC10 | 35 | Presenter script at three levels | - |
| RC11 | 36 | Visitors submit questions | - |
| RC12 | 37 | Visitor achievements (low value for one operator) | - |
| RC13 | 42 | Moving-object detection against registered star fields | Small field |
| RC14 | 43 | Astrometry: WCS centroids, mid-exposure UTC, residuals | Small field, alt-az |
| RC15 | 44 | MPC-format export (needs RC14 and an observatory code) | As RC14 |
| RC16 | 45 | Orbit visualizer with a time slider | - |
| RC17 | 50 | Meridian flip, recorded for an equatorial mount | Alt-az: not applicable |
| RC18 | 54 | Native deep-sky processing | Alt-az, uncooled |
| RC19 | 62 | Plugin architecture | - |
| RC20 | 63 | Optional community gallery (low value for one operator) | - |

### Tier 5 — competitive position

Added 2026-10-19, out of the product comparison written up in
[Comparison With Other Software](Comparison-With-Other-Software). Seven
phases, P5.1 to P5.7, live in
[`docs/ROADMAP-Next.md`](https://github.com/RadukIRL/RadukCapture/blob/master/docs/ROADMAP-Next.md):
exposure-midpoint SER timestamps, `ICamera` and `IFocuser` interfaces,
the generic ASCOM path reconsidered, distribution split out of the
very-hard phase 20, the CMake floor, fuzzing and authenticating the
WebSocket command path, and a licence decision. P5.6 entered the live
queue on its safety dimension, since the command set moves a telescope;
it is now built, with a token required on every connection (see
[Telemetry and Dashboard](Telemetry-and-Dashboard#every-connection-needs-a-token-p56)). P5.7 is kept out of the queue as an owner
decision rather than a task.

**Six of the seven are now on `master`.** P5.5 (the CMake floor, settled
at 3.21 by test), P5.6, P5.1 (the SER stamp is the midpoint of
integration, not arrival), P5.4's paths half (one configurable root in
`Paths.h`, replacing `D:\RadukCapture` in fifteen places), P5.3 (the
ASCOM refusal list became a default, with `AscomProgId` to name a driver
past it), and P5.2 with its follow-up P5.2b, which moved the callers onto
`ICamera` and `IFocuser` and took the vendor types out of the hot path.

What each still owes is in
[`PHASE-STATUS.md`](https://github.com/RadukIRL/RadukCapture/blob/master/docs/PHASE-STATUS.md),
and the same thing is owed by all of them: **a run of
`tests\run-tests.ps1`**. They are recorded as `GATED (mingw+wine)`, which
is honest evidence and not the gate. P5.4's installer and release halves
are parked by the owner, and P5.7 is decided: PolyForm Noncommercial stays.

The comparison also re-weighted work already on the list. By its
weighting the highest-value unticked item in the project is clear-night
item 3, checking the plate scale against the sky: every arcsecond figure
the application reports derives from a number that was calculated and
never verified, and the fix costs no code.

### Tier 2

| Phase | Feature | Effort |
|-------|---------|--------|
| 6.6 | GoTo map learning, the correcting half | Med-Hard |

### Tier 3

| Phase | Feature | Effort |
|-------|---------|--------|
| 31 | Multi-star FWHM focus | Hard |
| 32 | Bahtinov mask focus | Hard |
| 18 | AVI output (FITS shipped as phase 106): now phase 147 | Medium |
| 19 | Multi-session stats dashboard | Medium |
| 43 | Deep sky image annotation | Hard |
| 33 | Stellar photometry | Very hard |

### Partial

| Phase | State |
|-------|-------|
| **6.6 GoTo map learning** | **◑ partial.** Auto solve+sync on lock ships; the accumulating map **reports but does not correct** — see [why](Sky-GoTo-and-Plate-Solving#why-it-reports-and-does-not-correct) |
| Phase 4 APEX items | `apex_bridge.py` RC telemetry forwarding, weather-aware capture suggestions |
| Phase 77 AutoStakkert | ✅ **CLI and in-app launch both verified 2026-10-18** — 50.4 s via the app's own path, 8 files, with and without another AS instance open. The earlier "in-app launch does not work" is withdrawn; what caused it is unexplained and no longer reproducible |

### Off the list

| Item | State |
|------|-------|
| Installer and binary downloads (the rest of phase 20 and P5.4) | Parked by the owner, 2026-11-01. v3.0 is a source release |
| Polar alignment (16) | Backlogged until a wedge and probably a new mount |
| Live stacking preview (17) | Dropped, superseded by the quick-look stacker |
| OBS / RTSP streaming (7) | Dropped |

**ASCOM is not superseded.** The mount path tries ASCOM first and falls back
to NexStar direct. `AscomProgId` names a driver past the refusal list.

---

## Deliberately not built

Distinct from "not yet" — these are decisions:

**Full stacking.** AutoStakkert does multi-point alignment and drizzle
better, it is free, and nothing here would beat it. The
[quick-look stacker](Image-Analysis#quick-look-stacker) answers "is this
sharp" at the telescope; Phase 77 added the handoff rather than a
competitor.

**Calibration frames in the recording.** Dark and flat correction applies
to the preview only. The SER stays raw, because a stacker does this better
with the full frame set and raw data stays useful when a master turns out to
have been wrong.

**Automatic pointing correction.** See Phase 6.6 above. The sign is
backwards and the recorded quantity is not the one a correction needs;
settling which is right is a measurement on a real mount.

**Auto-unwinding the cord wrap.** Shedding a turn means rotating up to
360°, a long motion that can snag something by itself. The app forecasts
and warns; the observer unwinds.

---

## Where the version is declared

**MAJOR and MINOR in `src/Version.h`; PATCH counted from git** (from
2026-12-06, after 3.3.173, the last number written by hand; the count
starts at 3.3.174).

```c
#define RADUK_VERSION_MAJOR     3
#define RADUK_VERSION_MINOR     3
#define RADUK_PATCH_ZERO_COUNT  263
```

PATCH is the number of commits on `master`'s first-parent line, minus
`RADUK_PATCH_ZERO_COUNT`. Every merge adds one first-parent commit, so every
merged pull request still gets its own, higher number, which was the owner's
rule of 2026-11-12. What changed is that no pull request writes it. Until
3.3.172 each PR bumped a literal in `Version.h` and added a numbered row to
the Help's Phase History; two open PRs always conflicted on both, and each
merge sent every other PR back through the two-hour Windows CI.

`master` cannot be force-pushed (the repository's ruleset), so a number never
moves back or names two builds. A rebase merge adds one first-parent commit
per commit, which only skips numbers.

To cut a MINOR (a release milestone), raise `RADUK_VERSION_MINOR` and set
`RADUK_PATCH_ZERO_COUNT` to the value `python tools/app_version.py
--zero-count` prints, in one pull request; it becomes `x.y.1` when it merges.

### How it propagates

`CMakeLists.txt` reads MAJOR, MINOR and the zero count **before
`project()`**, asks git for the count, and writes
`${CMAKE_BINARY_DIR}/generated/RadukBuildVersion.h`, which `Version.h`
includes. It also expands `src/RadukCapture.rc.in` as before:

| Consumer | Gets | Form |
|----------|------|------|
| Title bar | `RADUK_VERSION_W` and the build tag, plus `main.cpp`'s compile timestamp | `3.3.174`, or `3.3.174+2.ab12cd3` |
| Log's first line | the same, plus the commit | `3.3.174 alpha (commit ab12cd3, ...)` |
| Sky sessions, confirmations, telemetry | `RADUK_VERSION_A`, the plain number | `3.3.174` |
| `FILEVERSION` / `PRODUCTVERSION` | `RADUK_VERSION_COMMA` | `3,3,161,0` |

The number is taken where `HEAD` meets `origin/master`. On `master` that is
`HEAD` and there is no tag. A branch (`try_branch.bat`) or a pull request's
CI build shows the master build it starts from plus `+commits.hash`. With no
git (a zip download) or a depth-1 clone, PATCH is 0 and the tag says
`+nogit` or `+shallow`.

`tools/app_version.py` implements the same rule for the Python tools (the
wiki publish stamp, `try_branch.bat`); CI compares it with CMake's answer on
every run. Configure re-runs when `HEAD` or `origin/master` moves, and
`build_all.bat` configures on every run anyway.

### The Phase History's new rows

A pull request adds one file, `docs/phase-history/<phase>-<slug>.md`, holding
one row with `next` for the version. No two PRs share a file. Now and then
`python tools/phase_history.py --fold`, run on an up-to-date `master`
checkout, writes each row into the table with the number its merge became,
deletes the files, and goes in as a docs-only PR that conflicts with nothing.
Until a row is folded, the feature table counts it as newer than any sky
night, and the in-app Help does not show it yet.

### Guards

| Guard | Fires when | Result |
|-------|-----------|--------|
| MAJOR, MINOR, zero count regexes | A macro is missing | `FATAL_ERROR` naming it |
| `phase_history.py --pr-guard` in CI | A PR adds a numbered row to the table (other than a fold) or puts a literal version back in `Version.h` | the PR fails, saying what to do instead |
| `app_version.py --expect` in CI | CMake's rule and the Python rule disagree | the build fails |
| `CMAKE_CONFIGURE_DEPENDS` on `Version.h` and git's `HEAD` log | Always | the version follows a commit, checkout or MINOR cut without a manual re-configure |

### What this replaced, and why

The version used to live in **five hand-maintained declarations across four
files**, and they had drifted:

| File | Read |
|------|------|
| `src/Version.h` | 1.1.9 |
| `CMakeLists.txt` | 1.0.5 |
| `src/RadukCapture.rc` | 1.0.8.0 |
| `assets/RadukCapture.rc` | 1.0.8.0 |

while `RadukCapture-Help.md` documented **v1.2.3** as shipped. So the
authoritative *runtime* number — the one in the title bar — was the stalest
of the four, which is exactly the failure the `Version.h` comment is written
to prevent:

> The title bar shows it together with the compile timestamp of `main.cpp`
> — so a stale exe (launched from the wrong build dir, or run before a
> rebuild finished) is immediately obvious. The compile timestamp refreshes
> automatically whenever `main.cpp` recompiles; bumping the version here
> forces that recompile, so the two always move together.

The mechanism was sound and the bump had been missed, four times over. The
lesson is about the count rather than the numbers: one declaration that is
checked on every configure stays honest, five updated by hand do not.

`assets/RadukCapture.rc` was a dead duplicate — nothing in CMake or the
build scripts referenced it, and it differed from `src/RadukCapture.rc` only
in the icon path separator. Both were deleted when the template replaced
them.

---

## Version history

Condensed from the help file's phase history. The full table is in
[`RadukCapture-Help.md`](https://github.com/RadukIRL/RadukCapture/blob/master/RadukCapture-Help.md#phase-history).

| Version | Highlights |
|---------|-----------|
| v0.9 | Phases 1–6: all devices communicating, centroid tracking, GoTo panel |
| v1.0 | Full Win32 control panel and Direct2D preview |
| v1.0.1–1.0.15 | Mount controller, ADC advisor, lucky-imaging tagger, auto-exposure, clipping overlay, snapshots, quality graph, pause, frame types, RGB align, pixel readout, display FX, night vision, single channel, help system |
| v1.1.0–1.1.3 | Version in title bar, hold-last-frame, initial public release |
| v1.1.4 | Hotkeys from the message pump; arrow-key jog fixes; mouse reaches the preview; sharpness crop follows the planet; port auto-detect; ROI and LOCK state **why** they refuse |
| v1.1.5 | Site and clock to the mount; one-point ALIGN; true polar sky map; tracking verified by readback; **one-button acquisition**; guide rate measured; site auto-detect; ADC pressure from elevation |
| v1.1.6 | Faint-vs-absent acquisition messages; `TRK: UNKNOWN`; azimuth surfaced; cord-wrap tracking; align helper |
| v1.1.7 | Pre-slew cord-wrap forecast; keep-out sector; rig setup view; **readiness check** with live refresh |
| v1.1.8 | `Esc` stops unconditionally; `Space` and `A` actually bound; exposure slider ceiling 10 → 60 ms |
| v1.1.9 | READY button |
| v1.2.0 | **Autofocus: real per-position averaging, honest reporting, reverts a bad fit.** Sharpness metric fixed — was measuring colour, not focus. Emulator models defocus and noise. Quick-look stacker |
| v1.2.1 | Jog rate reaches the arrow keys; motion plot |
| v1.2.2 | Per-frame quality scores; one shared sharpness definition; a ceiling that survives sensor noise; capture gate fixed |
| v1.2.3 | Both configurations build from one script; ADC over the fitted filter's band; toolbar resolution and bit depth; one shared capture-format path; profiles apply resolution and limit; CAPTURE and PROFILE merged; assistant told the format and display modes; startup restores last camera state; night vision whole-interface and persisted; multi-reticle with move/size/rotate; framing shot; dark and flat masters; display stretch and real R/G/B histogram; advisory loop |
| v1.2.4–1.2.7 | Labels in the help file only — `Version.h` stayed at 1.2.3. Five-monitor workspace, status/histogram/sharpness/ADC windows, `U` to clear the view, share view |
| v2.0 | Matches the `v2.0` tag. Declared as `2.0.0` from 2026-10-25, ending a stretch in which the source, the help file and the tag all named different numbers |
| v2.1 | Phase 48: an observation record beside every capture, and `Shift+G` framing recall |
| v2.2 | B3: the browser dashboard shows the telescope's view, a small JPEG about twice a second; every dashboard socket gets a 500 ms send timeout |
| v2.3 | `[DASH]` on the toolbar opens the browser dashboard with the access token already in it, and it connects by itself |
| v2.4 | The dashboard from any device on the home network (`WsLan`, `WsLanOpen`), and it stays connected; weather and sky from Leoben into the ADC, the status window, the observation record and the assistant. No tag yet |
| v3.0 | Matches the `v3.0` tag, a source release through phase 114: FITS output, ROI following, surface lock, the derotation limit, lunar and solar mosaics, push-to, the pixel readout, Autorun with seeing-aware runs, the camera controls review, the visual system and the two-row toolbar |
| v3.1 | The catch-up for phases 115 to 143 merged after 3.0.0 without a number (the instrument look, field fixes, panel docking, recording hardening, the science phases). From 3.1.0 every pull request bumps the last part and the one completing a phase bumps the middle, checked by CI; the exact build is in the title bar and the help's Phase History. 3.1.1: the seeing forecast logged (138) |
| v3.2 | Jupiter's events put to work (144); 3.2.1: the disc in the record and FITS (144.1), and the object panel no longer bleeds over its diagram on a star (B1) |
| v3.3 | **The current version** (3.3.15 at the last update). Two-stage autofocus with an edge-contrast fine pass, focus on the Moon's surface, a configurable final direction and a fade check (145); 3.3.1: the plans for phases 146 to 152; 3.3.2 to 3.3.9: the drop ledger (146), the pixel format and imaging train (149), the unverified register (155), airplane mode (151); 3.3.10 to 3.3.13: AppCore and the autofocus, recording and Autorun controllers (153); 3.3.14: focuser safety, CALIBRATE FOCUS and AE between autofocus's stages (161); 3.3.15: the fine pass refitted, its region from focus, and a green option (161.4a, 161.5b) |

### Two version boundaries that invalidate old numbers

**v1.2.0 — sharpness changed scale.** The metric was computing a
red-minus-green colour difference rather than detail. Readings from earlier
sessions no longer compare, and autofocus results from before this version
were not meaningful.

**v1.2.2 — the seeing score became relative.** It is now relative to the
best recent frame rather than an absolute scale. **A capture GATE threshold
set before this does not behave as you remember** — see
[Troubleshooting](Troubleshooting#nothing-is-being-recorded-or-almost-nothing).

---

## Review trail

The `review C1` / `G4` / `S1` / `T17` references scattered through the
source point into [`docs/`](https://github.com/RadukIRL/RadukCapture/tree/master/docs):

| Document | Covers |
|----------|--------|
| `CODE_REVIEW_2026-06-10.md` | Full sweep, 28 KB |
| `CODE_REVIEW_2026-07-06.md` | Follow-up |
| `SECURITY_REVIEW_2026-07-11.md` | Pre-public-release privacy and attack surface. **§2 records an action still outstanding** |
| `Tracking-Findings-2026-10-08.md` | Tracking behaviour on the real rig |
| `Tracking-Review-2026-10-09.md` | Tracking review |
| `Control-Review-2026-10-09.md` | Control path |
| `CLEAR-NIGHT-CHECKLIST.md` | The manual on-sky test plan |
| `Phase66/67/68-Plan-*.md` | Phase design documents |
| `NEXT-SESSION.md` | Working notes |

Phase 80's review pass alone fixed eight confirmed defects. These documents
carry the reasoning behind a change, which a test cannot; the regression
record proper is
[the test suite](Emulator-and-Testing#the-test-suite-and-what-it-does-not-cover),
26 suites gating merges. This line used to say the project had
no automated test suite — corrected 2026-10-18, and the count has moved
twice since.

---

**Next:** [Code Map](Code-Map) · [Emulator and Testing](Emulator-and-Testing) · [Glossary](Glossary)
