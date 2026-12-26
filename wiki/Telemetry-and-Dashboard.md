# Telemetry and Dashboard

An RFC 6455 WebSocket server built directly on Winsock2 — no external
dependency — broadcasting a flat JSON telemetry struct every 500 ms to the
APEX dashboard on the monitoring machine, and accepting a small remote
command set.

---

## WebSocket server

[`src/net/WebSocketServer.h`](https://github.com/RadukIRL/RadukCapture/blob/master/src/net/WebSocketServer.h) ·
[`.cpp`](https://github.com/RadukIRL/RadukCapture/blob/master/src/net/WebSocketServer.cpp)

Minimal, self-contained, pure Win32. Including a **SHA-1 implementation**
used exactly once per client connection to compute the
`Sec-WebSocket-Accept` header (RFC 6455 §4.2.2). That is the entire cost of
not taking a dependency for this.

```cpp
bool Start(uint16_t port = 8765, bool bindAny = false);
```

```cpp
addr.sin_addr.s_addr = bindAny ? INADDR_ANY : htonl(INADDR_LOOPBACK);
```

### Loopback by default — and why

```cpp
// Phase 57 (review S1): loopback-only by default — the WS command set
// slews the mount with no authentication. Set RADUK_WS_LAN=1 to expose.
bool wsLan = GetEnvironmentVariableA("RADUK_WS_LAN", wsEnv, 8) > 0 && ...;
wsServer.Start(8765, wsLan);
```

> The default binds `127.0.0.1` and the LAN exposure is an explicit,
> logged opt-in:
>
> ```
> [INIT] WebSocket server on 0.0.0.0:8765 (LAN exposed — RADUK_WS_LAN=1)
> ```

**Set `RADUK_WS_LAN=1` only on a trusted LAN.** There is no TLS. If the
capture machine is on a network you do not fully control, leave it on
loopback and use a reverse tunnel. `WsLan=1` in `rig.ini` does the same as
the environment variable, and is how this rig is set up.

### The home network without a token (`WsLanOpen`, 2026-10-25)

The owner's decision: on a trusted home network, a device should reach the
dashboard with nothing to type. With `WsLan=1` and `WsLanOpen=1`, a peer on
a **private** address -- 10/8, 172.16/12, 192.168/16, link-local 169.254/16
-- is admitted without the token, and the server logs the address it let in.

The cost was stated when it was chosen: any web page open in a browser
anywhere on that network can send mount commands. Two things stay closed
at no cost to the decision:

- **Loopback still needs the token.** A page in a browser on the capture PC
  is the case P5.6 was about, and `[BRWSR]` supplies the token there.
- **Public addresses still need it.** If the port were ever forwarded, a
  connection from outside meets the same 401 as before.

The rule is `ws::PeerExemptFromToken` in `src/net/WsProtocol.h`, gated by
`tests/leoben_weather.cpp` and a section of `tests/ws_server_loopback.cpp`.
The firewall rule for it is in the help file.

### Every connection needs a token (P5.6)

Loopback was never the whole answer. **Browsers do not apply the
same-origin policy to WebSockets**, so any web page open on the capture PC
could connect to `ws://localhost:8765` and issue `goto_target`
(cross-site WebSocket hijacking). Binding to loopback keeps the LAN out; it
does not keep out the observer's own browser.

So the upgrade request must carry `?token=<WsToken>`. The token is 32
bytes from `BCryptGenRandom`, written as 64 hex characters to `rig.ini`
(untracked) on first launch, compared in constant time, and **never
logged** — the console is the session log, which the AI assistant reads.
A wrong or missing token gets `401` before anything the client sent is
dispatched. The rules fail closed: an empty or hand-weakened token (under
32 hex characters) admits nobody rather than everybody.

The dashboard keeps the token in its own field, in that browser's
`localStorage` only, and adds it at connect time. It is deliberately kept
out of the saved URL. (Browser mode once also synced its saved settings to a
helper server's unauthenticated `/api/store`; roadmap C.0 took that out,
and everything Browser mode saves now stays in that browser's `localStorage`.)

### The parser, tested on its own

The protocol lives in
[`src/net/WsProtocol.h`](https://github.com/RadukIRL/RadukCapture/blob/master/src/net/WsProtocol.h),
with no sockets in it, so it can be tested. Three suites gate a merge:

| Suite | What it does |
|---|---|
| `tests/ws_protocol.cpp` | One case per RFC 6455 rule: masking, RSV bits, reserved opcodes, control-frame limits, minimal lengths, fragmentation, UTF-8, the handshake, the token |
| `tests/ws_fuzz.cpp` | Mutated and chunked traffic under AddressSanitizer; a differential (legal traffic must decode identically however it is split); UTF-8 against an independent reference, plus every code point |
| `tests/ws_server_loopback.cpp` | The real server on a real loopback socket: 401 without the token, 101 with it, no `Access-Control-Allow-Origin` |

Defects fixed on the way in: a fragmented command was dispatched as its
**first fragment** and the rest dropped; a frame sent in the same packet
as the handshake was thrown away; unmasked client frames were accepted;
pings got an empty pong; header names were matched case-sensitively.
The server also caps clients at 16 and drops a connection that has not
finished its upgrade in 10 s.

### The include-order trap

```cpp
// CRITICAL: winsock2.h must come before windows.h.
// WIN32_LEAN_AND_MEAN prevents windows.h from pulling in winsock.h (v1),
// which would cause struct redefinition errors against winsock2.h.
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
```

`main.cpp` repeats this ordering at the top of the file for the same
reason. It is the first thing in both files, which is where it has to be.

### Broadcast cadence

Every 500 ms from the render loop's readout block. **Session events
accumulate between broadcasts and are flushed as a JSON array each tick**,
so a burst of events during a slew is not lost and does not need its own
channel.

---

## APEX telemetry

[`src/net/APEXTelemetry.h`](https://github.com/RadukIRL/RadukCapture/blob/master/src/net/APEXTelemetry.h) ·
[`.cpp`](https://github.com/RadukIRL/RadukCapture/blob/master/src/net/APEXTelemetry.cpp)

A flat struct whose field names match exactly what the APEX dashboard's RC
tab expects. `ToJSON()` uses `std::ostringstream` — **no external JSON
library.**

| Group | Fields |
|-------|--------|
| Status | `rc_running`, `fps` |
| Camera | `exposure_ms`, `gain`, `gamma`, `wb_red`, `wb_blue`, `usb_bw`, `sensor_temp`, `width`, `height`, `bit_depth` |
| Focuser | `eaf_position`, `eaf_temp`, `eaf_moving` |
| Thermal readiness (189.1) | `thermal_state`, `thermal_tube_air_c`, `thermal_mirror_air_c`, `thermal_ready_min`, `thermal_air_rate_cph`, `thermal_trail_c` (Celsius; Browser mode's MIRROR row) |
| Mount | `mount_ra`, `mount_dec`, `mount_tracking` |
| Recording | `recording`, `frames_recorded`, `frames_dropped`, `limit_frames`, `elapsed_sec`, `bytes_written`, `write_rate_mbs` |
| Buffers | `ram_used_slots`, `ram_total_slots`, `disk_free_gb` |
| Files | `output_dir`, `file_prefix`, `capture_file` |
| Quality | `seeing_score`, `seeing_rms`, `histogram[256]` |
| Events | `session_events[]` |

The `histogram[256]` array is what lets the dashboard draw a live histogram
on the monitoring machine — which is the one piece of telemetry that is
genuinely bulky, and the reason the payload is still small enough for WiFi
is that everything else is scalar.

---

## Remote commands

Parsed from inbound frames as `{"cmd":"...","arg":"..."}`. Several
of them slew the mount or move the focuser. **The full list,
grouped by what each one can move, is on
[Security and Privacy](Security-and-Privacy#remote-commands)**, where CI
checks it against `src/main.cpp`. A few examples:

```json
{"cmd":"load_profile","arg":"Jupiter"}
{"cmd":"move_eaf","arg":"14500"}
{"cmd":"move_eaf","arg":14500}
```

Both a quoted and a numeric `arg` are accepted for numeric commands.

### Cross-thread safety

Commands arrive on the WebSocket thread and are **queued, then dispatched
via `PostMessage` to the GUI thread** —
[`src/main.cpp:3130`](https://github.com/RadukIRL/RadukCapture/blob/master/src/main.cpp#L3130).
Executing `load_profile` on the socket thread would mean calling Win32
control updates from a worker, which is the one rule the threading model
does not bend.

---

## Browser mode (the dashboard page)

Browser mode was called Dash until December 2026 (backlog B5); only the
name changed. Its page, [`RadukCaptureDashboard.html`](https://github.com/RadukIRL/RadukCapture/blob/master/RadukCaptureDashboard.html)
is a single-file browser dashboard in the repository root (~286 KB,
self-contained). It connects directly to the WebSocket server.

**`[BRWSR]` on the toolbar opens it already signed in.** The app looks
for the page beside the exe and up to four folders above it (the
repository root, from `build\Release`), asks Windows which browser
handles `http`, and hands it `file:///…/RadukCaptureDashboard.html#token=<WsToken>`.
The browser is named explicitly because opening a `file://` URL
through the `.html` association can drop the fragment. The fragment is
never sent to a server; the dashboard copies the token into its box
and storage, strips it from the address bar with
`history.replaceState`, switches to the RadukCapture tab and connects
to `ws://localhost:8765` before its weather downloads start. Neither
the token nor the URL is logged. The path and URL logic is
`src/core/DashboardLaunch.h`, gated by `tests/dashboard_launch.cpp`.

The full APEX integration is a three-column tab on the monitoring machine:
connection and telemetry | preview canvas and histogram | capture
control and seeing monitor, bridged by `apex_bridge.py` connecting to
`ws://<capture-pc>:8765`.

Two Phase 4 items remain deferred:

- `apex_bridge.py` forwarding RC telemetry (emit `rc_running` rather than
  `fc_running`)
- Weather-aware capture suggestions from APEX scoring

**The preview picture** (B3, 2026-10-25; sharper 2026-12-12). A
dashboard that sends `{"cmd":"preview","arg":"on"}` receives a JPEG of
the preview about twice a second, as a binary WebSocket message. A crop
up to 1280 pixels wide arrives at its own size, debayered bilinearly; a
bigger frame is averaged down (the full sensor arrives at 960x540). It
is auto-levelled from the full 16 bits of a RAW16 frame, so a dim planet
does not band, and encoded at quality 0.9. It is a framing aid and
nothing more: raw frames still never cross the network. Clients that do
not ask, like `apex_bridge.py`, are never sent one. The render loop only
copies the frame, twice a second; decimating, encoding and sending run
on a thread of their own, and a client too slow to keep up is skipped,
then dropped after a 500 ms send timeout. The first version (640 wide,
one Bayer cell per pixel, about 5 KB) was measured at the full sensor
with capture rate unchanged and no drops; the sharper one is not yet
measured on the rig.

**The dashboard ships no real-world location.** It defaults to 0,0 and
prompts "SET YOUR LOCATION" — see the privacy note below.

---

## RTSP preview stream — designed, not built

Phase 7/8. The intent is H.264 hardware encode (Media Foundation or NVENC)
served over RTSP so OBS on the monitoring machine can take the preview as a
media source at ~5–10 Mbps.

Not built. See [Roadmap and Phase History](Roadmap-and-Phase-History).

The design constraint worth keeping if it is ever built: **raw SER never
crosses the network.** Raw stays on the capture PC, stacks on the capture
PC, and only the finished 10–50 MB stack transfers.

---

## The SER record (phase 203, not yet sky tested)

`telemetry.db` (since layout 7; layout 8 now, `src/core/Telemetry.h`) keeps one row per SER in `ser_record`, so what the file held survives deleting it: header (camera, colour, size, depth, time), frame count and whether the recording was closed, frame timing (first and last frame, fps, gaps over 1.5x the median and the longest), sharpness p10/p50/p90 and the best one-second stretch, central meridians, size, mtime and sha256. `stack` and `run_tag` hold stacks made from a run and tags such as `no_stack` or `golden`.

- Record the SERs on disk (StarMachine): `python tools\ser_record.py --db <TelemetryDir>\telemetry.db --scan D:\RadukCapture\captures`
- From Elminster, which never writes the database: `--scan E:\captures --export ser_records.jsonl`, then on StarMachine `--load ser_records.jsonl`
- Which SERs could go: `--safe-to-delete --why`. It never deletes anything.
- A best-frames clip of each SER, so a deleted SER can still be restacked: `--keep-clips S:\SerClips` writes the 200 sharpest frames, cropped round the planet, as a small SER with its sha256 recorded. A SER without its clip is never listed as safe.
- The app has the same guard (phase 203.5): it deletes a SER only if it is still cleared at that moment, to the Recycle Bin, and records the delete in `telemetry.db` (`run.raw_deleted`, a `deleted` tag); a drive with no Recycle Bin needs your word for a permanent delete. In the app: TOOLS > DELETE SERS... lists what is cleared and deletes it after you confirm.
- SERs the database never saw (the portable E: drive): `--scan E:\ --all`. Stacks found beside each SER are linked.
- Golden SERs (a flash, a satellite or airplane crossing, a Red Spot with a moon transit in the best seeing): `--find-golden` marks candidates (a flash, or an event at 20 times its noise or more; weaker ones, which seeing makes on most nights, are only counted), `--review` lists them, `--golden RUN` or `--not-golden RUN` decides, and `--archive S:\GoldenArchive` copies the golden ones, hash-checked. A candidate, or a golden SER not yet archived, is never listed as safe.

The app writes the same row at the end of every SER run, and for a run it finishes at launch, on its telemetry thread (`core/SerRecord.h`); the tool adds the hash later. Plan: `docs/Phase203-Plan-SER-Record.md`.

## Database sizes and backups (phase 206.0, not yet tried on the rig)

**DB** on the rail opens **Databases**: `telemetry.db` (size with its `-wal`, and where it is), `object_knowledge.db` (in the repository, no backup needed) and the automatic daily second copy (`telemetry\backup\telemetry_backup_1.db`). The databases that grow are warned at 25 GB by default (in the window from 80%, a notice once per session past it); nothing is deleted.

**BACK UP NOW** sends `telemetry.db` to the folder chosen with **DESTINATION...**, a drive or a share on Elminster, into `RadukCaptureBackups\telemetry_YYYYMMDD_HHMMSS.db`. The database is only read: `VACUUM INTO` on a read-only connection makes a consistent snapshot on the local staging folder (`telemetry\backup\staging`) while the store keeps writing; SQLite's integrity check runs on it there; then it is copied as plain bytes, read back and compared, and only then renamed from `.partial`. SQLite never opens a file on the share (its locks are not reliable over SMB, the reason `TelemetrySqlite.h` refuses shares). A failure or cancel removes what it made; old backups of that exact name pattern beyond the newest 5 are removed only after a good one. It never runs during a recording, and a recording that starts stops it. **AUTO** (off by default) backs up at most every 24 h when the destination answers within 8 s. Code: `core/DatabaseVault.h` (the run, pure, `tests/database_vault.cpp`), `core/DatabaseVaultWin.h` (the real calls, `tests/database_vault_sqlite.cpp`), `app/DatabasesView.h` (the window).

## Aircraft near the site (phase 204.0, not yet tried on the rig)

The status strip across the top of the main view has a `FLIGHTS` field:
green with the number of aircraft within `FlightRadiusKm` (40 km) while the
feed answers, red `FLIGHTS DOWN` when it does not (hover, or the `[FLIGHTS]`
log line, says why), and grey `FLIGHTS OFF` with `FlightSource=off`. The
data comes straight to the imaging PC from adsb.fi's open ADS-B data, under
`Offline` like every internet fetch, or from a local receiver's
`aircraft.json`; never from Leoben. `net/FlightFeed.h` is gated by
`tests/flight_feed.cpp`. Clear-night item 137, indoors.

The sky map draws each aircraft above the horizon (phase 213.0). Phase
204.1 (2026-12-26) adds each aircraft's path through the site's sky over the
next 30 s (`net/FlightWatch.h`, `tests/flight_watch.cpp`), with its pressure
altitude corrected by the day's sea-level pressure when it sends no GPS
height. One within 3 deg of where the scope points, now or on that path, is
ringed amber, and its hover says when and how close it passes and how fast it
crosses the sky. Clear-night item 188. Phase 204.2 names an aircraft in the
camera's field, crossing it or passing within one field of it in the next
30 s on the preview's information band ("AAL1234 B738 31,000 ft, 12 km -
crosses in 8 s"), the field taken from `PlateScaleArcsecPx` and the frame.
Clear-night item 189. Phase 204.3 writes every aircraft that came within
2 deg of where the scope pointed during a run into its observation record
(`aircraft`) and `run_tag` (`aircraft`, and `golden_candidate` when one
crossed the field; `core/AircraftRun.h`, `tests/aircraft_run.cpp`).
Clear-night item 190. Phase 204.4 warns before a crossing: a countdown on
the notification bar and one cue with `AudioCues=1` (`FlightWarn=0` turns
it off; clear-night item 191). The plan is
`docs/Phase204-Plan-Flights-Overhead.md`.

## The rig model (phase 205.0)

TOOLS > **RIG MODEL...** reads the whole `telemetry.db` read-only and shows
what it says about this scope, term by term: locked error by 10-degree band
and side of the meridian, error against azimuth rate, the focus temperature
fit, the focuser probe's temperature trend and GoTo misses. Each term gives
how many nights it rests on, and nothing is called confident on one night.
Emulator sessions never count. Every REPORT carries the same model as
`rig_model.md`. Nothing in the app acts on it yet; feed-forward tracking
(205.1) and refocusing ahead of the drift (205.2) are planned in
`docs/Phase205-Plan-Rig-Model.md`. Clear-night item 140, indoors.

## The Telemetry deck (phase 212.0, not yet tried on the rig)

One window for what were four on the spare screen (Histogram, Sharpness,
Focus and temperature, Status): `gui/TelemetryDeck.h`. Its data is the main
view's panel (`core/FocusHud.h`'s `Panel`, phase 207.0), the status
window's figures and, once a second, the frame's histogram, the sharpness,
the seeing and the bytes that reached the disk. Five scenes
(`core/TelemetryScene.h`): the focus, temperature and air lanes as ribbons
over the night; the sky dome with the tube and its half-hour trail; the
histogram as a minute-long landscape; sharpness and seeing over ten
minutes; the buffer and retro ring as tanks with the capture figures. The
layout (`core/DeckLayout.h`) scales from 1280x720 to 4K.

The 3D is a z-buffered rasteriser in plain C++ (`core/Raster3D.h`) on a
background-mode thread, not the graphics card, because the card already
runs the debayer. It spends to a measured budget (`core/DeckBudget.h`):
25% of one core at rest, 4% while recording, 20 and 5 frames a second,
and while recording the scenes stand still and redraw only when their
data changes. On a cloud x86 core (g++ -O2) a whole 1920x1080 deck took
about 27 ms at full size and about 15 ms at the recording scale, so about
1-2% of a core while recording when each scene redraws once a second;
StarMachine's own figure is the `[DECK]` log line. rig.ini:

| Key | Default | |
|---|---|---|
| `TelemetryDeckFps` | 20 | frames a second at rest (1-30) |
| `TelemetryDeckRecFps` | 5 | frames a second while recording (1-30) |
| `TelemetryDeckWhileRecording` | 1 | 0: hold the picture still while recording |

Gated by `tests/telemetry_deck.cpp`; `--dump DIR --deck W H` writes the
scenes for `tools/deck_mockup.py`, which made `docs/images/phase212`.

## Privacy and network posture

The repository carries a
[security review](https://github.com/RadukIRL/RadukCapture/blob/master/docs/SECURITY_REVIEW_2026-07-11.md)
from the public-release sweep. Its conclusions, in brief:

**Design change made:** the application no longer ships any real-world
location. Site coordinates default to 0,0 and are set by the operator in
`rig.ini`, which is **untracked and gitignored**. The dashboard prompts for
a location rather than defaulting to one. Session logs and observation
history are untracked. Machine hostnames are resolved at runtime via
`GetComputerName` rather than hardcoded.

**Secrets scan: clean.** No keys, tokens, or credentials. The AI assistant
talks only to a local Ollama instance.

**One finding remains open.** §2 of that review records an action that was
recommended before the repository was advertised publicly and notes that
the mitigation in later commits does not by itself complete it. Read §2
directly before treating the repository as fully sanitised.

**The network surface is small.** One WebSocket port, loopback by default
and token-gated, with a command set that can move the telescope. Treat
`WsLan` -- and `WsLanOpen` above all -- as the security decisions they are.

---

## Weather from Leoben

RadukCapture is a *client* of Leoben as well as a server to it. With
`LeobenUrl` and `LeobenToken` set, `LeobenClient` (`src/net/LeobenClient.h`)
fetches `GET /weather/current` every 10 minutes -- every 2 after a failure
-- with 5 s timeouts on its own thread, and keeps the last good reading.
Parsing, unit conversion and the URL rules are pure, in
`src/net/LeobenWeather.h`, gated by `tests/leoben_weather.cpp`.

A reading is used only while **fresh** (30 minutes). Then:

| Consumer | What it gets |
|---|---|
| ADC model | Live **station** pressure and temperature instead of the standard atmosphere and 15 C; `ADCResult::airLive` says which |
| Status window | The `WX` row: Leoben's score and verdict, cloud, wind, dew risk, age |
| Observation record | `wx_source`, `cloud_pct`, `air_temp_c`, `humidity_pct`, `wind_ms`, `gust_ms`, `dew_point_c`, `pressure_hpa`, `imaging_score`, `wx_verdict` |
| Assistant | One measured weather line, or an explicit "unknown -- do not guess" |

**Leoben's `pressure_inhg` is sea-level pressure** (Open-Meteo's
`pressure_msl`). The ADC needs the air above the telescope, so it is
reduced to station pressure with the site's elevation and temperature
(`StationPressureHpa`). Used raw it would overstate dispersion by ~6% at a
500 m site -- the error Phase 66 took out of the elevation model.

---

**Next:** [Configuration Reference](Configuration-Reference) · [Operations Guide](Operations-Guide) · [Architecture Overview](Architecture-Overview)
