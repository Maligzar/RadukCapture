# Phase 204: flights overhead

The owner, 2026-12-19: "I want a phase to bring in FAA flight data so when a plane flies overhead we see it and know that it is a flight." Then: "I want it fed from a direct source never from Elminster", and "If it's unavailable that's OK. Just have an indicator on the main view screen for flight data and color green if active and red if down." Status: [`PHASE-STATUS.md`](PHASE-STATUS.md).

## Bottom line

A plane crossing the field, or passing close to it, should be named on screen and in the recording, instead of leaving a streak nobody can explain. The data is live ADS-B positions for the circle round the site, asked for directly from StarMachine. Five stages: the feed with its indicator (built), the sky position from the site, the map and an on-field label, the recording's tag, and a warning before a crossing.

## The data, and why this source

**Not FAA data.** Aircraft broadcast their own GPS position, altitude, speed and identity about twice a second (ADS-B, 1090 MHz). Volunteer receivers pool what they hear, and several aggregators serve the pool. The FAA's own feeds (SWIM) are not open to a hobby client.

**What Leoben uses, read 2026-12-19 from `RadukIRL/Leoben` `modules/anthem_watch.py`:** `https://api.adsb.lol/v2/lat/{lat}/lon/{lon}/dist/35` every 10 s, keeping aircraft within 35 km of home, served in `GET /anthem/data`. Two things found on the way, for Leoben's own sake:

- adsb.lol's published API (its `openapi.json`, read 2026-12-19) now meters clients without a key at **500 requests a day**; a 10 s poll asks 8,640. If that limit applies to Leoben's address, its aircraft list is empty most of the day. `GET /anthem/status` shows `errors.aircraft` counting up when it is. (Inferred from the published limit, not observed on Elminster.)
- `dist` is in nautical miles in that API, so Leoben asks for 35 nm (65 km) and trims to 35 km. Harmless.

