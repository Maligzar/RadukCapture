# Phase 207: the main view gives the image the room

The owner, 2026-12-19, with a screenshot of the emulator's main view:

> one more change ahead of the release and Readme and Wiki updates. I want the UI improved. With all of the changes the view and telemetry data can be shifted around to allow more of the view field to be available. There is also repeating of telemetry data that we should have removed. The focus and temp telemetry should have a clear time clock as well. You should think in creative ways to improve the visibility look and feel of the telemetry data and the viewer so that we can deliver a world class experience to me, the primary user, but really for anyone to benefit.

And a correction the same morning: the tube, mirror, AIR, DEW, RH and CLOUD readouts stay on screen as they are, not labelled as inferred ("We do that in the database to ensure accuracy. For a user we present this in a way they can consume it to make their own decisions. These are also stumps for when I add in real telemetry data for all of them").

## What the screenshot showed (audit)

| Finding | Where in the code |
|---|---|
| The image fitted inside 36 above and 30 below and centred, so a 16:9 frame in a tall preview left about 330 of dark band, half above and half below, unused | `PreviewRenderer::CalculateZoomedRect` |
| The histogram (268x104), the sharpness graph and the 520-wide telemetry panel all drawn over the image, in the corners, while that band sat empty | `DrawSidePanels`, `DrawQualityGraph` |
| The focuser's position twice (strip `EAF 153948`, panel `FOCUS 153948`), the camera and focuser temperatures twice (strip `CAM 72.3°F FOC 64.9°F`, panel `FOC 65°F CAM 72°F`) | `StatusBar::Draw`, `focushud::BuildPanel` |
| The tube against the air twice: `Tube-air +4.1°F` over `Mirror: learning, tube +4.2°F` | `focushud::PanelLines`, `thermalfeed::Describe` |
| The plots' only time reference: "last 15 min" | `focushud::SpanText` |
| "scroll = zoom" under ZOOM on every pass of every night | the HUD block in `RenderFrame` |

Today's new indicators already have homes off the image: FLIGHTS in the status strip (204.0), the pointing model's line in Mount Control (176.9), RIG MODEL in TOOLS (205.0), DB on the rail (206.0). The strip gains the room the duplicates gave up, which is what FLIGHTS needs at narrow widths.

## The layout

`core/ViewLayout.h` decides, every pass, from the preview's size and the fitted image's:

- **Band below** (`dock-bottom`): the spare height is at least 150. The image moves to the top; one band along the bottom holds the histogram, the sharpness graph and FRAMES on the left and the telemetry panel across the rest. Capped at 360 high; any more spare centres the image above it.
- **Column beside** (`dock-right`): the spare is width instead (a square ROI on a wide screen), at least 300. The ZOOM column moves in to the image's own top-right corner.
- **Corners** (`overlay`): no spare room, a zoom, `U`, or no frame. As before.

Rules it keeps, each held by `tests/view_layout.cpp` at 1280x720, 1600x900, 1920x1080, 2560x1440 and the screenshot's 1274x1048 with five frame shapes: nothing in a dock touches the image; every instrument is inside its dock; the image is never smaller than the old FIT; a frame limited by height is larger (the margins are now 8 and 8).

![Your window, full sensor, toggles on](images/phase207/mockup-your-window-full-sensor.png)

![Your window, 640x480 ROI, toggles on](images/phase207/mockup-your-window-640.png)

The pictures above are mockups drawn from the layout's own numbers as of 207.0c (the boxes are exact; the plot contents and button looks are illustrative). The UI tour's `view1280` to `view2560` shots are the app itself.

## The telemetry panel

- **A clock.** `focushud::TimeTicks` puts local times under the plots on whole steps (1, 2, 5, 10, 15, 20, 30 min, 1-6 h, as many as the width holds), a faint line at each through every plot, and `now` at the right end. The axis replaces "last 15 min".
- **Where each line is now**: a dot at the end of every line, in its colour.
- **Wide panels** (a band): the text lines run along one row; each plot's key sits in a column beside it, the range on top and the readings two to a row, so the plots keep the full height and width.
- **The plots fill the dock**, sharing its spare height by their own sizes (up to three times).
- Lane names (TEMP, AIR) in each plot's corner.

