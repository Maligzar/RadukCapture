# Testing RadukCapture

How the app is tested, from the fastest check to the sky. Every change runs the first layer on CI; the others run on the imaging PC.

## The workflow: tests run themselves, Claude reads the results
The owner set this on 2026-11-15.

**Tests run on their own:** Playwright, the bench tests and the scenarios. Every one of them is deterministic, scripted and free to repeat, so none needs Claude to watch it or click through it.

**Claude's tokens are kept for the results:**
- reading what failed;
- finding why;
- fixing it;
- deciding what to test next.

In practice:
- **Run the suites without Claude.** On CI, on the imaging PC by hand, or from a scheduled task. A full run produces files, not a conversation.
- **Each suite writes a compact result that Claude reads, not a log to wade through:**
  - Playwright: `tests\web\results\dash-results.json`;
  - the bench tests: the "its last lines" blocks after `run-tests.ps1`'s summary;
  - each scenario: its `report.txt`;
  - the sky: Phase 156's `results.json`.
- **Claude starts from the failures.** A green run needs no review. A red one comes with its failing test's last lines, so the cause can usually be read without re-running anything.
- **Claude does not drive tests interactively** when a script can. A check that keeps being done by hand is a spec waiting to be written. Write it once, then let it run.
- **The same goes for the sky.** Phase 156's unattended run is started and watched from the app (156.2c), with Browser mode as its remote, and Claude Code only reviews the bundle it leaves.

| Layer | What it drives | Where it runs | How |
|---|---|---|---|
| 1. Bench tests | the code directly: pure headers, the controllers, the headless core on the emulators | CI on every push; any Windows PC | `.\tests\run-tests.ps1` |
| 2. Browser mode tests (Playwright) | **Browser mode**, the browser page that controls the app, and through it the running app | the imaging PC, or any PC with the app running | `cd tests\web; npm test` |
| 3. Scenarios | the app's own window, through the scenario runner | the imaging PC (not CI: the runner cannot drive the window) | `.\tests\run-scenarios.ps1 [name]` |
| 4. The sky | the real camera, focuser and mount | outside, on a clear night | `docs/CLEAR-NIGHT-CHECKLIST.md`; Phase 156 automates it |

## 1. Bench tests
- **What they are.** `tests\run-tests.ps1` builds each `tests\*.cpp` with `cl` and runs it. A test passes when it returns 0, and a failure repeats its last lines after the summary.
- **What they cover:**
  - the pure headers, from arithmetic to formats;
  - the controllers in `src/app` (autofocus, recording, Autorun);
  - `app_headless`: the application core on the emulators, by group (`connect`, `focus`, `record`);
  - `fault_injection`: the app's answer to an emulator told to fail (`RADUK_EMU_FAULT`). Its groups are `eaf-stall`, `camera-gone`, `camera-blip`, `slew-stuck`, and from 157.0d `disk-slow-fits`, `disk-slow-overflow` and `quit-mid-run`, from 157.0e `eaf-drop`, and from roadmap item 1 `quit-while-flushing` (STOP with frames in RAM, then the app closes; `quit-mid-run` now also checks the close finishes the run itself, with no window loop).
  - `capture_recovery` (roadmap item 1): runs that die mid-write. The crashes are real: the test starts itself as a child that writes a SER, a FITS, or a whole recording through `CaptureManager`, and kills it with `TerminateProcess`. The next "launch" (`recovery::RecoverFolder`) must give every frame its stamp, the header its count, the sidecar and the record (`ended = recovered`); a torn half frame is cut; a run closed whole but not tidied up is rebuilt to the same bytes; a journal still open is left alone; a normal run leaves no journal.
  - `focuser_trust`: the focuser's saved position, the verdict on open, and when to try a reconnect (157.0e).
  - Browser mode `specs/focuser-trust.spec.js` (needs no app): the POSITION IN DOUBT card, fed the app's telemetry; both numbers, and PUT BACK and KEEP sending `focuser_trust restore` and `accept`.
- **Adding a test.** Write it as `tests\<name>.cpp` and add a line to the `$Tests` list in `run-tests.ps1`. Pure headers are also built with g++ and the sanitizers, off Windows.

### Independent file checks (157.2)
`tests\run-file-checks.ps1`, on CI after the bench tests. `tests\write_recordings.cpp` writes SER and FITS files through the app's own writers: mono and RGGB, 8 and 16 bits, odd sizes, pixels from a formula, stamps on a fixed interval, and one SER from a process ended mid-run. The same crash kills a SER and a FITS that `write_recordings <dir> --recover` then finishes from their journals, as the app does at launch (roadmap item 1); the readers must find those two whole, every pixel and stamp. `tools\check_recordings.py --manifest` reads them with no code from `src`: a SER reader written from the SER v3 specification, and astropy for FITS. It checks every pixel, the header, the frame count against the file size, the trailer or the FRAMES table, and the FITS time cards. Needs `pip install astropy` (CI's network, never the app's). Results: `tests\_build\file_checks\results.json`.

