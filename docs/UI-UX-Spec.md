# RadukCapture: UI/UX design specification

Written 2026-12-25 against `master` `69ff9ec`. Deliverable 4 of the four the
owner asked for on 2026-12-23:

> "UI/UX Design Specification: Actual screen layouts for Operator Studio,
> Planetary Imaging, NEO Observatory, Deep Sky, and Public Observatory."

and, the same evening:

> "design the Public Observatory experience now, not as an afterthought. It
> could be the feature that makes RadukCapture stand out from traditional
> astrophotography software."

It lays out the screens that [`PRD.md`](PRD.md) names (section 4 there),
fed by the seams in [`ARCHITECTURE-PLAN.md`](ARCHITECTURE-PLAN.md) and built
in the order [`BACKLOG.md`](BACKLOG.md) proposes. It is written last so it
matches all three: every screen element below cites the requirement it
serves (`OS-10`, `PO-3`), and every new screen names the backlog rank that
builds it.

## How this document relates to the others

| Document | Says | Does not say |
|---|---|---|
| **This specification** | Which screens and windows exist in each mode, what is on each, where it goes, how a person moves through a night, and how each layout is proven | What to build next (the roadmap), or the code structure (the plan) |
| [`PRD.md`](PRD.md) | What the product becomes, by requirement ID | Where anything goes on screen |
| [`ARCHITECTURE-PLAN.md`](ARCHITECTURE-PLAN.md) | The seams the screens read: the presented-image bus, the night-state snapshot, the command table, `ModeHost` | How the screens look |
| [`BACKLOG.md`](BACKLOG.md) | The order, dependencies and acceptance criteria | Layouts |
| [`View-Layout-Contract.md`](View-Layout-Contract.md) | The rule for the main view: regions, one home per reading, `[VIEW]` evidence | The other windows (this document extends the rule to them) |
| [`design/Instrument-Design-Language.md`](design/Instrument-Design-Language.md) | Colour roles, shape-and-text states, type, surfaces, motion, night | Layout |
| [`ROADMAP-Next.md`](ROADMAP-Next.md) | The only queue | |

**Nothing here is queued by being written.** A screen marked **New** becomes
work when the item that builds it has a row in
[Next, in order](ROADMAP-Next.md#next-in-order), the same rule the PRD and
the backlog follow.

**Claim labels.** Unlabelled statements about today's UI were checked
against `master` `69ff9ec` (the source in `src/gui/`, the Help and the wiki).
*(proposed)* marks a layout, size, key or wording the owner has not set.
*(inferred)* marks this document's reasoning. *(recalled)* marks outside
knowledge not checked here.

**How to read the layouts.** Each layout is a box drawing at the proportions
of the screen it targets, with region sizes in physical pixels where they
are fixed. A size in a box is the region's fixed size; a region without one
takes what is left. Names in `CAPS` are labels as the screen shows them.
`◆ ■ ▲ ●` are the design language's state shapes (signal, live, warning,
fault or recording), so every state in a layout reads in night vision.

---

## 1. The short version

**One shell, three modes, one audience layer.** The operator works in
**Operator Studio**: today's main window (status strip, rail, preview with
its tool row, image area and dock, and the panel's tabs) plus the windows
already placed across five screens. A **discipline** (Planetary, NEO, Deep
Sky) changes which tabs, dock instruments and windows the studio shows,
never the devices, the target, the records or where a window sits (OS-1,
PRD OD-2). **Public Observatory** is a layer that can be on in any mode. It
adds one band to the studio, the **presenter strip**, and two surfaces
outside it: the **audience wall** on chosen screens and **guest viewers**
on phones.

What this document adds to the studio is small on purpose, because the
studio works and the owner has spent two months making it work:

1. A **mode chip** at the left of the status strip, and a **night bar**
   above the panel's tabs that shows where the night is (OS-1, OS-5).
2. The panel's tabs and the other windows brought under the view layout
   contract, tab by tab (OS-4, phase 207.1).
3. Per mode, a tab set and a dock set. Planetary is today's studio with
   its tabs regrouped. NEO grows out of the GoTo panel's PASSES tab. Deep
   Sky is new, Tier A only, with every Tier B control shown, disabled and
   labelled with the hardware it needs (D10).
4. The Public Observatory, designed as a first-class experience: eleven wall
   states, each with a fixed caption and a provenance label; a presenter
   strip with a live thumbnail of what the wall shows; a guest page built
   for a phone held in the dark; a tour that moves through the night stop
   by stop with the operator confirming every slew.

The rules that make the Public Observatory work are the PRD's (PX1 to PX7).
This document turns them into screens and into checks that a scenario can
run.

---

## 2. The rules every screen follows

These exist already and stay. A layout below that breaks one is wrong.