## One home for each reading

- The panel owns the readings with history. While it shows the FOCUS key with its reading, the strip drops `EAF <position>` (keeping `EAF MOVING`, a state); while it shows the TEMP keys with CAM (and FOC with a focuser), the strip drops `CAM .. FOC ..`. Whenever the panel is not showing them (hidden, a zoom, too small), the strip carries them again. `PreviewRenderer::PanelCarries` -> `StatusBar::SetPanelCarries`.
- The trend line keeps its trend and leaves the tube's figure to the mirror line while the mirror line carries it (`focushud::ThermalSaysTube`). Every value stays on screen.

## Proof

- Bench: `view_layout` (new) and `focus_hud` (the dedupe and the clock, items 18 and 19).
- UI tour: `WINDOW:SIZE WxH` (a scenario press) sizes the main window, `[VIEW] layout <mode> <preview>` logs each change, and the tour shoots `view1280`, `view1600`, `view1920`, `view2560` and `viewnight`.
- On the rig: clear-night item 144 (indoors).

## Not in this phase

- A key to cycle the layouts by hand (auto only for now).
- Moving the top-right status labels (CLIP, RGB ALIGN, STACK, DETAIL, SEEING) into the dock.

## 207.0b: the owner's review on his screen (2026-12-19)

> very good one mionor change. lower left looks like we have some bleeding and we can move frames up. also can show FPS there as well as write speed when recording

> while slewing it changed the view when it should not have. this may have happened bnecause it changed the ROI. make sure the changes to the UI persist.

- The sharpness box is 72 high (was 56): its three label rows ran out of it ("RUN AF" under the edge); in a short box the labels use the 12 px font.
- FRAMES sits right under the sharpness graph, with the FPS (the strip drops its own while the band shows it) and, while recording, `WRITE n MB/s` from the bytes written each second.
- The band always holds when the preview can take one: kDockStdH 244 below, or kDockStdW 400 beside, whichever leaves the image larger; spare letterbox still goes to the dock. A zoom keeps it. A band stays a band through an ROI change unless the column gives a quarter more image (`Input::prefer`). Only `U` or a tiny preview gives the corners.
- His window reached past the screen (the strip's `[Venus]`, ZOOM and the labels cut at one edge, FRAMES cut at the bottom). The view now lays out in the part the monitor's work area shows, and the `[VIEW]` line says how much was off. The labels down the right never wrap. The band keeps 26 clear at its foot as the corners did.
- The lane's name moved from the plot's corner (where a new night's lines start, so "TEMP" sat on them) to the head of its key column. The words get 20 rows and a full gap before the first plot (the Mirror line's foot was cut). The key column is 264 wide so `FOCUS 153948` fits with its reading.
- Clicks in the dock never start an ROI box, even over a zoomed image running under it.
- `tests/scenarios/view-roi.scn`, a CI gate: at his preview size (1262x1000, set with `VIEW:SIZE`) the band comes up, then 640x480 and FULL and a zoom log no layout change, and nothing is clipped.

## 207.0c: every overlay a home (2026-12-19)

> be intent driven with the redesign. We have lots of other features that overlap into thei UIO. Cliop. Ghost. the Reticle. and evnetually the other tabs too

> Tabs after release

- [The view layout contract](View-Layout-Contract.md): the regions (strip, tool row, image area, dock, notices), every overlay and readout with its home, and the rule for a new feature.
- The tool row (36) is back above the image: the view buttons sat on the image once 207.0 started it at 8.
- View states are chips in the tool row, measured, right-aligned, with short forms; RETICLE ON and GHOST text dropped (their buttons light).
- SEEING, LIVE/STACK and DETAIL are the band's info lines (three rows under FRAMES; the band's standard height is 294).
- The rose anchors under the tool row in the image area.
- `[VIEW] readouts N chips, M readouts, fits` when what the view shows changes; `view-roi.scn` turns every toggle on at his preview size (1262x1000), with a 640x480 ROI, and at a 1280x720 screen's preview (760x650).
- The panel's tabs and the other windows are phase 207.1, after release 3.4.