`check_recordings.py --scan <folder>` checks any recordings without a manifest (structure and stamps, no pixels). The soak uses it; it works on a night's captures too.

### The soak (157.1)
`tests\run-soak.ps1 [-Hours 4]`, on the imaging PC, by hand or nightly: too long for CI, and it drives the app's window. It generates a scenario of cycles (Kochab and Pherkad in turn: GoTo, LOCK, RUNS with autofocus and two runs; a lock refused is counted with its reason, not failed) and runs it in its own sandbox until the deadline, then closes the app. It samples handles, private bytes and threads every minute and fails on steady growth, on any recording the independent reader rejects (a stamp not after the one before), on any `unexplained` frames in a run's drop ledger, on the cycle script failing early, and on the frame changing size during an autofocus sweep (157.0c: RUNS is pressed while acquisition is still running, so each cycle checks the sequence waits for it). Report: `reports\soak_<stamp>.txt`, samples beside it.

## 2. Browser mode tests: Playwright
**Browser mode** (`RadukCaptureDashboard.html`) controls RadukCapture from a browser, over its WebSocket on port 8765. It is what you use outside, from a phone or a tablet at the scope. Playwright drives Browser mode the way a person does: it clicks Browser mode's own controls and reads what Browser mode shows back. So one test checks two things:
- the browser control works;
- the app did what Browser mode asked.

**What Playwright cannot do:** drive the app's own window. That is native Win32 and Direct2D, not a web page. For the window, use the scenarios (layer 3).

### The rule for new controls (the owner, 2026-11-15)
**The app comes first (the owner, 2026-11-21).** Browser mode is the remote for an iPhone or iPad and the test harness, and it is never used in place of the app. So every control and reading exists in the app first, tested through the scenario runner, and Browser mode mirrors it and computes nothing of its own. See [`Phase166-Plan-App-First.md`](Phase166-Plan-App-First.md).

As the remote, Browser mode can reach every control a person needs at the telescope. A new feature is not finished until:
- the app has its native control and shows its state, with a scenario that presses it (layer 3);
- Browser mode has its control and shows its state;
- the control has a stable `id`;
- a Playwright test drives it.