| # | Rule | Source |
|---|---|---|
| R-1 | **A precision instrument, not a sci-fi screen.** Matte surfaces, engraved hairlines, small radii, one signal colour, no decoration that carries no information | Design language (132) |
| R-2 | **State is shape and text first, colour second.** Every state carries a shape and a word, so night vision (red only) loses nothing | Design language; OS-11 |
| R-3 | **One home per reading.** A reading is shown once on a screen; a region that shows it removes it from the others while it does | View layout contract |
| R-4 | **Nothing with text floats on the image.** Image space holds marks that sit on the pixels they describe; text goes in the tool row, dock, strip or a notice | View layout contract |
| R-5 | **Measured, never guessed.** Every text that can be cut has a short form, and a `[VIEW]` line says whether everything fitted | View layout contract; NF-5 |
| R-6 | **Type from the ramp.** 11, 13, 16, 20 and 28; 47 for audience surfaces only; labels in Barlow Condensed upper case, readouts in Space Mono with tabular figures | Design language |
| R-7 | **No motion that is not asked for.** Nothing animates while idle; reduced motion removes all of it | Design language |
| R-8 | **The app first, Browser second.** Every control and reading lives in the app; Browser (today's Dash) mirrors | D5; `tools/app_first_check.py` |
| R-9 | **The capture costs nothing.** No surface takes a frame from the ring or runs on the capture thread | D4; CE-1 |

Six rules are new with this document, because they only matter once there
are modes and an audience:

| # | Rule | Why |
|---|---|---|
| R-10 | **Safety controls never move.** STOP (and `Esc`, `Space`), READY, RECORD and the mode chip stay in the same place in every mode, and the Public Observatory adds nothing above or over them | A fork mount near people; muscle memory at 2 am *(inferred)* |
| R-11 | **A mode hides tools, never state.** A reading or a running job from another mode is never hidden: if it is running, the strip says so in any mode | OS-1; a recording you cannot see is a recording you cannot stop |
| R-12 | **Gated is shown, not hidden.** A control that needs hardware the rig lacks is drawn disabled with `Needs: <hardware>` in place of its value, and Help explains the gate | D10; PRD section 5 |
| R-13 | **Every audience image carries its provenance**: `LIVE`, `LIVE STACK (n)`, `CAPTURED hh:mm` or `REFERENCE`, and `SIMULATED` in the emulator build | PX1, PO-3; the emulator case is UD-6 |
| R-14 | **No error text on an audience surface.** A fault reaches the wall and the guests only as one of the fixed captions in [section 8.4](#84-the-caption-table) | PX4, PO-14 |
| R-15 | **Nothing an audience surface shows can command anything.** The wall has nothing to click; a guest page has no control that reaches the telescope | PX3, PO-7 |

---

## 3. The screens and where they go

### 3.1 The inventory

Every top-level window today, the role it plays in Operator Studio, and the
modes that show it. "Exists" means it is in `src/gui/` on `master`.

| Window | File | Role | Planetary | NEO | Deep Sky | State |
|---|---|---|---|---|---|---|
| Main window: status strip, rail, preview (tool row, image, dock), panel and its tabs | `gui/Window.cpp`, `StatusBar.h`, `ToolbarStrip.h`, `PreviewRenderer.cpp`, `ControlPanel.cpp` | The studio's centre | Yes | Yes | Yes | Exists |
| Sky map, and a second sky map (`Shift+M`) | `SkyMapWindow.h` | Where things are | Yes | Yes, with passes and NEOs | Yes, with the sensor's field | Exists |
| GoTo and the night plan (tabs GOTO, TONIGHT, PASSES, TRANSITS) | `GoToPanel.h` | What to point at, and when | Yes | Yes, PASSES becomes the NEO list (6.2) | Yes, GOTO and TONIGHT | Exists |
| Telemetry deck | `TelemetryDeck.h` | The night's measurements on a spare screen | Yes | Yes (tracking lanes) | Yes (sub lanes) | Exists |
| Moon map | `MoonMapWindow.h` | Lunar explorer and atlas | Yes | No | No | Exists |
| Object panel | `ObjectPanel.h` | What the target is | Yes | Yes | Yes | Exists; folds into the wall in Public Observatory (8.3) |
| Share view (`Shift+V`) | `ShareView.h` | The image for other people | Yes | Yes | Yes | Exists; becomes the audience wall (8.3) |
| Motion monitor | `MotionMonitor.h` | Tracking and mount motion | Yes | Yes | Yes | Exists |
| Help, AI chat, Tools, Databases, Settings, Report, Player | `HelpWindow.h`, `AIChatPanel.h`, `ToolsWindow.h`, `DatabasesWindow.h`, `SettingsWindow.h`, `ReportDialog.h`, `PlayerWindow.h` | Reference and housekeeping | Yes | Yes | Yes | Exists |
| Presenter strip | New | Public Observatory controls inside the studio | When PO is on | When PO is on | When PO is on | New (OS-10) |
| Audience wall (one or more) | New, from `ShareView.h` and `ObjectPanel.h` | The public image | When PO is on | When PO is on | When PO is on | New (PO-1) |
| Guest viewer | New, served page | Visitors' phones | When PO is on | When PO is on | When PO is on | New (PO-7) |
| Sequence window | New | Deep Sky's light sequences and the rotation budget | No | No | Yes | New (DS-1, DS-6) |
| Calibration library | New, from RUN DARKS | Darks and flats by exposure, gain and temperature | Darks only | No | Yes | New (DS-5) |
| Browser (Dash today) | served page | The operator's phone mirror and test surface | Yes | Yes | Yes | Exists; renamed (B5) |

### 3.2 Default placement on five screens

Phase 42's rules hold: placement by role, remembered per monitor set, every
restore clamped, `GatherToPrimary` as the rescue, and the live preview on an
output of the RTX 2060. The table is what a fresh layout should guess; the
owner's own placement always wins once made.

| Screen | Solo night | Public night (Public Observatory on) |
|---|---|---|
| 1 (2060, primary) | Main window | Main window, with the presenter strip |
| 2 (2060) | Telemetry deck | **Audience wall** (the brightest, largest screen the owner turns toward people) |
| 3 | Sky map and GoTo | Sky map and GoTo (the operator's) |
| 4 | Motion monitor, object panel | **Second audience wall**, or the second sky map turned toward people |
| 5 | Help, AI chat | Telemetry deck, Help |

*(proposed)* Screen 2 is on the 2060 in the phase 42 split, which matters
for the wall: it redraws at its own capped rate, but on the same adapter as
the preview it needs no cross-adapter copy. A wall on a P1000 output is
allowed and warned, the way phase 42 warns for the preview (UD-8).

### 3.3 Fewer screens

| Screens | What changes |
|---|---|
| 2 | Screen 1 as above; screen 2 holds the telemetry deck on a solo night and the wall on a public night. The sky map opens over screen 1 on demand |
| 1 | The studio alone. Public Observatory can still run with guest viewers only (phones), and the presenter strip shows a larger thumbnail because there is no wall to look at. Opening a wall on the operator's only screen is refused with a reason |

---

## 4. Operator Studio: the shell

### 4.1 Screen 1, the main window

At the owner's 1920 x 1080 primary, with the panel at its 560 width and the
dock as a band. Everything except the mode chip, the night bar and the
presenter strip exists today.

```
┌──────────────────────────────────────────────────────────────────────────────────────────────────┐
│◆ PLANETARY ▾│■ LIVE  640x480 RAW8 │ MOUNT ■ TRACKING │ EAF 16810 │ DROPS 0 │ 21:47:03 │ JUPITER-F │   │ status strip 32
├────┬────────────────────────────────────────────────────────────────────┬─────────────────────────┤
│    │ COLOR  RETICLE  CLIP  GHOST                  ZOOM 100%  ▲ CLIP 0.4% │ PREP✓ RIG✓ ALIGN✓ ◆ACQ  │ night bar 28
│ M  ├────────────────────────────────────────────────────────────────────┤ CAPTURE  REVIEW  WRAP   │
│ A  │                                                                    ├─────────────────────────┤
│ P  │                                                                    │ CAMERA FOCUS MOUNT OUT  │ tabs 28
│    │                                                                    │ DEW                     │
│ G  │                         image area                                 ├─────────────────────────┤
│ O  │                                                                    │                         │
│ T  │                 (only marks drawn in image space)                  │   the active tab,       │
│ O  │                                                                    │   under the contract    │
│ …  │                                                                    │   (4.4)                 │
│    │                                                                    │                         │
│rail├────────────────────────────────────────────────────────────────────┤                         │
│ 64 │ HISTOGRAM │ SHARPNESS + VERDICT │ FRAMES FPS WRITE │ focus and temp │                         │
│    │           │                     │ SEEING  LIVE/STACK  DETAIL      │                         │ dock band 294
│EXIT│           │                     │                                  │  ● RECORD (fixed foot)  │
└────┴────────────────────────────────────────────────────────────────────┴─────────────────────────┘
         preview: tool row 36, image area, dock band 294 or column 400            panel 560
```

| Region | Holds | Requirement | State |
|---|---|---|---|
| Mode chip | The discipline, as `◆ PLANETARY`, `◆ NEO` or `◆ DEEP SKY`; click or `Ctrl+K` "mode" to switch (4.2) | OS-1 | New |
| Status strip | As the contract lists it: LIVE or EMU, SOLAR SESSION, FLIGHTS, DROPS, format, mount, `EAF MOVING`, the clock, the profile. Adds `◆ PUBLIC` while the Public Observatory is on, and `● REC` from any mode | OS-3, R-11 | Exists; two chips New |
| Rail | MAP, GOTO, MOON, RUNS, STACK, STATS, BROWSER (today DASH), AI, HW, TOOLS, DB, REPORT, PREFS, HELP, EXIT. A mode hides the buttons it has no use for (4.3); EXIT stays at the foot | OS-1 | Exists; per-mode set New |
| Night bar | The night's stages, each with a shape: done `✓`, current `◆`, blocked `▲` with its reason as a tooltip and in Help. A click opens what the stage needs (4.5) | OS-5 | New |
| Panel tabs | The mode's tabs (4.3), each laid out under the contract (4.4) | OS-4 | Exists; regrouped |
| Fixed foot of the panel | `● RECORD` and the REC checklist's summary (`E`), in the same place on every tab and in every mode | OS-7, R-10 | Partial (RECORD lives on its tab today) |
| Preview | Unchanged: the view layout contract | OS-3 | Exists |
| Notices | Unchanged: the notification bar under the strip, the toast in the image's middle | OS-3 | Exists |

**Why the night bar goes above the tabs and not in the status strip**
*(inferred)*. The strip is full at 1280 wide already, and it carries state
that is true now (device, session). The night bar is a guide to what comes
next, and what comes next is almost always done in the panel, so it sits on
the panel it points into. It is UD-2.

**Why RECORD moves to the panel's foot** *(proposed)*. It is the control the
night exists for, and today it lives on one tab. A fixed foot keeps it in
one place in every mode (R-10) and gives the REC checklist (220.0) a home
beside it: `● RECORD` with, under it, `READY TO RECORD` or the first line
the checklist would stop on (`▲ FOCUS NOT CHECKED`). The checklist never
blocks RECORD (220.0's rule) and this does not change that.

### 4.2 Switching discipline

```
┌───────────────────────────┐
│ ◆ PLANETARY        active │
│   NEO                     │
│   DEEP SKY                │
│ ───────────────────────── │
│ Switching keeps the       │
│ camera, mount, target,    │
│ records and windows.      │
└───────────────────────────┘
```

- **Refused while a recording, a RUNS sequence, a night plan or a deep-sky
  sequence is active**, with the reason in place of the menu
  (`● RECORDING: stop it to switch`), the way READY refuses today
  (architecture plan 4.3).
- **What a switch changes**: the panel's tab set, the dock's instruments,
  the rail's buttons, the windows the mode opens or closes, the profile
  family's defaults (a planetary profile is not offered in Deep Sky).
- **What it never changes**: devices connected, the target, the open
  record, the mount's state, where any window sits, Public Observatory on
  or off.
- **A suggestion, never an automatic switch.** Choosing a satellite in GoTo
  while in Planetary puts a one-line notice under the strip
  (`ISS selected: NEO tools are in NEO mode  [SWITCH]`). The mode changes
  only on the operator's press *(proposed)*.
- The mode chip carries the shape `◆` and the word in every state, so the
  mode reads in night vision (R-2).

The mode is in the night-state snapshot from stage 2 (architecture plan
AD-5), so the wall and guests can say "tracking a satellite" before
`ModeHost` lands at 4.0.

### 4.3 What each mode shows

| | Planetary | NEO | Deep Sky |
|---|---|---|---|
| **Panel tabs** | CAMERA, FOCUS, MOUNT, OUTPUT, DEW (today's five) | TRACK, CAMERA, MOUNT, OUTPUT | FRAME, FOCUS, SEQUENCE, CALIBRATE, DEW |
| **Dock instruments** | Histogram, sharpness and verdict, frames and write, seeing, live/stack, detail, focus and temperature (today's) | Histogram, lock quality (offset from the crop centre), tracking rate error, frames and write, time to closest approach | Histogram (log), HFD and star count, sub counter and integration so far, rotation budget, sensor temperature |
| **Rail buttons hidden** | None | MOON, STACK | MOON |
| **Windows the mode opens** | Telemetry deck | GoTo on PASSES, sky map with passes | Sequence window, sky map with the sensor's field |
| **Default profile family** | Planetary | Fast target | Deep sky (16-bit, FITS) |
| **Tool row view buttons** | COLOR, RETICLE, CLIP, GHOST | COLOR, RETICLE, CLIP, GHOST | COLOR, RETICLE, CLIP, GHOST, STARS (marks detected stars, *proposed*) |

The tab names for NEO and Deep Sky are *(proposed)* and are UD-4. They reuse
today's sections where the job is the same: NEO's CAMERA, MOUNT and OUTPUT
are today's tabs; Deep Sky's FOCUS and DEW are today's.

### 4.4 The panel's tabs under the contract (phase 207.1)

The contract today covers the main view only; the owner put the tabs after
release 3.4 ("Tabs after release"). This section is the layout 207.1 builds
to. Each tab gets the same four regions, top to bottom:

```
┌─────────────────────────────┐
│ TAB HEADER        state ◆   │ 28  what the tab controls, and its one state
├─────────────────────────────┤
│ PRIMARY                     │     the controls used every night, in the
│  [ AUTO FOCUS ]  [ STOP ]   │     order a night uses them
│  readouts that belong here  │
├─────────────────────────────┤
│ SETTINGS              ▸     │     set once a night or less; folded
├─────────────────────────────┤
│ ADVANCED              ▸     │     set once a rig; folded
├─────────────────────────────┤
│ ● RECORD    READY TO RECORD │ 64  the fixed foot (4.1), every tab
└─────────────────────────────┘
```

| Rule | What it means for a tab |
|---|---|
| One home per reading (R-3) | A reading the dock shows is not repeated on a tab. Where a tab repeats one today (207.1 lists them when it starts), the dock keeps it and the tab keeps only the controls |
| One state per tab header | `CAMERA ■ CONNECTED`, `FOCUS ◆ AF RUNNING`, `MOUNT ▲ NOT ALIGNED`, `DEW ■ 2 OF 2 ON`. The header is the tab's summary when the tab is not the one open: a tab's label carries the shape of its header's state *(proposed)* |
| Primary first | A control the night uses goes above the fold, in the night's order. A control used once a rig goes in ADVANCED |
| Folds remember | SETTINGS and ADVANCED keep their folded state per tab per mode, kept across restarts (the owner: "make sure the changes to the UI persist") |
| Measured | Every label and button has a short form, and a scenario opens each tab at the narrowest panel and checks `[VIEW] tab <name> fits` *(proposed log line)* |

What moves where, for Planetary's five tabs (the others follow in their
mode's section):

| Tab | Primary | Settings | Advanced |
|---|---|---|---|
| CAMERA | Exposure, gain, AE, FULL / 1920 / 1280 / 640 / 480, 8b / 16b, FRAME | Offset, USB, high-speed, the profile | The USB picture (197.0), flip, cooler where present |
| FOCUS | AUTO FOCUS, STOP, step jog, the verdict, the last run's error bar (PL-3) | Step sizes, backlash, the AF profile | Calibration, temperature coefficient, the Bluetooth link (222.0) |
| MOUNT | GO TO, CENTROID, LOCK, ROI, FOLLOW, DEROT, jog, READY | Tracking rate, rates for jog | SETUP, CABLES OK, MOUNT CTRL, POINT SOLVE → SYNC |
| OUTPUT | Format (SER, FITS, AVI), limit by frames or time, RUNS, the target's name, notes | Output folder, TIFF mode, quality gate | Naming for WinJUPOS, submission sheets |
| DEW | Each heater, on and at what power, the dew margin | The controller's port | The 12 V output |

### 4.5 The night bar

Seven stages, from PRD OS-5. Each stage is done when the app has evidence
for it, never because the operator clicked past it (D6).

| Stage | Done when | A click opens | Source |
|---|---|---|---|
| PREP | Tonight's weather and seeing fetched or cached, and a plan exists | GoTo on TONIGHT | 163, 165, 138 |
| RIG | The readiness check passed (devices, disk, thermal) | READY | P1.1, 189 |
| ALIGN | The mount reports aligned (199.3's watchdog) | MOUNT tab | 199.3 |
| ACQ | A target is locked on the crop | MOUNT tab | 51, 208 |
| CAPTURE | At least one recording of the target tonight | The fixed foot | — |
| REVIEW | The night's session record and statistics exist | STATS | 124, 143 |
| WRAP | The end-of-night bundle is written (156.3) | REPORT, STATS | 156 |

The bar is a guide, not a gate: every stage can be skipped, and nothing on
it moves hardware. A stage that cannot be done reads `▲` with its reason
(`▲ ALIGN: mount not connected`). In NEO mode ACQ reads "next pass in
04:12" when nothing is up; in Deep Sky CAPTURE counts subs, not recordings.

### 4.6 Global controls and keys

| Control | Where | Keys | State |
|---|---|---|---|
| Emergency stop | The STOP buttons on MOUNT and in the palette; `Esc` and `Space` from anywhere, fullscreen included | `Esc`, `Space` | Exists |
| READY | MOUNT tab, and the RIG stage of the night bar | — | Exists (P1.1) |
| RECORD | The panel's fixed foot | as today | Exists; the place is New |
| Command palette | Anywhere | `Ctrl+K` | Exists (132) |
| Mode switch | The mode chip; the palette | — *(no key proposed, so a stray key cannot switch modes)* | New |
| Public Observatory on or off | Rail (a new button, `PUBLIC`) and the palette | — | New |
| Night vision | Tool row chip | `N` | Exists |
| Gather every window to the primary | — | as today (phase 42) | Exists |

The arrow keys jog the mount. That is why no new window in this document
takes focus when it opens (the share view's `SW_SHOWNA` rule), and why the
presenter strip's buttons are clicked, not typed into *(inferred from
`ShareView.h`)*.

### 4.7 The other studio windows under the contract

207.1 also brings the other windows under the contract. The same five
kinds apply (mark, view state, measurement, device or session state,
notice), with one rule added per window:

| Window | Its regions | The added rule |
|---|---|---|
| Sky map | Map area (marks only), a header strip (time, the map's state), a card at the side for the selected object | A label on the map is a mark; a paragraph is the card's |
| GoTo | Tab header, list, the selected row's detail, an action bar (GO TO, ADD TO PLAN) | The action bar never moves between tabs |
| Telemetry deck | As built (212.0): one home per reading | — |
| Moon map | Map, header, feature card | As the sky map |
| Help, AI chat, Tools, Databases, Settings | Header, body | Reference windows; no reading is shown here that the studio does not show first |

---

## 5. Planetary Imaging

The pillar the product is judged on first (D1). Its screens are today's
studio, so this section is mostly about flow: how a night moves through the
screens, and the few screens the PRD adds.

### 5.1 A planetary night, screen by screen

| Step | Screen and region | What the operator sees and does | Requirement |
|---|---|---|---|
| 1. Prepare | GoTo, TONIGHT tab, on screen 3 | Tonight's targets in order by altitude and events; seeing forecast; the derotation window per planet | PL-4, PL-5, 163 |
| 2. Check the rig | READY (modal) | Devices, disk, thermal readiness, collimation coach on request | OS-6, PL-14 |
| 3. Align | MOUNT tab | Quick Align, then the watchdog reads ALIGNED | 199.3 |
| 4. Acquire | Sky map or GoTo → GO TO, then MOUNT: CENTROID, LOCK, ROI, FOLLOW | The planet found, locked, kept on the crop | PL-2 |
| 5. Profile | The object panel (screen 4), and the target profile on selection | Size, altitude, central meridian, Red Spot, moons and shadow events | PL-6, 221.0 |
| 6. Focus | FOCUS tab; the dock's sharpness graph and verdict | AUTO FOCUS, then the verdict with its error bar | PL-3 |
| 7. Expose | CAMERA tab; the histogram in the dock | AE, or exposure and gain by hand; the derotation-aware length | PL-4 |
| 8. Wait for seeing | The dock's SEEING line and the deck's seeing plot | Capture that waits through bad seeing (RUNS) | PL-5 |
| 9. Record | The panel's fixed foot | `● RECORD`, with the REC checklist's first open line above it | OS-7 |
| 10. Review | STACK (AutoStakkert, then 183.0's live stack), STATS | Quick look at the result; the record written | PL-8, FD-4 |
| 11. Wrap | REPORT, the end-of-night bundle | The night's record handed off | 156 |

### 5.2 The target profile (PL-6, 221.0)

The object panel already carries the narrative and the facts (92, 214). On
selection in Planetary mode it adds a profile block. Layout on its own
window at 1920 x 1080 *(proposed)*:

```
┌──────────────────────────────────────────────────────────────────────┐
│ ◆ JUPITER                                         21:47  ALT 52°      │ header
├──────────────────────────────┬───────────────────────────────────────┤
│                              │ SIZE 46.1"     MAG -2.7    CM(II) 214° │ facts row
│   scale diagram              ├───────────────────────────────────────┤
│   (the disc against the      │ RED SPOT  transits 22:31 (in 44 min)  │
│    sensor's crop)            │ MOONS     Io ● Europa ● Ganymede ● …  │ events
│                              │ SHADOW    Io's shadow 23:05 to 01:12   │
├──────────────────────────────┴───────────────────────────────────────┤
│ What it is (two lines of the narrative, rotating facts below)        │ narrative
└──────────────────────────────────────────────────────────────────────┘
```

The figures above illustrate the layout, not tonight's sky.

### 5.3 Screens the PRD adds to Planetary

| Screen | Where | Layout | Requirement, backlog |
|---|---|---|---|
| REC checklist | The panel's fixed foot, opened full with `E` | A list of the checks 220.0 makes (ROI, focus, histogram, clipping, derotation), each `✓` or `▲` with its reason and a link to the tab that fixes it | OS-7; backlog 0.1 |
| Raw, live stack and final side by side | The preview, as a view state (tool row chip `COMPARE`) | Three equal panes in the image area, each labelled by provenance in the tool row, not on the image; the dock unchanged | PL-9; backlog 2.17 |
| Lunar explorer | Moon map | As built (162, 216), with tonight's suggestion in its card | PL-10 |
| Stacking | STACK (AutoStakkert) until Gate G1; then a STACK window with the live stack, the frame count and the quality curve | — | PL-8; backlog 1.4 |

---

## 6. NEO Observatory

Everything that moves against the stars fast enough to need its own
prediction (PRD OD-3): near-Earth asteroids and comets from JPL, satellites
and rocket bodies from CelesTrak, aircraft awareness. Most of it is built
(116 to 118, 121, 122, 127, 128, 130, 131, 204); what the PRD adds is
**tonight's list with an honest "observable with this rig" column**, and a
place for detection and astrometry later.

### 6.1 Screen layout in NEO mode

Screen 1 is the studio with NEO's tabs and dock (4.3). Screen 3 carries the
list and the map together:

```
┌───────────────────────────────────────────────────────────────────────────────────────────┐
│ GOTO   TONIGHT   ◆ PASSES   TRANSITS                       ■ ELEMENTS 2 h old   21:47     │ tab header
├───────────────────────────────────────────────────────────────────────────────────────────┤
│ WHEN    OBJECT          KIND       PEAK ALT  RATE "/s  MAG   ◆ THIS RIG          DIFFICULTY │ list header
│ 21:58   ISS (ZARYA)     satellite  67°       1 830     -3.4  ■ YES               ■■□       │
│ 22:14   STARLINK-…      satellite  41°       1 120      4.1  ■ YES               ■□□       │
│ 22:40   (an NEA)        NEA        38°       0.9       15.8  ▲ NO: too faint     —         │
│ 23:05   CZ-5B R/B       rocket     22°       650        5.0  ▲ NO: too low       —         │
│ 01:30   (a comet)       comet      55°       0.02       9.2  ■ YES               ■□□       │
├───────────────────────────────────────────────────────────────────────────────────────────┤
│ selected: ISS (ZARYA)   rise 21:55 NW   peak 21:58 67°   set 22:01 SE   closest 410 km     │ detail
│ predicted field motion: crosses the 12.99' field in 0.4 s at peak                         │
├───────────────────────────────────────────────────────────────────────────────────────────┤
│ [ GO TO START ]   [ ADD TO PLAN ]   [ SHOW ON MAP ]                                         │ action bar
└───────────────────────────────────────────────────────────────────────────────────────────┘
```

The rows are illustrations of the columns, not a real night.

| Column | Meaning | Requirement |
|---|---|---|
| THIS RIG | `■ YES`, or `▲ NO:` with the first reason that fails, from a fixed list: too faint (AP), too fast for the mount (AZ), too low, in daylight, in the keep-out sector, behind the Sun guard | NE-2 |
| RATE | Apparent motion at peak, against what the mount's high rate can follow | NE-1, NE-3 |
| DIFFICULTY | Three squares, filled by how hard the follow is *(proposed: from rate and magnitude)* | NE-1 |
| ELEMENTS age | In the tab header: how old the element sets are, and `▲ STALE` past a set age | NE-10, FD-6 |

A row that reads `▲ NO` stays in the list, dimmed, with its reason (R-12):
knowing that an asteroid passed and was too faint is part of the night.

### 6.2 Acquire and follow

| Step | Screen | What happens | Requirement |
|---|---|---|---|
| 1. Choose | The list | Select a `■ YES` row | NE-1, NE-2 |
| 2. Go to the start | Action bar → GO TO START | The mount slews to the predicted entry point and waits; the night bar's ACQ reads the countdown | NE-3 |
| 3. Follow | NEO's TRACK tab | High-rate tracking on the ephemeris, then image lock once the target is in the crop | NE-3, 122 |
| 4. Record | The fixed foot | Recording starts at the window's start if armed | PL-1 |
| 5. Flagged | The status strip's FLIGHTS chip; the record | A plane in frame is named on the record | NE-5 |

NEO's TRACK tab, under the contract:

| Region | Holds |
|---|---|
| Header | `TRACK ◆ FOLLOWING ISS` or `TRACK ■ WAITING (04:12)` |
| Primary | The pass's timeline (rise, peak, set, now marker), ARM, FOLLOW, IMAGE LOCK, STOP |
| Settings | Lead time, the lock's search radius, record on arrival |
| Advanced | Rate limits, the hand-off between ephemeris and image lock |

The dock in NEO mode shows lock quality and the tracking rate error, because
on a fast pass those are what the operator watches (4.3).

### 6.3 Later NEO screens

| Screen | Layout | Requirement, backlog | Gate |
|---|---|---|---|
| Moving-object detection | A view state in the preview: candidate tracks drawn as marks on the image, their list in the dock | NE-6; backlog phase 5 | SF |
| Astrometry | A window: the frame with WCS, centroids with residuals, a table of positions with mid-exposure UTC | NE-7; backlog phase 5 | SF, AZ |
| MPC export | A button on the astrometry window, disabled with `Needs: observatory code` until one exists | NE-8; OD-6 | inherits NE-7 |
| Orbit view | A window with a time slider; also a wall state (8.3, W-5) | NE-9; backlog phase 5 | — |

---

## 7. Deep Sky

Placed after release 4.0 by the owner, written in two tiers (PRD section
10). This mode's screens are designed for **Tier A on the reference rig**:
short subs on the alt-az 8SE with the uncooled ASI678MC. Every Tier B
control is drawn, disabled, with the hardware that lifts it (R-12), so the
mode is honest about what the rig can do and already shaped for what it
could do.

### 7.1 What the reference rig sets

| Limit | What the screens do about it |
|---|---|
| **AZ**: field rotation caps sub length | The rotation budget is on screen before and during every sequence (7.3). A sub longer than the budget is refused, with the budget's number |
| **UC**: no set-point cooling | Darks are matched by the night's sensor temperature, shown beside every dark in the library (7.5); the cooler row reads `Needs: cooled camera` |
| **SF**: 0.203"/px, a 12.99' x 7.31' field | The framing assistant draws the field on the sky map at its true size; targets larger than the field show a mosaic count (DS-3) |
| **AP**: 203 mm | Tonight's deep-sky list marks targets too faint for short subs, as NEO's list does (6.1) |
| **EAF**: no position across a power loss | Focus on stars starts from a fresh HFD sweep each night |

### 7.2 Screen 1 in Deep Sky mode

```
┌──────────────────────────────────────────────────────────────────────────────────────────────────┐
│◆ DEEP SKY ▾│■ LIVE 3840x2160 RAW16 │ MOUNT ■ TRACKING │ EAF 16810 │ CAM 18°C │ 22:30:10 │ DSO-M57  │ status strip
├────┬────────────────────────────────────────────────────────────────────┬─────────────────────────┤
│    │ COLOR RETICLE CLIP GHOST STARS                 DISPLAY STRETCHED   │ PREP✓ RIG✓ ALIGN✓ ACQ✓  │
│    ├────────────────────────────────────────────────────────────────────┤ ◆CAPTURE REVIEW WRAP    │
│    │                                                                    ├─────────────────────────┤
│    │                      image area                                    │ FRAME FOCUS ◆SEQUENCE   │
│rail│             (detected stars marked with STARS on)                  │ CALIBRATE DEW           │
│    │                                                                    ├─────────────────────────┤
│    │                                                                    │ SEQUENCE ◆ RUNNING 41/120│
│    │                                                                    │ M57  20 s  gain 252     │
│    ├────────────────────────────────────────────────────────────────────┤ ROTATION ■ 24 s allowed │
│    │ HISTOGRAM (log) │ HFD 2.4 px  STARS 38 │ SUBS 41  INTEG 13m40s │   │ [ PAUSE ]  [ STOP ]     │
│    │                 │ HFD over the sequence │ ROTATION budget lane  │   │ ● RECORD  (disabled in  │
│    │                 │                       │ CAM temp lane          │   │   a sequence: SEQUENCE) │
└────┴────────────────────────────────────────────────────────────────────┴─────────────────────────┘
```

In a sequence the fixed foot's RECORD reads `SEQUENCE RUNNING` and is
disabled, because the sequence owns the recording; STOP on the SEQUENCE tab
ends it (R-10 still holds: RECORD has not moved).

### 7.3 The rotation budget (DS-6)

For the target and the time, the longest sub the alt-az mount allows before
field rotation smears the corners past a set tolerance. It is a new
reading, so it gets one home in each place it is needed:

| Where | Form |
|---|---|
| FRAME tab, before a sequence | A plot of the budget across the night for the target (seconds against time), with now marked and the planned sub length as a line. Where the line crosses above the budget, the plot shades that span and says when |
| SEQUENCE tab header, during a sequence | `ROTATION ■ 24 s allowed` or `▲ 18 s allowed: sub is 20 s` |
| Dock lane, during a sequence | The budget as a lane on the clock axis, beside the sub length |

*(proposed)* The tolerance is set in Settings in pixels at the corner, and
the formula and its inputs are in Help, so the number can be checked by
hand.

### 7.4 The sequence window (DS-1)

Opened from the SEQUENCE tab; placed on screen 3 by default.

```
┌──────────────────────────────────────────────────────────────────────────┐
│ SEQUENCE: M57                                     ◆ RUNNING 41 / 120      │
├──────────────────────────────────────────────────────────────────────────┤
│ LIGHTS   20 s   gain 252   offset 30   bin 1   FITS 16-bit   120 subs     │
│ DITHER   Needs: guide camera                                              │ gated row
│ FILTER   Needs: mono camera and filter wheel                              │ gated row
│ COOLER   Needs: cooled camera                                             │ gated row
├──────────────────────────────────────────────────────────────────────────┤
│ subs: ■■■■■■■■■■■■■■■■■■■■■■■■■■■■■■■■■■■■■■■■■□□□□□□□□…                │ one square per sub
│       ▲ = rejected (HFD, star count or trailing), click for why          │
├──────────────────────────────────────────────────────────────────────────┤
│ INTEGRATION  13m40s kept of 14m00s   NEXT SUB 00:12   ENDS ~23:10        │
│ [ PAUSE ]   [ STOP ]   [ OPEN FOLDER ]   [ SEND TO SIRIL ]               │
└──────────────────────────────────────────────────────────────────────────┘
```

| Element | Requirement | Gate |
|---|---|---|
| Lights row | DS-1 | AZ (sub length) |
| Sub squares with rejections | DS-1, DS-4 | SF |
| SEND TO SIRIL (or PixInsight) | DS-8 | — |
| Dither, filter and cooler rows | DS-11, DS-13, DS-10 | Needs: guide camera; Needs: mono camera and filter wheel; Needs: cooled camera |

### 7.5 The other Deep Sky tabs

| Tab | Primary | Settings | Advanced | Requirement |
|---|---|---|---|---|
| FRAME | Target, PLATE SOLVE, CENTRE, the rotation budget plot, mosaic panels | Tolerance for centring | Solver paths | DS-2, DS-3, DS-6 |
| FOCUS | HFD sweep, the HFD and FWHM readout, single-star now; multi-star when the catalog is on the rig | Sweep width and steps | — | DS-4 |
| SEQUENCE | The sequence's state and its two controls, the rotation line, OPEN SEQUENCE | Defaults for new sequences | — | DS-1 |
| CALIBRATE | RUN DARKS, RUN FLATS, the library's match for tonight (exposure, gain, temperature) | Counts per set | Where the library lives | DS-5 |
| DEW | Today's | Today's | Today's | — |

The **calibration library** opens from CALIBRATE: a table of sets with
exposure, gain, temperature, count and date, and a `◆ MATCHES TONIGHT` mark
on the sets that fit the current sequence within a set temperature *(UC)*.

**Multi-night projects** (DS-7) are a card in the sequence window's header
once they exist: accumulated integration, nights, and the field angle each
night as a small polar mark.

### 7.6 Tier B, gated

| Screen element | Shown today as | Lifted by |
|---|---|---|
| Long single exposures above the rotation budget | Refused with the budget | Needs: equatorial mount (field rotation), and for the full benefit a cooled camera |
| Cooler set point | `Needs: cooled camera` | DS-10 |
| Guiding and dithering | `Needs: guide camera` | DS-11 |
| Meridian flip, polar alignment | `Needs: equatorial mount`, on the MOUNT tab's ADVANCED fold | DS-12 |
| Filter wheel sequences | `Needs: mono camera and filter wheel` | DS-13 |
| Native deep-sky processing | No button; Help names it as later | DS-9 |

The gates are read from device capabilities once stage 4 adds them
(architecture plan 5.7), so a new camera lifts a row without a change to
this mode. No hardware is added for this (OD-7).

---

## 8. The Public Observatory

This is the section the owner asked to be designed now. It turns PRD
section 11 into screens: the **audience wall**, the **presenter strip**,
the **guest viewer**, the **tour**, and the end of the night. Nothing here
is gated by hardware; everything runs on the reference rig. Where the rig
limits the show (a fork mount that swings near people, a 12.99' field,
short subs for deep sky), the screens say so to the audience in plain words.

### 8.1 What a visitor should feel *(inferred)*

PRD 11.5 gives the test: a visitor looks at the wall for ten seconds and
knows what they are seeing, that it is real, and that it is coming from the
telescope in front of them. Every layout below is built for those ten
seconds, in this order of attention:

1. **The image, large.** It takes most of the wall in every state that has
   an image.
2. **What it is**, in one line, at the size people read from a few metres.
3. **That it is live, and from here**: the provenance label, and in a live
   state the frame count rising.
4. **Why it matters**: two or three lines at the visitor's level.
5. **What happens next**: the next stop, or "the telescope is moving".

What makes this different from a laptop turned around is that the screen
explains itself while the telescope works, and never lies about what it is
showing. A visitor who learns that the stack has kept the best 312 of 4,000
frames has learned how planetary imaging works without anyone giving a
talk *(inferred)*.

### 8.2 The three surfaces and who controls what

| Surface | Shows | Controlled by | Can command | Requirement |
|---|---|---|---|---|
| Audience wall | One of the wall states (8.3) | The presenter strip | Nothing; it has nothing to click | PO-1, R-15 |
| Presenter strip | A live thumbnail of the wall, the tour, the presenter actions | The operator | Presenter actions only; a slew goes through the operator's confirm and READY | OS-10, PO-10, PX3 |
| Guest viewer | The wall's image and explanation, at the guest's level | Each guest picks only their level | Nothing (no command channel exists, architecture plan 6.5) | PO-7, PO-17 |

The presenter is the operator for now (OD-8). The strip is built so that a
second presenter on a tablet could use the same actions later without a
change to the wall.

### 8.3 The audience wall

#### Geometry

Designed at 1920 x 1080 and laid out in fractions of the screen, so a
3840 x 2160 wall draws the same layout at twice the pixels. Phase 96.3's
`AudienceLayout.h` already does the fit, the inset and the bracketed frame;
the wall extends it rather than starting again.

```
┌──────────────────────────────────────────────────────────────────────────────┐
│  ┌ safe area: 5% inset on every side ─────────────────────────────────────┐  │
│  │ ● LIVE                     ▲ THE TELESCOPE IS MOVING (when it is)      │  │ top band 9%
│  │ JUPITER                                                                │  │
│  │                                                                        │  │
│  │         ┌──────────────────────────────────────────────┐               │  │
│  │         ⌜                                              ⌝               │  │
│  │                                                                        │  │
│  │                         image, centred,                                │  │ image 62%
│  │                     aspect kept, bracketed                             │  │
│  │                                                                        │  │
│  │         ⌞                                              ⌟               │  │
│  │                                                                        │  │
│  │ The largest planet. The dark spot near the bottom is the shadow of     │  │ caption band 20%
│  │ its moon Io, falling on the clouds right now.                          │  │
│  │ 8SE · ASI678MC · 4,120 frames · best 312 kept        next: TRAPEZIUM   │  │ foot line
│  └────────────────────────────────────────────────────────────────────────┘  │
└──────────────────────────────────────────────────────────────────────────────┘
```

| Region | Size *(proposed)* | Type | Holds |
|---|---|---|---|
| Safe area | 5% inset | — | Nothing is drawn outside it, so a TV's overscan never cuts a label |
| Provenance badge | top-left of the top band | 28, label face, with its shape | `● LIVE`, `● LIVE STACK (312)`, `◆ CAPTURED 21:14`, `◆ REFERENCE`, `◆ SIMULATED` (R-13) |
| Target name | under the badge | 47 | The target's common name |
| Motion banner | top band, right, only when true | 28, warning role, `▲` | Fixed text from the caption table (8.4) |
| Image area | 62% of the height, the width that keeps the aspect | — | The presented image (architecture plan 5.5), with marks only (labels, PO-5) |
| Caption band | 20% | 47 for the first line, 28 for the rest, at most three lines | The explanation at the chosen level (PO-6) |
| Foot line | one line | 20, dim | The rig, the frame count and kept frames in a live state, and the next stop |
| QR corner | bottom-right, inside the safe area, only where 8.3's states say | — | The guest link (PO-7; AD-6) |

**Legibility from a few metres.** The design language reserves 47 for
audience surfaces. A common signage rule of thumb is about 25 mm of letter
height per 3 m of viewing distance *(recalled)*. On a 55-inch 1080p screen a
pixel is about 0.63 mm, so 47 px type (cap height near 33 px) is about 21 mm,
legible to roughly 2.5 m *(inferred)*. Smaller or more distant walls need
larger type, so *(proposed)* the wall scales its type from the monitor's
physical height (which the display reports) to hold a target reading
distance the presenter sets once per screen, default 3 m.

**Darkness** (NF-4). A bright wall spoils every visitor's dark adaptation
and the observers' at the eyepiece. *(proposed)* The wall opens at a night
level: a near-black void, text at the design language's Text luminance and
no brighter, and the image's brightness capped. The presenter strip has
`WALL RED`, which applies night vision's transform to the wall only. Both
are UD-5.

**What a wall never shows** (R-14, PX4): an error, a dialog, a toast, a
cursor, a file path, a placeholder number (D9), the operator's histogram or
tool row, anything about a guest, an image without a provenance badge, or a
Windows notification (the wall window asks the system to suppress them
while it is fullscreen, *proposed*).

#### The wall states

Eleven states, each with a fixed layout. The presenter chooses among them;
the snapshot (architecture plan 5.6) moves the wall between the automatic
ones (moving, fallback). The state is always shown on the presenter strip's
thumbnail, so the operator never has to look away to know what the room
sees.

| # | State | When | Image area | Caption band | QR | Requirement |
|---|---|---|---|---|---|---|
| W-1 | **Welcome** | Public Observatory turned on, before the first stop | Tonight's sky from the site now (the sky map's render, turned for an audience), with what is up labelled | "Tonight at this telescope" and the tour's stops in order | Large, with "Follow along on your phone" | PO-1, PO-7, PO-11 |
| W-2 | **Moving** | A slew is pending or under way | The sky map: where the telescope points now, where it is going, and the path | From the caption table (8.4), for example "The telescope is moving to Saturn." | Corner | PO-12 |
| W-3 | **Live** | The target is acquired and frames arrive | The presented image, provenance `● LIVE` | The explanation at the chosen level | Corner | PO-1 to PO-3, PO-6 |
| W-4 | **Live stack** | The live stack runs (183.0) | The stacked image, `● LIVE STACK (n)`, with a thin evolution strip under it: frames seen, frames kept, the detail measure rising | "Each second the camera takes hundreds of pictures. The telescope keeps the sharpest and adds them together." (child level shorter) | Corner | PO-4 |
| W-5 | **Explain** | The presenter presses EXPLAIN or MAP | The object panel's content for the audience: scale against Earth, where it is on the sky map, for a NEO the orbit view (NE-9) | Longer text at the level, up to five lines | Corner | PO-6, PO-10, NE-9 |
| W-6 | **Still** | The presenter shows a saved still | The still, `◆ CAPTURED hh:mm` | Its target, time and what it shows | Corner | PO-9, PO-10 |
| W-7 | **Held** | The presenter presses HOLD | The frame at the moment of the hold, relabelled `◆ CAPTURED hh:mm` (a held image is no longer live, PX1) | Unchanged | Corner | PO-10 |
| W-8 | **Fallback** | No fresh image for the set time (5 s, architecture plan 6.2), clouds, a fault, a lost camera | Tonight's captured images in turn, each `◆ CAPTURED hh:mm`; before the first capture, an explainer card for the current target with `◆ REFERENCE` art only if the presenter has added any | A caption from the table (8.4) | Corner | PO-14 |
| W-9 | **Blank** | The presenter presses BLANK | True black | Nothing | None | PO-10 |
| W-10 | **Solar check** | A solar session is confirmed and the target is the Sun | Nothing until the operator confirms the filter in the strip; then the image | "This telescope has a certified solar filter fitted. Never look at the Sun without one." | Corner | PO-16 |
| W-11 | **Tonight's gallery** | End of night, or the presenter's GALLERY | Tonight's stills in a grid, each with its target and time | "Tonight at this telescope: Jupiter, Saturn, the Moon …" | Large | PO-9, PO-15 |

Two states are **automatic and outrank the presenter**: W-2 when the mount
is about to move or moving (a person near the telescope matters more than
the show), and W-8 when there is no fresh image (no blank or frozen-as-live
wall, ever). When the reason clears, the wall returns to the state the
presenter had chosen.

#### A NEO pass on the wall

A satellite pass is the most exciting thing a public night can show and
the hardest to show honestly, because the target is in the field for
seconds. The wall's states handle it without a special mode:

1. **W-5 with the orbit view**, two minutes before rise: where it will
   appear and when, with a countdown ("The International Space Station
   rises in the north-west in 1 minute 42 seconds").
2. **W-2** as the mount moves to the entry point.
3. **W-3** for the pass itself, `● LIVE`, with the satellite's name as a
   mark beside it if image lock holds.
4. **W-6** straight after: the best frame of the pass as a still,
   `◆ CAPTURED hh:mm`, because the live pass is over in seconds and people
   want to see it again.

#### A deep-sky stop on the wall

Tier A deep sky is short subs, so a deep-sky stop shows `● LIVE STACK (n)`
building from 10 to 30 s subs. *(proposed)* The tour offers only targets
the rig shows well (bright, small: planetary nebulae, globular cores,
double stars), and the caption says what the rig cannot do: "This picture
is two minutes of light. Big observatories collect it for hours." That is
the honesty rule (D10, PX1) told to an audience.

### 8.4 The caption table

Every automatic wall text comes from this fixed table, keyed by the
night-state snapshot's fields. No fault message, log line or exception text
can reach the wall, because the wall has no path to one (architecture plan
6.2: the audience sink ignores everything). Wording *(proposed)*:

| Snapshot condition | Wall state | Caption |
|---|---|---|
| Slew pending confirmation | W-2 | "The telescope is about to move to {target}. Please stand clear of it." |
| Slewing | W-2 | "The telescope is moving to {target}." |
| Slewing, target is the Sun, solar session confirmed | W-2 | "The telescope is moving to the Sun. Its solar filter is fitted." |
| Acquiring (slew done, no lock yet) | W-3 | "Finding {target} in the telescope's view." |
| No frame for 5 s, camera connected | W-8 | "Waiting for a clear view. This is {target} from {hh:mm} tonight." |
| Camera lost | W-8 | "The camera is resting. This is {target} from {hh:mm} tonight." |
| Clouds (seeing or transparency below the set floor) | W-8 | "Clouds are passing. This is {target} from {hh:mm} tonight." |
| Mount stopped by the emergency stop | W-8 | "The telescope has stopped. This is {target} from {hh:mm} tonight." |
| Recording | W-3 or W-4 | No caption change; the foot line adds "recording" |
| Nothing captured yet tonight, no image | W-8 | "The telescope is getting ready." |
| Emulator build | any | The badge reads `◆ SIMULATED`; captions unchanged |

A scenario checks the table: every snapshot condition maps to exactly one
caption, and no caption ever contains text from the fault that caused it
(backlog 2.3's acceptance).

### 8.5 The presenter strip

**Where.** *(proposed, UD-1)* A band 64 high across the main window, under
the status strip and over both the preview and the panel, present only
while the Public Observatory is on. The preview gives up 64 px of height and
the view layout contract lays out again (the dock keeps its rule, and
`view-roi.scn` proves it at the owner's preview size with the strip on).
Nothing in the strip sits over STOP, READY, RECORD or the mode chip (R-10).

```
┌──────────────────────────────────────────────────────────────────────────────────────────────────┐
│◆ PLANETARY ▾│ ■ LIVE … status strip …                                     │ ◆ PUBLIC │ 21:47:03  │
├─────────┬──────────────────────────────┬──────────────────────────────────────────┬──────────────┤
│▓▓▓▓▓▓▓▓▓│ WALL: W-4 LIVE STACK (312)   │ [NEXT STOP: TRAPEZIUM ▸] [HOLD] [EXPLAIN]│ ? 2   PHONES │
│▓ thumb ▓│ STOP 4 OF 7 · JUPITER · 06:10│ [STILL] [MAP] [LEVEL: BEGINNER ▾] [BLANK]│ 6    WALL RED│
├─────────┴──────────────────────────────┴──────────────────────────────────────────┴──────────────┤
│ … preview and panel as in 4.1 …                                                                   │
```

| Element | What it does | Requirement |
|---|---|---|
| Wall thumbnail | What the wall shows now, drawn from the same presented image and state, with its badge. A second wall gets a second thumbnail | PO-1, OS-10 *(the "confidence monitor" idea from broadcast, recalled)* |
| Wall state and tour position | `WALL: W-4 LIVE STACK (312)`, `STOP 4 OF 7 · JUPITER`, time at this stop | PO-11 |
| NEXT STOP | Moves the tour to the next stop: the wall goes to W-2's "about to move" caption, and the strip shows `CONFIRM SLEW TO TRAPEZIUM` as its primary button. The slew happens only on that press, through the same controller and READY gate as any GO TO (architecture plan 4.3). The press is the operator's, never a guest's | PO-11, PX3 |
| HOLD | W-7. Press again to return to live | PO-10 |
| EXPLAIN, MAP | W-5 with the object panel's content, or with the sky map | PO-10 |
| STILL | Saves a still to tonight's gallery, and offers SHOW for W-6 | PO-9, PO-10 |
| LEVEL | CHILD, BEGINNER or ENTHUSIAST for the wall; guests choose their own | PO-6, PX5 |
| BLANK | W-9 | PO-10 |
| Questions | `? n` opens the queue (8.8) | PO-13 (P2) |
| PHONES | How many guest viewers are connected, a count and nothing else | PO-17, PX6 |
| WALL RED | Night vision on the wall alone | NF-4 |
| GALLERY | W-11; in the overflow on the left until the end of the night, then promoted | PO-9, PO-15 |

**One screen, one person.** With the strip, the operator runs the whole
night without leaving Operator Studio (PRD 11.6's second measure): every
action above is one click from screen 1, and none needs a keyboard, so the
arrow keys stay on the mount.

**On a single screen** (3.3) the thumbnail grows to the strip's left third,
because there is no wall to glance at.

### 8.6 The guest viewer

A page served on the local network while the Public Observatory is on
(architecture plan 6.5: its own port, read-only, compiled-in files, no
command channel). Built for a phone held at arm's length in the dark, at
390 x 844 CSS pixels and upward *(proposed design size)*.

```
┌──────────────────────────────┐
│ ● LIVE STACK (312)     21:47 │  badge and time
│ JUPITER                      │  target, large
├──────────────────────────────┤
│                              │
│                              │
│         the image            │  tap: full screen, landscape
│                              │
│                              │
├──────────────────────────────┤
│ The largest planet. The dark │
│ spot near the bottom is the  │  explanation at the
│ shadow of its moon Io.       │  guest's level
│                              │
│ LEVEL  [CHILD] [◆BEGINNER]   │
│        [ENTHUSIAST]          │
├──────────────────────────────┤
│ NEXT  Trapezium, in 6 min    │  from the tour
├──────────────────────────────┤
│ TONIGHT SO FAR               │
│ [Moon 20:51] [Jupiter 21:14] │  view only (OD-5)
├──────────────────────────────┤
│ ◆ RED SCREEN   for dark eyes │
└──────────────────────────────┘
```

| Element | Rule | Requirement |
|---|---|---|
| Joining | The QR code on the wall opens the page; no sign-in, no name, no cookie | PO-7, PX6 |
| First view | The level chooser, once, with "You can change this any time" | PO-6, PX5 |
| Image | The public image, refreshed every 10 to 30 s (PO-8), always with its badge. Between refreshes it says how old it is ("12 s ago") so a still never reads as live | PO-3, PO-8, PX1 |
| Wall states | The page follows the wall: W-2 shows "The telescope is moving to Saturn"; W-8 shows the fallback image with its badge; W-9 shows a black page with "The screen is resting" | PX4 |
| Level | Kept in the page's memory only, so a reload asks again *(proposed)*. Nothing is stored on StarMachine about the guest | PX6 |
| Tonight so far | The gallery's stills, to look at. Saving to the phone waits for OD-5: no download link is served until the owner decides | PO-9, OD-5 |
| Red screen | The page's own night vision, one tap; the page also opens dark | NF-4 |
| Asking a question | A text box under the explanation once PO-13 is built; size-capped and rate-limited, delivered only to the presenter's queue | PO-13 (P2) |
| Errors | The page has its own caption table, the wall's, so a dropped connection reads "Reconnecting to the telescope …" and nothing technical | PX4 |
| Offline | Everything (page, script, fonts) is served by StarMachine; no request goes to the internet | PX7, D7 |

**The guest viewer is not Browser** (OD-4). Browser is the operator's,
signed in, with controls. The guest page has none and lives on its own
port; a guest cannot reach Browser from it.

### 8.7 The tour

**Before guests arrive** (PRD 11.3 step 1). A TOUR tab in the GoTo window,
shown while the Public Observatory is on *(proposed)*:

```
┌───────────────────────────────────────────────────────────────────────────────────┐
│ GOTO   TONIGHT   PASSES   TRANSITS   ◆ TOUR                         7 stops · 2h10 │
├───────────────────────────────────────────────────────────────────────────────────┤
│  #  TARGET        BEST     ALT AT BEST   STAY   ◆ THIS RIG     WHY                 │
│  1  Saturn        18:40    45°           15m    ■ YES          rings               │
│  2  The Moon      19:30    50°           15m    ■ YES          terminator craters │
│  3  ISS pass      19:58    67°            5m    ■ YES          bright pass         │
│  4  Jupiter       22:30    48°           20m    ■ YES          Io shadow 22:05     │
│  5  Trapezium     23:00    50°           10m    ■ YES          stars being born    │
│  6  Castor        23:30    60°           10m    ■ YES          a double star       │
│  7  Andromeda     23:40    55°            —     ▲ NO: larger than the field (mosaic only) │
├───────────────────────────────────────────────────────────────────────────────────┤
│ [ SUGGEST AGAIN ]  [ ADD TARGET ]  drag a row to reorder   [ START TOUR ]          │
└───────────────────────────────────────────────────────────────────────────────────┘
```

The rows illustrate the columns, not a real night.

| Column | Meaning | Requirement |
|---|---|---|
| BEST | When the target is best placed tonight, from the night plan | PO-11, 163 |
| STAY | How long the presenter plans to spend, editable | PO-11 |
| THIS RIG | NEO's observable rule, extended to every target: too faint, too low, larger than the field, behind the Sun guard (6.1) | NE-2, D10 |
| WHY | One short reason, from events (137), phase and conditions | PO-11 |

**At each stop** (PRD 11.3 step 3), the flow runs as the strip drives it:

```
 NEXT STOP ──▶ wall W-2 "about to move" ──▶ operator presses CONFIRM SLEW
      │                                            │
      │                                  (READY gate, Sun guard)
      ▼                                            ▼
 strip shows the stop's notes      wall W-2 "moving"  ──▶  mount settles
                                                           │
                                         discipline's normal acquisition
                                                           │
                                                           ▼
                      wall W-3 LIVE ──▶ W-4 LIVE STACK ──▶ presenter: STILL, EXPLAIN
```

A tour stop never skips the operator's confirmation, and the motion warning
is set before the slew command is sent, with its lead time (architecture
plan 5.6; backlog 2.6).

### 8.8 Visitor questions (P2)

Questions arrive in the strip's queue (`? 2`). Each opens as a card with
three choices: ANSWERED ALOUD (dismiss), PUT ON WALL (the presenter types a
short answer, shown in the caption band for a set time), and DRAFT (the
assistant drafts an answer, shown to the presenter only; it reaches the
wall only after APPROVE). A question shows only its text and its age, never
anything about who sent it (PX6). PO-13, backlog 2.18.

### 8.9 The end of the night

| For | Screen | Holds | Requirement |
|---|---|---|---|
| Visitors | W-11 on the wall, and TONIGHT SO FAR on their phones | Tonight's stills with target and time | PO-9 |
| The operator | STATS, a public-night report | Targets in tour order, best images, frame counts, quality, weather, events, the drop ledger's figure for audience surfaces (zero is the goal, PRD 11.6) | PO-15 |

### 8.10 A public solar day

The same screens in daylight, with two differences: W-10 comes before any
solar image and needs the operator's confirmation in the strip that the
filter is fitted, and the Sun guard stays in force exactly as at night
(FD-3, PO-16). Without a confirmed solar session the tour does not offer
the Sun at all.

---

## 9. Browser mode (today's Dash)

Renamed by the owner (OD-4, roadmap B5): "rename Dash to Browser for Browser
mode". The UI changes are the user-facing name only; Browser keeps its role
as the operator's phone and tablet mirror and the automated-test surface.

| Place | Today | After B5 |
|---|---|---|
| Rail button | `DASH` | `BROWSER` (fits the rail's 64 px at its label size, *to be measured*; short form `BRWSR` if not) |
| Served page's title | Dash | RadukCapture Browser |
| Help, wiki, README, messages | Dash | Browser |
| Code identifiers and file names | `Dash…` | May follow later (B5) |

As built (2026-12-25): `BROWSER` measured 64 px against the rail
button's 60 (`toolbar_layout`'s fit check), so the button reads `BRWSR`.
The Help, wiki, README and messages say "Browser mode", which keeps the
name apart from the web browser it runs in.

Once the presented-image bus exists (backlog 2.1), Browser's preview moves
onto it and shows what the operator sees, stretch and live stack included
(architecture plan 5.5).

---

## 10. Flows across modes

| Situation | What the screens do |
|---|---|
| **A planet night with an ISS pass in it** | The night plan already queues the pass (118). Two minutes before, a notice under the strip offers `SWITCH TO NEO`. The operator switches (refused while recording, so the planetary run ends first), runs the pass from the TRACK tab, and switches back; the target, ROI and window placement are as they were |
| **The same night, public** | The wall goes through 8.3's NEO pass sequence; the tour has the pass as its own stop with its time fixed |
| **Clouds mid-tour** | The wall goes to W-8 on its own; the strip says `WALL: W-8 FALLBACK (clouds)`; the presenter can show stills (W-6) or the gallery (W-11) until it clears; the tour waits on the current stop |
| **A fault mid-tour** | The operator sees the fault in the studio as today (notification bar, toast); the wall sees only W-8's caption; the guest page follows the wall |
| **The emergency stop on a public night** | The mount stops; the wall shows W-8 "The telescope has stopped"; nothing on the strip resumes motion without a fresh CONFIRM SLEW |
| **Public Observatory turned off** | The wall windows close (or return to the share view if the owner left `Shift+V` on), the guest listener unbinds, the strip goes and the preview takes its 64 px back |

---

## 11. Other states every screen handles

| State | Rule |
|---|---|
| Emulator build | `EMU` in the status strip (exists); `◆ SIMULATED` on every audience surface (UD-6) |
| No hardware connected | Tabs show their primary controls disabled with the reason in the header (`CAMERA ▲ NOT CONNECTED  [HW]`) |
| Offline | Every fetched list shows its cache age in its header, and `▲ STALE` past a set age (FD-6; phase 223.0 put the ages on screen, 2026-12-25) |
| A long job running in another mode | The status strip shows it (`● REC`, `◆ SEQUENCE 41/120`, `◆ PLAN`) in every mode (R-11) |
| A gated control | Disabled, `Needs: <hardware>` in place of its value (R-12) |
| First launch | The five-screen guess (3.2), then the owner's placement from then on |
| Narrow screens | Every region's short form; the dock's rule picks band or column; `[VIEW]` names anything left out |

---

## 12. How each layout is proven

Every layout here is proven the way the view layout contract proves the main
view: measured on screen, in the emulator, by a scenario that fails on an
overlap, a clipped text or a wrong state. Proposed checks, each to be named
for real when its item is built:

| Check | Kind | Proves | Backlog |
|---|---|---|---|
| `view-roi.scn` with the presenter strip on | scenario (exists, extended) | The preview's regions still fit with the strip's 64 px gone, at 1262 x 1000 and at 760 x 650 | 2.5 |
| A tabs scenario | scenario | Every tab in every mode opens at the narrowest panel and logs `[VIEW] tab <name> fits` | 207.1 |
| A mode-switch scenario | scenario | Switching keeps devices, target, record and placement; switching is refused while recording, with its reason | 4.1 |
| A wall-states scenario | scenario | Each of W-1 to W-11 renders with its badge, at 1920 x 1080 and at 3840 x 2160 | 2.3 |
| A wall-faults scenario | scenario, 157's fault table | Every injected fault puts its caption-table text on the wall, and no fault text | 2.3 |
| The caption table | bench test | Every snapshot condition has exactly one caption; no caption takes text from a fault | 2.3 |
| The presenter strip | scenario | Every PO-10 action reachable from the strip; NEXT STOP never moves the mount without CONFIRM SLEW | 2.5, 2.6 |
| The guest page | Playwright spec, beside Browser's | The page has no control that sends anything but a question; it follows the wall's states; it shows a badge on every image | 2.9 |
| A tour of three stops | scenario | Announce, map, confirmed slew, explain, live, save, in that order | 2.14 |
| Screenshots | `WindowShot.h` | Each new screen captured for the wiki and for the owner's review | each |

---

## 13. Traceability

| Requirement | Section | Backlog rank |
|---|---|---|
| OS-1 discipline modes | 4.2, 4.3 | 4.1 |
| OS-4 tabs under the contract | 4.4, 4.7 | 207.1 |
| OS-5 the night's lifecycle | 4.5 | *(Candidate)* |
| OS-7 checklist before REC | 4.1, 5.3 | 0.1 |
| OS-10 presenter strip | 8.5 | 2.5 |
| PL-6 target profile | 5.2 | 0.2 |
| PL-9 side by side | 5.3 | 2.17 |
| NE-1, NE-2 tonight's list, this rig | 6.1 | phase 5 |
| NE-3 acquire and follow | 6.2 | exists |
| NE-6 to NE-9 | 6.3 | phase 5 |
| DS-1, DS-6 sequences and rotation budget | 7.3, 7.4 | phase 6 |
| DS-2 to DS-5, DS-7, DS-8 | 7.5 | phase 6 |
| DS-9 to DS-13 gated | 7.6 | phase 7 (held, OD-7) |
| PO-1, PO-2, PO-3 wall, cost, provenance | 8.3 | 2.1, 2.3 |
| PO-4 live evolution | 8.3 (W-4) | 2.11 |
| PO-5 labels | 8.3 | 2.12 |
| PO-6 levels | 8.3, 8.5, 8.6 | 2.7 |
| PO-7, PO-17 guests, no visitor data | 8.6 | 2.9 |
| PO-8 public image | 8.6 | 2.13 |
| PO-9 gallery | 8.3 (W-6, W-11), 8.9 | deferred route (OD-5) |
| PO-10 presenter actions | 8.5 | 2.5 |
| PO-11 tour | 8.7 | 2.14 |
| PO-12 motion warning | 8.3 (W-2), 8.4 | 2.6 |
| PO-13 questions | 8.8 | 2.18 |
| PO-14 fallback | 8.3 (W-8), 8.4 | 2.3 |
| PO-15 end-of-night report | 8.9 | 2.15 |
| PO-16 public solar | 8.10 | 2.16 |
| NF-4 night legibility | 8.3, 8.6 | 2.3 |
| B5 Browser | 9 | B5 |

---

## 14. Decisions this specification asks for

Each with this document's pick, in the style of the PRD's section 15.

| # | Decision | Options | Pick |
|---|---|---|---|
| UD-1 | Where the presenter strip goes | (a) a 64 px band under the status strip, only while the Public Observatory is on; (b) a sixth panel tab, SHOW; (c) a window of its own | **(a).** It is reachable without changing tab, it carries the wall's thumbnail in the operator's line of sight, and it never covers STOP, READY or RECORD. Its cost is 64 px of preview height on a public night, which the dock's rule absorbs |
| UD-2 | Where the night bar goes | (a) above the panel's tabs; (b) in the status strip; (c) nowhere, OS-5 left to the night plan | **(a).** The strip is full at 1280 wide, and what comes next is done in the panel |
| UD-3 | RECORD at a fixed foot of the panel | (a) yes, on every tab and in every mode, with the REC checklist's summary; (b) leave it on its tab | **(a).** The control the night exists for should not depend on which tab is open (R-10) |
| UD-4 | Tab names for NEO and Deep Sky | (a) NEO: TRACK, CAMERA, MOUNT, OUTPUT; Deep Sky: FRAME, FOCUS, SEQUENCE, CALIBRATE, DEW; (b) the same five tabs in every mode, with mode content inside | **(a).** A tab named for the job is found faster, and the shared tabs keep their names |
| UD-5 | The wall's brightness | (a) open at a night level, with WALL RED one press away; (b) open at full brightness | **(a).** Observers at the eyepiece lose their dark adaptation to a bright wall; the presenter can raise it |
| UD-6 | `SIMULATED` on audience surfaces in the emulator build | (a) a fifth provenance label, always shown in the emulator; (b) no label | **(a).** A demonstration indoors must never pass simulated frames as a live sky (PX1). It extends PO-3, so it is the owner's call |
| UD-7 | The QR code on the wall | (a) large on W-1 and W-11, a small corner on the live states, switchable from the strip; (b) on W-1 only; (c) always large | **(a).** Late arrivals can still join, and the corner keeps the image clear |
| UD-8 | A wall on a P1000 output | (a) allowed and warned, as phase 42 warns for the preview; (b) refused | **(a).** The wall is rate-capped and the owner knows the cabling better than a heuristic |
| UD-9 | A satellite chosen in Planetary mode | (a) a notice offering the switch; (b) switch automatically | **(a).** A mode switch reshapes the panel, and nothing in the studio should change shape without the operator's press |

---

## 15. Glossary

- **Audience wall**: the Public Observatory's full-screen window for
  visitors; one of eleven states (8.3).
- **Caption table**: the fixed texts the wall shows for automatic states;
  the only path from a fault to the wall (8.4).
- **Confidence monitor**: the wall's thumbnail on the presenter strip.
- **Fixed foot**: the bottom of the panel, where RECORD and the REC
  checklist's summary sit on every tab.
- **Gated**: needs hardware the reference rig lacks; drawn disabled with
  `Needs: <hardware>` (R-12).
- **Guest viewer**: the read-only page on a visitor's phone.
- **Mode chip**: the discipline selector at the status strip's left.
- **Night bar**: the night's seven stages, above the panel's tabs.
- **Presenter strip**: the Public Observatory controls inside Operator
  Studio.
- **Provenance badge**: `LIVE`, `LIVE STACK (n)`, `CAPTURED hh:mm`,
  `REFERENCE`, or `SIMULATED` in the emulator.
- **Rotation budget**: the longest sub the alt-az mount allows for a target
  at a time (7.3).
- **Wall state**: one of W-1 to W-11.
