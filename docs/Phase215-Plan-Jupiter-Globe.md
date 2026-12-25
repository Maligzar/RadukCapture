# Phase 215 plan: Jupiter turning on the object panel, from the owner's own images, and the Red Spot's next event always on screen

Planned 2026-12-20. Not built: the owner picks the first stage.

The owner, 2026-12-20, in order:

> Plan a phase that has the view panel show Jupiter rotating. We are going to use my images for this

> It needs to predict GRS events

> So when Jupiter shows it's always telling the viewer when the next GRS event is

And his standing rule for anything this app tells a viewer (2026-12-20, on the facts panel): "I don't want anything making anything up". Here that means a part of the globe this telescope has not imaged is shown as not imaged, never filled.

Claim labels in this plan: **measured** (worked out from the tree or a run), **recalled** (from memory or published figures, not checked tonight), **inferred** (reasoning, not yet measured).

## What is already here (audit, master `e6e2ca1`)

| Piece | Where | What it gives this phase |
|---|---|---|
| Central meridians I, II and III at any moment | `sky/JupiterEvents.h` `CentralMeridians` (phase 137) | The longitude facing us for every image's timestamp and for "now". System III within 0.04 deg of Horizons (measured, `tests/jupiter_events.cpp`) |
| The Red Spot's longitude with an epoch and a drift | `GrsModel`, rig.ini `GrsLonSys2`, `GrsEpoch`, `GrsDriftDegPerMonth` (defaults 91, 2026-06-01, +1.75 deg a month, Sky & Telescope's assumption); a 60-day staleness warning | The model 215.0 and 215.1 extend. A degree is 1.65 minutes of transit time |
| Red Spot transits in a window | `GrsTransits` | The transit time. Nothing yet for the spot coming into view or leaving it |
| What is on the disc now, prime spells, the next 8 hours | `sky/JupiterPlan.h` (phase 144): `OnDisc`, `DiscLine`, `PrimeEndJd`, `TonightLines`, the Red Spot window of +-50 min | The "well placed" window and the judge of whether the site can see it. Used by Autorun, the assistant and FITS `JUPDISC` |
| Moon and shadow events | `JupiterEvents.h`, `core/JupiterDesk.h` (Horizons, cached 3 days) | "The Red Spot with Io's shadow" coincidences |
| A countdown that ends in an action | `core/TransitDesk.h` (190.1, satellite transits of a body) | The countdown pattern. **190.1 is satellite crossings of the Sun, Moon and planets, not the Red Spot.** Nothing in it predicts Red Spot events, so 215.0 reuses its countdown wording and timing, not its predictions |
| Each SER's record, with central meridians, kept after the file goes | `ser_record` and `stack` tables in `telemetry.db` (phase 203; the stack linked beside its SER, 203.2), `tools/ser_record.py` | Every stacked image's UT midpoint and CM I/II/III without opening the SER. The midpoint comes from the SER's own timestamp trailer |
| WinJUPOS naming and a sidecar with central meridians | `core/WinJuposPackage.h` (192.1) | The comparison 215.3 is checked against |
| The audience screen | `gui/ObjectPanel.h` (phase 92, `Shift+I`): "every element is a real measurement, a real fact, or a label", and a section with nothing to say is not drawn | The globe's home |
| Rotating facts | PR #442 (214.0, open): one fact at a time, from the knowledge base or this telescope's log, checked by `GroundedIn` | The globe and the Red Spot line sit beside it, not inside it (see [Beside the facts](#beside-the-facts-pr-442)) |
| A CPU 3D renderer off the GPU | PR #438 (212.0, open): `core/Raster3D.h`, background-mode thread, `core/DeckBudget.h` caps frame time (5 fps and 4% of a core while recording) | The cost model, and the bitmap format (BGRA premultiplied) the globe hands to Direct2D |
| The Sky Map's scene/draw split | PR #441 (213.0, open): `sky/SkyScene.h` builds a display list, `gui/SkySceneD2D.h` draws it | The pattern for keeping the globe's maths testable away from the window. I found no planet globes in #441's description, so nothing is shared beyond the pattern |