Today Browser mode sends `start_capture`, `stop_capture`, `set_gain`, `set_exposure`, `set_gamma`, `autofocus`, `autofocus_abort`, `calibrate_focus`, `move_eaf`, `move_eaf_rel`, `centroid_start`, `centroid_lock`, `centroid_roi`, `centroid_reset`, `cables_dressed`, `mount_stop`, `jog`, `load_profile`, `goto_target`, `moonmap` and `weather_refresh` (main.cpp's WebSocket command handler). Controls with no Browser mode equivalent yet are listed in "Owed" below, as they are found.

### Sending a Browser mode test night to Claude Code
After running the suite against the app, `python tools\sky_handoff.py "<data root>\field-results\<night>" --night <night> --dash tests\web\results\dash-results.json` (with `--log`, `--logs` and `--captures` as the app's closing line gives them) bundles the report with the night. Claude Code then looks into each failure, on its own branch `field/<night>-dash`. See the Help's "Sending a night to Claude Code".

### Setting it up on the imaging PC
Node and Playwright are installed on StarMachine. Once, in the repository:
```
cd tests\web
npm install
npx playwright install chromium
```
Nothing here needs the internet once installed (rule 7): the browser and Browser mode are both on this PC, and the specs refuse any request that tries to leave it.

### Running it
1. **Offline checks, with no app running:**
   ```
   npm run test:offline
   ```
   This loads Browser mode with every outside request refused, and fails if Browser mode tries one.
2. **Live checks, against the running app.** Start the emulator build first (`launch_emulator.bat`), or the real rig, then:
   ```
   npm run test:live
   ```
   - The specs open Browser mode exactly as `[BRWSR]` does: `file:///…/RadukCaptureDashboard.html#token=<WsToken>`.
   - The token comes from `RADUK_WS_TOKEN`, or else `build_emu\Release\rig.ini`. Point `RADUK_RIG_INI` at the rig's own `rig.ini` for the hardware build.
3. **Everything:**
   ```
   npm test
   ```

Each test runs twice:
- `desktop`: the capture PC's own browser;
- `phone`: a Pixel-sized screen, because that is how Browser mode is used outside.

Results go to `tests\web\results\dash-results.json`. Phase 156's bundle picks them up from there.

### The specs today
| Spec | Needs | Checks |
|---|---|---|
| `offline.spec.js` | nothing running | Browser mode loads with no internet, no script errors, and no request leaves the PC |
| `live.spec.js` (`@live`) | the app running | Browser mode connects with the token, live telemetry arrives, and START/STOP CAPTURE works from the browser |
| `acquire-wide.spec.js` (`@live`) | the app running | Browser mode loads the Star profile (640x480), CENTROID widens the frame and the ROI row reads `WIDE`, RESET puts 640x480 back (157.0c) |
| `weather.spec.js` | nothing | Browser mode's weather (165.4): no location and no app asks nothing; with a location Browser mode asks Open-Meteo (answered by the test) and shows `--` for a value not given; the app's telemetry replaces Browser mode's own fetch; the app offline stops the panel and the forecast tab, and ↻ sends `weather_refresh` |
| `park.spec.js` | nothing | Browser mode's PARK (156.2a): no control for an app that does not report park; disabled with the key named when `SkyParkAltAz` is unset; two taps send `park`, one tap sends nothing and disarms after 4 s; slewing, parked and a failure with its reason are shown |
| `dash-honest.spec.js` | nothing | Browser mode shows only what the app knows (166.3): none of the invented panels (NASA / EVENTS, FAA / WILDFIRE), fixed status lights or one-telescope wording come back, and the wind score has no focal-length or payload deduction |
| `moon-map.spec.js` (`@live`) | the app running | Browser mode's MOON MAP: NEW shows a grid with one square a section, a click picks one, MARK turns it green and counts it, CLEAR undoes that, and the empty project is discarded (162). The run itself is `tests\scenarios\moon-map.scn` |

### Found by it already
**Browser mode fetched a weather forecast from `api.open-meteo.com`.** It did this even with no site set, asking for latitude 0, longitude 0, which breaks rule 7 (airplane mode). The Phase 151 audit missed it, because it checked Browser mode's files and not its requests. **Fixed in 165.4 (3.3.36), closing 151.4.** Browser mode now takes the weather from the app when connected, and otherwise asks only with a location set and the app not offline. `offline.spec.js` passes; `weather.spec.js` covers the rest.

### Writing a new spec
1. **Use Browser mode's own controls by `id`.** Examples: `#rcRecBtn`, `#rcHeaderStatus`, `#rcFPS`.
2. **Wait on what Browser mode shows,** not on fixed sleeps. Use `toHaveText`, with a timeout sized to the action: a GoTo takes longer than a gain change.
3. **Call `blockInternet(page)`** from `specs/dash.js` in every spec, so a request leaving the PC is seen.
4. **Tag specs that need the app running** with `@live` in the describe name.
5. **Leave the rig as you found it.** Stop what you start, and never leave a GoTo or a capture running.
6. **Use the emulator for anything that moves the mount** unless the test is meant for the rig and someone is there.

### Why it matters outside
At the scope, Browser mode on a phone is the control panel. If a control works in Playwright on both the desktop and the phone layout, it works from the phone at the scope.

These tests are also how Phase 156's unattended sky run and Claude Code operate the app: through the same controls a person uses, not through a private back door.

## 3. Scenarios
`tests\run-scenarios.ps1` runs the emulator build through scripts in `tests\scenarios\*.scn`. Each run is sandboxed, and writes a `report.txt` and screenshots. Scenarios are the before-and-after check for any change to `main.cpp`'s wiring (phase 153).

GitHub's runner cannot drive the window: the exe stalled in early start-up there, twice. So scenarios run on the imaging PC.

`exit-while-flushing.scn` (roadmap item 1) slows the emulated disk, presses STOP with frames still in RAM, and ends, which closes the app. Its report is written before the close, so its proof is in the sandbox: `[EXIT] recording finished` in `raduk_log.txt`, the observation record in `captures`, and no `.journal` left. A scenario's `env` lines now reach `getenv` too (`_putenv_s`), so `RADUK_EMU_FAULT` works from a scenario; before 2026-12-13 it was silently ignored there.

`retro-record.scn` and `retro-low-ram.scn` (phase 186.1b) keep the last seconds in RAM with the camera running and nothing recording, then press `RETRO SAVE` (the stand-in for `Ctrl+Shift+K`, which a posted key cannot carry). Each passes on `[RETRO] saved:` with its record (`capture = retro`) and the drop audit's `implying 0 missing, 0 unexplained`; the second asks for an hour in 1% of the RAM, so the ring is cut to fit and says so. CI runs both after the UI tour and prints their reports, but they do not gate the build: a hosted runner's timing is not the rig's.

## 4. The sky
`docs/CLEAR-NIGHT-CHECKLIST.md` lists what only a real night can settle. `docs/UNVERIFIED.md` lists every constant still waiting on one.

Phase 156 runs these as test groups, chosen for what is being observed. Its live-sky groups drive the app through Browser mode, so the same Playwright specs grow into the sky tests. The results mark the checklist, and the night is handed to Claude Code.

## Owed
- **Browser mode controls for what has none yet.** These are listed as each phase adds or finds them. Candidates now:
  - the `[RUNS]` sequence;
  - the mutual-event recording;
  - the CALIBRATE FOCUS result readout;
  - the GoTo panel's stuck-slew notice (157.0b).