**What RadukCapture uses: [adsb.fi](https://adsb.fi)'s open data**, `https://opendata.adsb.fi/api/v3/lat/{lat}/lon/{lon}/dist/{nm}`. No key, 1 request a second, no daily cap, the same ADS-B Exchange v2 format. Terms: personal, non-commercial use, and credit adsb.fi by name (the log and the Help do). Chosen over adsb.lol for the daily cap alone.

**The alternative that needs no internet:** a receiver on the home network (an RTL-SDR stick and a small antenna on a Raspberry Pi or on StarMachine, running readsb or tar1090), serving `aircraft.json` in the same format. `FlightSource=receiver` reads it. Not bought or set up; the owner's call. It is the only source that honours [rule 7](Phase149-Plan-Any-ZWO-Camera.md#rules-for-every-phase-from-146-on) at a dark site.

**One source at a time, no fallback** (the owner: "if it's unavailable that's OK"). Down is shown, not worked around.

## Stages

### 204.0 The feed and the indicator: BUILT 2026-12-19

- `src/net/FlightFeed.h` (pure, gated by `tests/flight_feed.cpp`, 67 checks):
  - Parses the v2 format from adsb.fi or a receiver: hex, flight, registration, type, lat/lon, pressure and geometric altitude, "ground", ground speed, track, climb rate.
  - Reads only each aircraft's own members, so a nested `lastPosition` (a fix over a minute old) never stands in for a missing position.
  - Places each position on StarMachine's clock from `seen_pos`, so a feed's clock never ages or freshens an aircraft. A fix over 60 s old is dropped.
  - Refuses a reply cut short rather than reading half of it; `"ac": null` is an empty sky, not a failure.
  - Dead-reckons a position up to 30 s ahead from speed, track and climb, for 204.1 to 204.4.
  - Trims to `FlightRadiusKm` (default 40) round the exact site. The request carries the site rounded to 0.01 deg (about 1 km), with the circle widened 1 nm to cover it.
  - The indicator: **green** `FLIGHTS n` (aircraft in the air) while a good reply is under 30 s old, **red** `FLIGHTS DOWN` otherwise, with the reason; grey `FLIGHTS OFF` only for `FlightSource=off`.
- `src/net/FlightClient.h`: its own thread, every 5 s while the feed answers and every 15 s while it does not. The internet request goes through `SatDesk::HttpGet`, so `Offline=1` asks nothing and a missing network is noticed once (phase 151). The log gets `[FLIGHTS]` lines on changes only.
- `src/gui/StatusBar.h`: the `FLIGHTS` field on the status strip across the top of the main view, priority 2 (beside FPS), with a hover tip.
- `rig.ini`: `FlightSource` (`internet` default, `receiver`, `off`), `FlightReceiverUrl`, `FlightRadiusKm`.
- **Not proven:** the live adsb.fi reply. The parser follows the documented v2 format and was checked against samples; the cloud this was built in may not reach adsb.fi. Clear-night item 137 checks it on StarMachine, indoors.

### 204.1 Where each aircraft is in the sky: BUILT 2026-12-26

Phase 213.0 (the Sky Map, 2026-12-21) built the look angles first, in `src/sky/AircraftSky.h` (WGS84 to east-north-up, range, the map's trail; `tests/sky_scene.cpp` holds the two hand-worked cases below). 204.1 finished it on 2026-12-26: `PressureAltToTrueFt` corrects a pressure altitude by the day's sea-level pressure (the ISA formula, as an altimeter set to that pressure reads); `src/net/FlightWatch.h` builds each aircraft's dead-reckoned path through the site's sky over the next 30 s, a point a second; `ClosestApproach` finds the closest it comes to where the scope points, searched between the points, with when, how fast it crosses, and its altitude and range then. The map rings an aircraft amber when it is within 3 deg of the scope now or on that path, and its hover says "passes 0.8 deg from the scope in 12 s". `tests/flight_watch.cpp` gates it. Not yet tried on the rig (clear-night item 188).


- Topocentric altitude, azimuth and slant range from the site (rig.ini latitude, longitude and elevation) on WGS84: geodetic to ECEF to the local east-north-up frame. Uses geometric altitude when the feed has it; pressure altitude otherwise, corrected by the day's sea-level pressure from the weather (phase 165) where there is one.
- Angular rate across the sky, and the closest approach to a given RA/Dec (the target, or where the scope points) over the next 30 s, from the dead-reckoned track.
- Gated by a test against hand-worked cases: an aircraft at 35,000 ft directly overhead is at 90 deg; one 10 km north at 10,000 ft is at about 16.9 deg altitude, azimuth 0.
- **Accuracy budget**, to be measured: a 10 s old fix dead-reckoned is good to about 100 m along track; at 10 km range that is about 0.6 deg, a few fields of view at the 8SE's plate scale. So 204.1 can say "near the field", and only a fresh fix (a receiver) can say "in the field".

### 204.2 On the map and in the frame: BUILT 2026-12-26

The map half came with the Sky Map (213.0: the plane, its flight and height, a 90 s trail, "Aircraft n" while the feed answers). 204.2 finished the frame half on 2026-12-26: `net/FlightWatch.h`'s `FieldFromOptics` (the field from `PlateScaleArcsecPx` and the frame in pixels, centre to corner) and `PassesNearField` (every aircraft in the field now, crossing it, or passing within one field of it in the next 30 s, in that order); the preview's information band names the first ("AAL1234 B738 31,000 ft, 12 km - crosses in 8 s"), amber when it is in the field or will cross it. One change from the plan below: the line sits in the band beside the image, not at the edge of the frame, because phase 207's layout contract keeps indicators off the image and the camera's rotation on the sky is not known without a solve. `tests/flight_watch.cpp` section 6. Not yet tried on the rig (clear-night item 189).


- The sky map plots each aircraft above the horizon as a small plane symbol on its track, with its flight and altitude, refreshed with the feed; a tail of the last minute.
- The preview labels an aircraft predicted inside the camera's field, or within one field of it: "AAL1234 B738 31,000 ft, 12 km". It never covers the planet; it sits at the edge the aircraft is crossing from.
- The `FLIGHTS` indicator is unchanged; the map says the same thing when the feed is down, so an empty map is never read as an empty sky.
- After PR #414 (the map's East right) merges, so the two do not edit the map at once.

### 204.3 Tagged in the recording: BUILT 2026-12-26

`core/AircraftRun.h` keeps, while a run records, each aircraft that came within 2 deg of where the scope pointed (`kAircraftRunNearDeg`; a constant, not a rig.ini key yet): its closest approach, when, about which frame (from the frame count and the run's rate at each look), and its first and last moment inside the field. main.cpp looks once a second through `net/FlightWatch.h`'s `RunSightings` (each aircraft's closest over the next 1.5 s, so looks overlap and a crossing between two is caught at its closest) and hands them to `CaptureManager::NoteAircraft`. The stop writes the observation record's `aircraft` line, the `run_tag` `aircraft` row, and `golden_candidate` when one crossed the field. `tools/ser_record.py` treats `aircraft` alone as releasing; the candidate mark is what holds the SER. Gated by `tests/aircraft_run.cpp`, `tests/flight_watch.cpp` section 7 and `tests/observation_record.cpp`. Not yet tried on the rig (clear-night item 190).


- Every aircraft that came within a set angle of the field during a run (default 2 deg) goes into the run's sidecar and its `telemetry.db` record: flight, type, closest approach and when, altitude, range.
- A run where one crossed the field gets the `run_tag` `aircraft`, a candidate for the golden archive (phase 203.3, the owner's criterion: "a transition caught such as a satellight, airplane, NEO").
- The frames the crossing spans are noted, so 203.4's best-frames clip can keep them.

### 204.4 A warning before a crossing: BUILT 2026-12-26 (the warning; the auto-recording is not)

`net/FlightWatch.h`'s `CrossingWarner` takes `PassesNearField`'s list once a second: the soonest aircraft whose path goes through the frame in the next 30 s gets a countdown on the notification bar (`NotificationBar::UpdateWarn`, amber, the words changed in place) and one cue (`ToneSynth`'s new `Cue::Aircraft`, two notes at 820 Hz, with `AudioCues=1`); "in the field now" once at the pass; the same aircraft is not warned of again within a minute of its pass; a near miss never. `rig.ini` `FlightWarn` (1 default, 0 off). The optional auto-recording below is **not built**: it would start a capture from the flight feed, which needs its own thought about what it may interrupt, and it waits for the owner's word. Gated by `tests/flight_watch.cpp` section 8 and `tests/tone_synth.cpp`. Not yet tried on the rig (clear-night item 191).


- When an aircraft's predicted path crosses the field within the next 30 s, the notification bar says so, with a countdown and an audible cue (AudioCues).
- Optionally (off by default, rig.ini): start a short recording when one is predicted to cross the target. Same countdown machinery as the transit planner (phase 190).
- Only as good as 204.1's accuracy budget allows; a receiver makes it worth turning on.

## What it never does

- Never asks Leoben or Elminster for anything (the owner, 2026-12-19).
- Never blocks start-up, a capture, a GoTo or the lock: down is a red field and a log line.
- Never sends the site's exact position: rounded to about a kilometre.

## Clear-night checklist

Item 137 (indoors first, then the sky): the indicator, the live reply, and a plane you can see in the list.