The material on the owner's side: the 2026-12-12 Red Spot stack (run 1107_7), a 31-frame GIF from that night whose belts sit about 35 deg off the frame's axes because the alt-az mount turns the field (from the post-processing work, not re-measured here), and the SER records in `telemetry.db` on StarMachine. Not read for this plan, on purpose: StarMachine was imaging.

## The three alternatives, steelmanned

**A. Play back his own frames (the GIF route).** Take a run's stacks in time order and animate them, derotated to one orientation.
For: every pixel shown is a pixel he captured, nothing is projected, it works tonight from what exists, and it is the most honest picture possible.
Against: it only turns as far as the run lasted (about 36 deg of System II an hour, measured from the rate), it jumps with the seeing, it cannot show "now", and it cannot show the side he has not imaged. It is a replay, not a globe.

**B. Let WinJUPOS make the map, and render that.** WinJUPOS is the standard amateur tool for exactly this: it measures the disc, derotates and projects maps, and 192.1 already names files for it.
For: measurement-grade, proven by the JUPOS team's own work (recalled), and no projection code of ours to get wrong.
Against: each image needs its outline frame fitted by hand in WinJUPOS's window, so it is never automatic, it is a second program in the loop, and the app cannot refresh the globe after a night by itself. It does make an excellent check on ours.

**C. The app builds its own map from his stacks and renders a lit globe (recommended).** Each stack is fitted, corrected for limb darkening and projected into a System II map; maps from a short window of nights are blended with each pixel's date kept; the globe is ray-cast from that map at the current central meridian.
For: automatic after each session, it shows "now" with the spot where it is, gaps come out as gaps because a pixel with no source has no value, and every step is plain C++ the bench can gate.
Against: the most code, and the disc fit and limb correction are where a bad map comes from. One WinJUPOS map of the same night is the check (215.3).

Rejected without a stage: a published map (JUPOS, PVOL or Juno) wrapped on a globe breaks "use my images"; drawing on the GPU competes with the debayer (the reason #438 renders on the CPU).

**Recommendation: C, with A's honesty kept as stage 215.2** (one image's hemisphere on a globe, nothing else), and B as the acceptance check. Confidence: medium-high that C is right; what would flip it is 215.3 failing to match WinJUPOS within a degree or two of longitude on the same night, in which case 215.3 imports WinJUPOS maps instead and the renderer stays.

## Where his images come from

1. **The stack.** The `stack` table (203.2) links each AutoStakkert output to its SER. A stack is the only input the map uses; raw frames are never projected.
2. **The moment.** The SER's UT midpoint from `ser_record` (the timestamp trailer), never the file's date. A stack of a 90 s run is a 90 s smear in System II (0.9 deg, inferred from 36.3 deg an hour), so runs past the derotation limit (`core/DerotationLimit.h`) are refused or weighted down.
3. **The central meridians** at that midpoint: `CentralMeridians`, the same function as the FITS `CMSYS2` header, so the map and the records cannot disagree.
4. **The quality.** The Detail meter (185) and the seeing figure for the run, when recorded, weight the blend.
5. **telemetry.db** holds the rest: the mount's altitude and azimuth at the run for the field rotation cross-check, and the run's target and profile.

## From dated images to a map

For each stack:

- **Fit the disc.** Find the limb at sub-pixel precision and fit an ellipse with Jupiter's flattening (0.0649, recalled IAU) fixed: centre, equatorial radius, and the direction of the polar axis.
- **The axis angle comes from the image, cross-checked against the mount.** On this alt-az mount the field turns through the night, and the camera's own angle on the tube is not recorded. So the polar axis is measured twice: from the ellipse, and from the belts (the strongest straight features on the disc, found by their direction across the central third). The prediction from the parallactic angle at the run's alt-az (`ScreenRotation`, the mount's record) only has to agree with the measurement within a few degrees, after one fitted camera offset per session. Disagreement refuses the image with the reason logged. This is how the GIF's 35 deg tilt is taken out.
- **Sub-Earth latitude and the pole's position angle** for the moment come from the ephemeris (the planet's orientation is a few degrees each way and changes slowly; recalled). The phase angle (under 12 deg, recalled) puts a slight terminator on one limb; the side it falls on is excluded from the map.
- **Remove limb darkening.** A Minnaert law, brightness proportional to mu0^k x mu^(k-1), with k fitted per channel per image from the disc's own radial profile. Only the part of the disc with mu above 0.5 goes into the map (about 60 deg of longitude each side of the central meridian, inferred), because foreshortening and the correction's error grow fast beyond it.
- **Project** into a System II cylindrical map, planetographic latitude on the vertical, at 0.5 deg a pixel (720 x 360). At Jupiter's size this December (about 43" across, about 106 px radius at 0.203"/px, inferred from the distance) one degree of longitude near the centre is about 1.7 px, so 0.5 deg a pixel does not throw detail away.
- **Blend** maps from a window of nights, weighted by mu, the Detail meter and recency. Every map pixel keeps the date of its newest source. Colour is balanced per image against the overlap with the blend so far, never against a reference picture.

The equator turns faster than System II (System I is about 7.6 deg a day ahead, from the two rates), so equatorial features smear if the window is long. The window is therefore 3 days by default (a setting); 215.5 handles the equatorial band in System I if the owner wants longer windows.

## What coverage it needs, and what a gap looks like

Each stack contributes about 120 deg of longitude. System II turns 36.3 deg an hour, so a night with 4 to 5 hours of Jupiter covers roughly 265 to 300 deg (inferred). The central meridian at the same clock time moves about 150 deg from one night to the next (870.27 deg a day less two turns), so a second night in the window usually closes the gap, and three nights almost always do (inferred; 215.3 measures it on real nights).

A gap is shown as a gap:

- On the globe, a longitude with no source in the window is drawn as the dark limb colour with a fine hatch, and its edge is a thin line, so nobody reads it as a dark belt.
- The panel says it in words: "Imaged: 285 of 360 deg, Dec 17 to Dec 19. Not imaged: 210 to 285 deg."
- Older parts fade toward grey with their age inside the window, and the panel says the oldest date shown.
- Nothing is interpolated across a gap, inpainted, mirrored or taken from another source. A map with under 90 deg of coverage is not drawn as a globe at all; the panel shows the single best stack instead (215.2's view).

## Rendering the globe

- **Ray-cast, not triangles.** For each pixel in the globe's square, intersect the oblate spheroid, read off planetographic latitude and System II longitude at the current orientation, and sample the map. It is exact at the limb and needs no textured triangles (Raster3D has Gouraud colour only). Pure C++ in `sky/JupiterGlobe.h`, bitmap out in #438's BGRA premultiplied format.
- **Lit like the real planet.** The Sun's direction from the phase angle puts the terminator where it is tonight; limb darkening is put back with the k fitted from his own images, so the edge looks as it did in the eyepiece. Both are the measured physics of the planet, not texture.
- **The Red Spot where it really is now.** The map shows the spot where it was when imaged. 215.0's model says where it is now; the globe draws a thin ring at the predicted position, separate from the image texture, so a viewer can see both and the image is never moved to fit the prediction.
- **Orientation:** north up (the default for the audience) or as the camera sees it tonight (the field rotation, matching the main view). A setting.
- **Speed:** real time (one turn in 9 h 55 m 41 s, about 0.6 deg a minute, so it barely moves), sped up (default one turn a minute), or paused at "now". The panel always labels which ("TURNING 600x").

## The Red Spot's next event, always on screen

Whenever the object panel shows Jupiter, one line under the globe, always present and never rotated away:

> RED SPOT crosses the centre in 1 h 12 min, at 9:41 PM. Well placed 8:51 to 10:31 PM. Jupiter 38 deg up then.

The events, in the order they come:

| Event | When | Source |
|---|---|---|
| Comes into view at the east limb | central meridian 90 deg short of the spot, about 2 h 29 m before transit (90 / 36.26 deg an hour) | new, `GrsEvents` beside `GrsTransits` |
| Well placed starts | 50 min before transit | `kGrsWindowMin`, phase 144 |
| Crosses the central meridian | `GrsTransits` | phase 137 |
| Well placed ends | 50 min after | phase 144 |
| Leaves view at the west limb | about 2 h 29 m after | new |

Each is judged for the site (Anthem, from rig.ini; Jupiter above the horizon limit and the Sun below -6 deg, the same judge `J` and `TonightLines` use). When the next event is not visible from the site, the line says so and adds the next one that is: "Next transit 3:18 AM, Jupiter set. Next you can see: 8:04 PM tomorrow." A moon or shadow on the disc at the same time is added from 144's events: "with Io's shadow".

The line also says where the spot's longitude came from, small, under it: "Spot at 92.4 deg (System II), from your images, 4 measurements, latest Dec 19", or "from rig.ini, ALPO, Dec 1, 19 days old". A stale or disputed figure says so in amber.

The same next-event line goes to the main view's dock info lines on a Jupiter target (the view layout contract puts a measurement there, one home per reading), with the short form "GRS CM 1h12m". The assistant's snapshot already carries the transits (144).

## Keeping the spot's longitude current

The spot drifts in System II and is not computable. Two sources:

- **Measured from his own stacks (recommended as the primary).** In 215.1 each fitted stack with the spot within 50 deg of the central meridian gives one longitude: the spot's centre, found as the reddest compact oval in the South Tropical Zone, at about 22 deg south (recalled), converted through the fitted disc and the image's central meridian. At about 1.7 px a degree, one stack is good to roughly a degree, and a run's several stacks average below that (inferred, to be measured on real stacks).
- **A published value, entered by hand as today** (rig.ini `GrsLonSys2`, `GrsEpoch`, `GrsDriftDegPerMonth`, from ALPO, the BAA or JUPOS), kept as the cross-check and the fallback. No automatic fetch: none of those publishes a stable machine-readable feed that I know of (inferred), and phase 151 requires the app to work with no internet. **Superseded by phase 225.0 (2026-12-25):** JUPOS publishes every measurement as WinJUPOS `.mea` files in one archive (`rPosiData.htm`, "MEA archive"), which the app now fetches weekly at most, keeps on this PC only, fits and backtests (`sky/GrsData.h`, `core/GrsDesk.h`); rig.ini's figure is the fallback.

**The drift model.** A straight line, longitude against date, fitted to his measurements from the last 60 days with each weighted by its fit quality (Theil-Sen, as 205.0 does, so one bad stack cannot swing it). His measurements become the source when there are at least 3 in 30 days spanning at least 7 days and their scatter about the line is under 2 deg; otherwise rig.ini's figure is used. When both exist and the predicted transit differs by more than 3 deg (5 minutes), both are shown and the line turns amber. The spot also oscillates in longitude with a period of about 90 days and an amplitude of about a degree (recalled; the oscillation itself is published), which a 60-day line partly follows and partly averages; that limit is stated, not modelled. Every measurement is written to `telemetry.db` (a `grs_measure` row: run, time, longitude, latitude, fit quality), so the history outlives the stacks.

## Beside the facts (PR #442)

The facts panel rotates one fact every 15 minutes in the narrative's place. The globe and the Red Spot line are not facts and do not rotate:

- Layout on Jupiter: the globe at the top of the panel's body, the Red Spot line directly under it, the rotating fact below that. Other targets are unchanged.
- The Red Spot line is computed from the ephemeris and the longitude source, so it carries its own label (COMPUTED, and the source line), not #442's FROM THE KNOWLEDGE BASE or FROM THIS TELESCOPE'S LOG.
- The local AI never words the Red Spot line. A fact about his Red Spot history ("4 measurements of the spot this month") may enter #442's deck from `grs_measure` rows, checked by `GroundedIn` like any other.
- Built after #442 merges, so the layout is changed once.

## Cost: nothing on the capture path

- Map building runs after a session (or on demand from the panel), on one background-mode thread, never while `IsRecording()`; a recording that starts mid-build pauses it. About 30 stacks a night is the expected load (inferred).
- The globe renders on the same kind of thread as #438's deck and under the same `DeckBudget` rules: a frame-time cap, 1 fps while recording (the turn is slow anyway), nothing while the panel is hidden. A `[GLOBE]` log line each minute reports the average and longest render, as `[DECK]` and `[SKYMAP]` do.
- The GPU is not touched. Bench figures go in each stage's PR; StarMachine's own figures are a clear-night item.

## How it ties in with the deck and the Sky Map

- **Deck (#438):** the globe is a bitmap producer in the deck's format, so the deck can show it as a sixth panel later at no new cost. Not part of this phase unless the owner asks.
- **Sky Map (#441):** the same split as `SkyScene` / `SkySceneD2D` (maths pure and tested, drawing thin). The Sky Map's Jupiter marker could open the object panel; nothing more is planned.

## Stages

- **215.0 The Red Spot's events and the always-on line.** `GrsEvents` (into view, well placed, transit, out of view) beside `GrsTransits`, judged for the site, the next visible one found; the object panel's Red Spot line and its source line; the main view's dock line on a Jupiter target. Uses rig.ini's longitude until 215.1. No images needed. Gates: `tests/jupiter_events.cpp` (event times against the transit, the 2 h 29 m limb offsets, a transit in daylight skipped to the next visible one) and `tests/object_panel_text.cpp` (the wording, the amber stale case). Size S.
- **215.1 The spot measured from his stacks.** `sky/JupiterDisc.h` (limb fit, axis from the ellipse and the belts, the mount cross-check) and the spot finder; `grs_measure` rows; the drift line and the source choice above. A command-line runner so Elminster can run it on the E: drive's stacks too. Gates: synthetic discs with a known axis, spot and noise; then the 2026-12-12 stack 1107_7, whose spot longitude is compared with a WinJUPOS measurement of the same stack. Size M.
- **215.2 One stack on a globe.** The disc fit's hemisphere, limb-corrected, on the ray-cast globe, turning only through what that stack saw (about plus or minus 60 deg), the rest drawn as not imaged. The honest first globe: it is alternative A on a sphere. Size M.
- **215.3 The map from a window of nights.** Projection, blend, per-pixel date, coverage report, hatch for gaps, colour balance on overlaps. Acceptance: one night's map against WinJUPOS's map of the same stacks, features within 2 deg of longitude. Size M-L.
- **215.4 Lighting, speeds and orientation.** Phase angle, limb darkening restored, the predicted-spot ring, north up or as the camera sees it, the speed setting, `[GLOBE]` cost line. Size S-M.
- **215.5 (optional) The equator in System I.** For windows longer than 3 days. Only if 215.3 shows the smear.

## The contract (every stage)

- Nothing invented: a map pixel exists only where a stack put it; gaps are drawn and named; the spot's predicted position is a mark, never a moved texture.
- Every figure says its source and its age.
- Bad input is refused and counted, with the reason in the log: a disc fit whose axis disagrees with the mount, a run past the derotation limit, a stack with no SER record.
- Never on the capture path: no map work while recording, the render capped, the GPU untouched.
- Offline: no network needed for any of it.

## What I could not check

- The real stacks: where AutoStakkert's outputs sit and whether every one is linked in `stack`, because StarMachine was imaging and not touched.
- A current published Red Spot longitude to compare with rig.ini's default; a search did not turn one up tonight.
- Jupiter's size, the oscillation's amplitude, the spot's latitude and the coverage figures are recalled or inferred above, not measured.
- The 35 deg tilt is from the post-processing notes, not re-measured.
- #438, #441 and #442 are open; this plan assumes they merge as described.

## Clear-night items this phase will owe

To be numbered at merge: 215.0's line seen on the panel at a real transit, the predicted time against the eyepiece within 5 minutes; 215.1's measurement against a published figure; 215.3's coverage after two and three nights; the globe's render cost on StarMachine during a 4K recording.
