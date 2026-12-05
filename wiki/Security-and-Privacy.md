# Security and Privacy

RadukCapture drives a telescope, and its dashboard can drive it from another
room. So remote access here is an operational safety question first and a
networking question second. This page is the one place that says what can
reach the app, what a remote client can make the hardware do, and what
leaves the PC. The mechanics behind each answer are on
[Telemetry and Dashboard](Telemetry-and-Dashboard).

---

## The short version

- **One listening port**: the WebSocket server on 8765. It binds `127.0.0.1`
  unless you set `WsLan=1` in `rig.ini` (or `RADUK_WS_LAN=1`).
- **Every connection needs the token**, a 64-hex-character secret generated on
  first launch and kept in the untracked `rig.ini`. A wrong or missing token
  gets HTTP 401 before anything the client sent is acted on. The one
  exception is `WsLanOpen=1`, below.
- **No TLS.** Traffic on the LAN, token included, is readable by anyone who
  can see it. Use `WsLan` only on a network you control.
- **Remote commands can slew the mount, move the focuser and start
  recordings.** The full list, grouped by what moves, is [below](#remote-commands).
- **Offline is not the same as private.** The app never *needs* the internet,
  but when it has a connection it does fetch some optional data, and those
  requests carry your site's coordinates. See [what leaves the PC](#what-leaves-the-pc).

---

## Who can connect

| Setting | Who can reach port 8765 | Token needed |
|---|---|---|
| Default | Programs on the capture PC only | Yes, always |
| `WsLan=1` | Anything that can route to the PC | Yes |
| `WsLan=1` and `WsLanOpen=1` | Anything that can route to the PC | **No** for private addresses (10/8, 172.16/12, 192.168/16, 169.254/16). Still yes for loopback and public addresses |

Why the token matters even on loopback: browsers do not apply the same-origin
policy to WebSockets, so any web page open on the capture PC could otherwise
connect to `ws://localhost:8765` and send `goto_target`. That is cross-site
WebSocket hijacking, and it is why the token is required on loopback too.

**`WsLanOpen=1` is a real trade.** The owner chose it on 2026-10-25 so a phone
on the home network reaches the dashboard with nothing to type. The stated
cost: any web page open in any browser on that network can send mount
commands. If anyone else uses your network, leave it off.

Other limits the server enforces: 16 clients at most, a connection that has
not finished its upgrade in 10 s is dropped, and a client too slow to take the
preview stream is skipped and then dropped after a 500 ms send timeout.

---

## Remote commands

Every command the app accepts from a WebSocket client, read from `src/main.cpp`.
`tools/wiki_check.py` fails CI if this table and the code disagree. Commands
arrive on the socket thread and are posted to the GUI thread, so each one takes
the same path, with the same checks, as the button it mirrors (phase 166
requires every remote command to have a control in the app).

### Can move the mount

| Command | What it does |
|---|---|
| `goto_target` | GoTo a named object, by the same path as a sky-map click: loads the profile, then slews. **On `master` a manual GoTo has no Sun-distance check** (the night plan and recall do). A Sun guard for every GoTo is in an open pull request |
| `jog` | One short move N, S, E or W: rate 5 for 250 ms, then a stop. Pauses guiding corrections while it runs |
| `park` | Slews to park, as the mount window's PARK |
| `centroid_start` | Starts PLANET LOCK's acquisition, which sends guide pulses and centring moves |
| `centroid_lock` | Starts guide calibration, which pulses the mount on both axes |
| `skyrun_start` | Starts a SKY RUN, which slews between targets on its own |
| `nightplan` | The Tonight tab's commands (`PLAN`, `RUN`, `STOP`, …). `RUN` slews to each visit in turn |
| `moonmap` | The Moon map window's commands (`START`, `GOTO`, `SELECT`, …). `GOTO` and a running map slew between sections |
| `mount_stop` | Stops both axes and resets PLANET LOCK |
| `load_profile` | Applies a target profile: sets the camera, **moves the focuser** to the profile's position and sets the mount's tracking mode and rate |

### Can move the focuser

| Command | What it does |
|---|---|
| `move_eaf` | Absolute focuser position. Refused, with the reason logged, when the focuser's safety rules say no (travel rails, an untrusted position) |
| `move_eaf_rel` | Relative focuser move, same rules |
| `autofocus` | Runs the V-curve autofocus |
| `calibrate_focus` | Runs the focuser calibration routine |
| `autofocus_abort` | Stops a running autofocus |

### Camera and recording

| Command | What it does |
|---|---|
| `start_capture` | Starts recording |
| `stop_capture` | Stops recording |
| `set_exposure` | Exposure, ms |
| `set_gain` | Gain |
| `set_gamma` | Gamma |
| `centroid_roi` | ROI lock around the tracked planet |
| `centroid_reset` | Stops PLANET LOCK |
| `skyrun_stop` | Stops a SKY RUN |

### State only, but safety-relevant

| Command | What it does |
|---|---|
| `cables_dressed` | Resets the cord-wrap counter. **It is the operator saying the cables were checked**, so a remote client can clear the wrap warning without anyone at the scope |
| `focuser_trust` | Answers the connect-time question about the focuser's position: `restore` the saved number or `accept` the focuser's. No motion, but a wrong answer misplaces every later move |
| `weather_refresh` | Refreshes the weather now (an internet fetch when online) |

**If the client vanishes.** No remote command leaves the mount moving because
the connection dropped: a jog stops itself after 250 ms, and the rest are
one-shot requests the app then carries out on its own. That cuts both ways.
A GoTo, park, SKY RUN or night plan started remotely keeps going after the
client is gone. STOP in the app, or the hand control, ends it.

---

## What leaves the PC

The app's rule 7 is that nothing ever *needs* the internet. Every internet
fetch asks `NetPolicy` first, so with `Offline=1` in `rig.ini` nothing is
tried, and with no network each fetcher keeps its cache and says it is offline
(phase 151, written, not yet tested away from a network).

When it is online, these are the requests it can make:

| Destination | What for | What it carries |
|---|---|---|
| JPL Horizons and SBDB, CelesTrak, IMCCE | Ephemerides, satellite elements, near-Earth objects, Jupiter's moons | The object asked for. Horizons is asked for geocentric positions and parallax is applied locally, so the site stays on the PC (`src/sky/Ephemeris.h`) |
| `api.open-meteo.com`, `www.7timer.info`, `api.weather.gov` (US sites, alerts) | Weather and the seeing forecast (`SkyWeatherClient`) | **Site latitude and longitude** to two decimals (about 1 km) |
| A time server (`TimeServer`, default `pool.ntp.org`) | Checking the PC clock | An NTP request |
| `nominatim.openstreetmap.org` (dashboard only) | Turning an address into coordinates, and back | The address typed, or the coordinates |

Never sent anywhere: frames, recordings, logs, the token, `rig.ini`.

**On the LAN, never gated by `NetPolicy`:** Ollama on `localhost:11434` (the
assistant), Leoben if `LeobenUrl` is set (sent `LeobenToken` as a bearer
token), and the dashboard.

**The AI assistant is local.** It talks only to Ollama on the same PC. The
context it is given includes the session log and live state, and the site
never reaches the model at more than one decimal (`tests/ai_context_facts.cpp`).
The token is never written to the log, because the assistant reads the log.

---

## What stays out of the repository

- No real-world location ships. The site defaults to 0,0 and is set in
  `rig.ini`, which is gitignored, as are logs, captures and observation history.
- The dashboard asks for a location rather than defaulting to one.
- **One finding from the [2026-07-11 security review](https://github.com/Maligzar/RadukCapture/blob/master/docs/SECURITY_REVIEW_2026-07-11.md)
  is still open**: §2, about what the git history holds. Read it before
  treating the repository as fully sanitised.

---

**Next:** [Telemetry and Dashboard](Telemetry-and-Dashboard) · [Failure Modes](Failure-Modes) · [Configuration Reference](Configuration-Reference)
