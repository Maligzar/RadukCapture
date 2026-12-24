# The view layout contract (phase 207.0c)

The owner, 2026-12-19: "be intent driven with the redesign. We have lots of
other features that overlap into the UI. Clip. Ghost. the Reticle. and
eventually the other tabs too." And earlier the same day: no telemetry
repeated, the view field for the image, and "make sure the changes to the
UI persist."

This is the rule every main-view feature follows, and the one the other
tabs and windows will follow next (phase 207.1, after release 3.4). The
code is `core/ViewLayout.h` (the regions, pure and bench tested by
`tests/view_layout.cpp`), `PreviewRenderer::DrawViewReadouts` (the tool
row and the info lines) and `PreviewRenderer::DrawSidePanels` (the dock).

## The regions

| Region | Where | Holds |
|---|---|---|
| **Status strip** | its own window across the top | Device and session state: LIVE/EMU, SOLAR SESSION, FLIGHTS, DROPS, the frame format, the mount, `EAF MOVING`, the clock, the profile |
| **Tool row** | the preview's top 36 | Left: the view buttons (COLOR, RETICLE, CLIP, GHOST). Right, right-aligned to the image area: the view-state chips |
| **Image area** | under the tool row, beside the dock | The image and only what is drawn in the image's own space |
| **Dock** | a band along the bottom, or a column at the right | The instruments and every measurement |
| **Notices** | the notification bar under the strip; a toast in the middle of the image | Messages that come and go |

The dock is a band (standard height 294) or a column (standard width 400),
whichever leaves the image larger. It stays through an ROI change, a slew,
a target's profile and a zoom; a band stays a band unless a column would
give the image a quarter more room. When the frame leaves spare room the
dock takes only that and the image is as large as plain FIT. Only `U`
(clear the view) or a preview too small for any dock gives the corners.
The view lays out in the part of the preview the screen shows.

## What goes where (every overlay and readout the main view can show)

| Item | Kind | Home |
|---|---|---|
| The image, NO SIGNAL | image | image area |
| Reticle (`R`) | image-space mark | image area; its on/off is the RETICLE button's lit state |
| Clip highlighting (`C`) | image-space mark | image area (the pixels flash); on/off is the CLIP button |
| `CLIP n%` | view state, a measurement of the view | tool row chip (red/amber flash) |
| Ghost frame (`O`) | image-space mark | image area; on/off is the GHOST button |
| COLOR / RAW | view state with a button | the COLOR button |
| Collimation ring and shadow | image-space mark | image area |
| ADC dispersion arrow | image-space mark | image area (only with an ADC fitted) |
| ADC box | instrument | the dock's lower-right corner; the telemetry gives way |
| Direction rose | image-space mark | the image area's top-left, under the tool row |
| ROI rubber band | image-space mark | image area; never starts in the dock |
| Pixel readout | hover tip at the cursor | at the cursor |
| ZOOM | view state | tool row chip |
| NIGHT VISION (`N`) | view state | tool row chip |
| Channel (`H`) | view state | tool row chip |
| RGB ALIGN (`V`) | view state | tool row chip |
| DISPLAY STRETCHED (`L`) | view state | tool row chip |
| Display FX (`B`) | view state | tool row chip |
| Histogram | instrument | dock, left column |
| Sharpness graph and focus verdict | instrument | dock, left column |
| FRAMES, FPS, WRITE MB/s | measurement | dock, left column (the strip drops its FPS while shown) |
| SEEING | measurement | dock, info lines |
| LIVE/STACK | measurement | dock, info lines |
| DETAIL | measurement | dock, info lines |
| Focus and temperature panel | instrument with history | dock, the rest of it (the strip drops EAF and CAM/FOC while shown) |
| Snapshot saved | notice | toast in the middle |
| Reset to full sensor popup | control | above the FRAMES line |

## The rule for a new feature

1. **Classify it.** Is it drawn in the image's own space (a mark that has to
   sit on the pixels it describes), a view state, a measurement, a device or
   session state, or a notice?
2. **Give it the home its kind has**, from the table above. A mark goes on
   the image; everything with text goes in the tool row, the dock, the strip
   or a notice. Nothing with text floats at an edge of the image.
3. **One home per reading.** If a button shows a state, no text repeats it.
   If the dock shows a reading, the strip leaves it out while it does, and
   carries it again whenever the dock does not.
4. **Give it a short form.** A chip has a full and a short form; a line in
   the dock flows to the next line. Measure, never guess, a width.
5. **Prove it.** Add it to `view-roi.scn` (turned on at the owner's preview
   size, 1262x1000, with a 640x480 ROI, and at a 1280x720 screen's preview,
   760x650, each set with `VIEW:SIZE`; `[VIEW] readouts ... fits` must hold)
   and, for a new region, to `tests/view_layout.cpp`.

The `[VIEW]` log lines are the evidence: `[VIEW] layout dock-bottom
1262x1000 inside` when the layout changes, and `[VIEW] readouts 6 chips, 3
readouts, fits` when what the view shows changes ("DOES NOT FIT" names a
chip or readout left out).

## The Telemetry deck (phase 212.0)

The spare screen's four telemetry windows are one, `gui/TelemetryDeck.h`,
built on this contract's data and rule: its focus and temperature panel is
the dock's panel (the same lanes, keys, readings and clock), every reading
has one home in it (the header carries only the clock and REC; FPS and
WRITE live in its capture panel), and its text is measured, never guessed.
It is a window of its own, so the main view's regions above are unchanged.

## Not yet under the contract

The panel's tabs (CAMERA, FOCUS, MOUNT, OUTPUT) and the other windows. The
owner, 2026-12-19: "Tabs after release". Phase 207.1 in the roadmap.
