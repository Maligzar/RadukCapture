# RadukCapture: master product requirements

Written 2026-12-24 against `master` `3d49c51`; the owner answered its eight
open decisions the same day ([section 15](#15-decisions-taken-by-the-owner)).
Deliverable 1 of the four the owner asked for on 2026-12-23:

> "Master Product Requirements Document (PRD): Exactly what RadukCapture
> should become, including all three imaging disciplines and the public
> observatory experience."

and, on the same evening:

> "design the Public Observatory experience now, not as an afterthought. It
> could be the feature that makes RadukCapture stand out from traditional
> astrophotography software."

The other three deliverables build on this one, in this order: the technical
architecture plan (how the C++ evolves without breaking the capture engine),
the prioritized development backlog (features, dependencies, acceptance
criteria, phases), and the UI/UX design specification (screen layouts for
Operator Studio, Planetary Imaging, NEO Observatory, Deep Sky and Public
Observatory). Each of them cites the requirement IDs below (`OS-3`, `PO-12`,
and so on), so a requirement keeps its ID once published: a dropped one is
struck through, never renumbered.

## How this document relates to the others

| Document | Says | Does not say |
|---|---|---|
| **This PRD** | What RadukCapture becomes, for whom, and what "done" means for each pillar | What to build next, or what state anything is in |
| [`ROADMAP-Next.md`](ROADMAP-Next.md) | What comes next and why; the only place work is queued ([Next, in order](ROADMAP-Next.md#next-in-order)) | Product scope beyond the queued work |
| [`PHASE-STATUS.md`](PHASE-STATUS.md) | The state of each phase, with evidence | Intent |
| [`View-Layout-Contract.md`](View-Layout-Contract.md), [`design/Instrument-Design-Language.md`](design/Instrument-Design-Language.md) | Where things go on screen, and how they look | Which screens exist (the UI spec will) |

Nothing in this PRD is queued by being written here. A requirement marked
**New** becomes work only when the owner gives it a row in the roadmap, the
same rule that holds for the platform review's candidates (`RC1` to `RC20`).

**Claim labels used below.** Unlabelled statements about the code are
checked against `master` `3d49c51` or its docs. *(inferred)* marks this
document's own reasoning. *(proposed)* marks a target or a number this
document suggests and the owner has not set.

---

## 1. Vision

**RadukCapture is one instrument application for one telescope: it records
the most detail the rig can deliver from whatever is bright in tonight's
sky, and it lets the people standing beside the telescope watch that happen,
live and honestly.**

Three imaging disciplines share one capture engine, one sky model, one
record of every night and one operator surface:

1. **Planetary imaging** (the Moon, the Sun, the planets): lucky-imaging
   capture good enough to beat the best existing capture tools on surface
   detail. This is the product's first purpose and stays first.
2. **The NEO Observatory** (near-Earth asteroids, satellites, rocket bodies,
   anything Horizons can predict): find it, follow it, record it, and, where
   the rig can, measure it well enough to report.
3. **Deep sky** (galaxies, nebulae, clusters, star fields): what the
   reference rig can honestly do now (short subs on an alt-az mount), and a
   defined path to full deep-sky imaging as hardware is added.

A fourth pillar is not a discipline but a way of running any of them:

4. **The Public Observatory**: the same night, presented to an audience.
   Visitors see the telescope's real image on large screens and on their own
   phones, explained at their level, while the operator keeps full control
   and the capture loses nothing.

**Why the Public Observatory is the differentiator** *(inferred)*. Capture
programs (FireCapture, SharpCap) are built for the person at the laptop;
outreach today means a laptop screen turned around, or a phone held to the
eyepiece. RadukCapture already has the parts nobody else combines: a share
view that costs the capture nothing (phase 89), five screens with remembered
placement (42), an object panel with narrative and rotating facts (92, 214),
Jupiter's events computed live (137), a live stack (183.0), a LAN client with
tokens (154.0a), and a rule that every feature is labelled by its evidence
(180). Put together and designed for an audience, they become something no
astrophotography package offers: a telescope that explains itself while it
works.

## 2. Direction and principles

These are the owner's standing rules, carried into product requirements. A
requirement below that conflicts with one of them is wrong, not the rule.

| # | Principle | Source |
|---|---|---|
| D1 | **Planetary first.** Make this the best planetary capture application ever made, surface detail above all. Then the best astrophotography application for a CMOS camera. | Owner, 2026-11-01 |
| D2 | **Bright targets lead.** Planets, the Moon, satellites, rockets and the like rank above faint deep sky. | Owner, 2026-11-01 |
| D3 | **Adoption is not a goal.** Breadth for a market does not drive ranking. The Public Observatory's audience is visitors to the telescope, not users of the software, so it is consistent with this. | Owner, 2026-11-01 |
| D4 | **The capture costs nothing.** No surface (share view, Dash, the audience, a phone) may cost a frame. "The night is the scarce resource; the audience is not." | Phase 89 plan |
| D5 | **The app first, Dash second.** Every control and reading lives in the app; Dash mirrors. | Owner, 2026-11-21 |
| D6 | **Status by evidence.** Every feature is labelled by what has proven it (sky, rig, emulator, written). The product never claims more than it has shown. | Phase 180, `PHASE-STATUS.md` |
| D7 | **Offline always works.** Nothing online is required; every fetch is an optional extra with a local cache. | README, phase 151 |
| D8 | **The assistant advises, never acts on hardware** without the operator's OK. | Phase 152 |
| D9 | **Honest readouts.** Placeholder sensors are shown plainly; measured versus inferred is tracked in the database. | Owner, Dec 2026 |
| D10 | **Hardware limits are named, not hidden.** A goal the reference rig cannot reach is written as a gated goal, with the hardware that lifts it. | Owner, 2026-12-23; suggested in the channel the same evening and not rejected |
| D11 | **Stacking is a goal**, possibly years long and involving other people; AutoStakkert stays the final stacker until RadukCapture's stack matches it (Gate G1). | Owner, 2026-12-04 |

**How this PRD widens the 2026-11-01 direction, and what it does not
change.** It adds the NEO Observatory, Deep Sky and the Public Observatory as
named pillars with their own requirements. It does not change the order:
planetary capture remains the first purpose, and deep sky stays after
release 4.0 (owner, 2026-11-13). The Public Observatory gets its own
milestone after release 3.5 and before 4.0 (**OD-1**, decided 2026-12-24).

## 3. Users and situations

| Who | Situation | What they need from RadukCapture |
|---|---|---|
| **The operator** (the owner today; the only user) | A solo imaging night at StarMachine, five screens, the 8SE in the yard | Everything: control, numbers, histogram, focus, records. Tolerates density, because they put it there |
| **The presenter** (the same person, at a star party or public night) | Guests nearby, talking while operating | The same control, plus a small set of presenter actions reachable without leaving the operator's screen |
| **A visitor** (child, beginner or enthusiast) | Standing a few metres back from a wall screen, in the dark, or holding a phone | The planet, large; what it is, in words at their level; proof it is live from this telescope; something to take home. Tolerates nothing else |
| **A collaborator** | Reading the autofocus wiki, or receiving data (WinJUPOS, ALPO, the MPC) | Complete math, documented formats, reproducible records |
| **Another rig's owner** (not a target user, D3) | Reading the docs to choose hardware | The hardware-limit columns: what each limit costs, and what changing the hardware bought |

## 4. Product surfaces

The UI spec lays these out; this section fixes what each one *is*.

| Surface | What it is | Who sees it | Exists today as |
|---|---|---|---|
| **Operator Studio** | The operator's whole workspace: the main view under the view layout contract, the status strip, the dock, the panel tabs, the sky map, GoTo, the telemetry deck, Help and the assistant, across up to five screens. The shell every discipline runs inside | Operator | `gui/Window.cpp` and the five top-level windows (42), 207.0's main view, 212's telemetry deck |
| **Planetary Imaging** | The discipline mode for the Moon, Sun and planets: lock, focus, exposure, seeing, record, stack | Operator | Most of the current app |
| **NEO Observatory** | The discipline mode for fast and near-Earth targets: what is up and observable, acquire, follow, record, measure | Operator | The Passes tab (116 to 118), Horizons targets (121), image-only tracking (122), NEOs and satellites on the sky map (128, 130, 131), flights overhead (204) |
| **Deep Sky** | The discipline mode for long-integration targets: frame, focus on stars, sequence, calibrate, integrate | Operator | Outlined only (150); RUN DARKS (173), plate solving (47b, 110, 209) |
| **Public Observatory** | The audience mode laid over any discipline: an **audience wall** (large screens), a **presenter strip** inside Operator Studio, **guest viewers** on phones and tablets, and **remote viewers** on the internet through the owner's relay (added 2026-12-26, [`LIVE-VIEW-SPEC.md`](LIVE-VIEW-SPEC.md)) | Visitors; the presenter strip is the operator's | The share view and its caption (89, 104), Dash on the LAN (166, 154.0a) |
| **Browser mode** (called Dash until B5 renamed it, 2026-12-25) | Secondary mirror for an iPhone or iPad, and the automated-test surface. It stays the operator's; guest viewers are a separate read-only role beside it (OD-4) | Operator | Dash, under D5; the rename is backlog item B5 in the roadmap |

**A discipline is a mode of Operator Studio, not a separate program**
(OD-2, decided 2026-12-24). Switching discipline changes the tools, defaults and dock
contents; the capture engine, devices, sky model and records stay the same.
Public Observatory is orthogonal: it can be on during any discipline.

## 5. The reference rig and hardware gates

The product is specified against the rig the owner uses now. The roadmap's
platform-review mapping already records the limits; this PRD reuses its
codes, and each requirement below carries a **Gate** column:

| Code | Hardware | The limit |
|---|---|---|
| **AZ** | Celestron NexStar 8SE, alt-az fork | Field rotation caps sub length; no meridian flip or polar alignment; altitude slack and azimuth drag in the gear train |
| **UC** | ZWO ASI678MC, uncooled one-shot colour | No set-point cooling; darks match only at the night's sensor temperature; colour from the Bayer filter |
| **SF** | 2032 mm f/10 with 2.0 µm pixels | 0.203"/px, 12.99' x 7.31' field: few reference stars per field; already finer than Nyquist for 203 mm |
| **AP** | 203 mm aperture | The faintest recordable target |
| **EAF** | ZWO EAF on the SCT knob | No position across a power loss; mirror shift and backlash |

**Gate values.** `—` means the requirement is fully deliverable on the
reference rig. A code alone (for example `SF`) means it is deliverable but
limited in the way the table says, and the product must state that limit to
the operator. `Needs: <hardware>` means the requirement is a **gated goal**:
specified now, built to fit, and not promised until that hardware is on the
rig. When hardware changes, the roadmap's rule applies: add a column, do not
edit the old one. No hardware is added for this PRD's sake: the owner holds
hardware additions until a need arises (OD-7), so the gated goals stay
specified and unpromised until then.

## 6. Requirements: foundation (all pillars)

Priority: **P0** must hold for the pillar to be called done, **P1** should,
**P2** could. State: **Exists** (on `master`, whatever its evidence),
**Partial**, **New**. Review numbers (`R5`) point at the
[platform review mapping](ROADMAP-Next.md#platform-review-2026-12-23).

| ID | Requirement | Pri | State | Gate |
|---|---|---|---|---|
| FD-1 | The capture engine sustains the camera's full rate to disk with no unexplained drop, whatever else is open (D4). Release 3.4's acceptance is the measure | P0 | Partial (157; 146.2 and the unattended sky run owed) | — |
| FD-2 | Every device fault (camera, mount, focuser, disk) is detected, stops what depends on it safely, says so, and recovers where it can | P0 | Partial (157's fault table, 46, 157.0e; mount auto-reconnect left, R4) | EAF |
| FD-3 | No slew ends at or passes the Sun unless a solar session is confirmed (Sun guard) | P0 | Exists (184) | — |
| FD-4 | Every session leaves a reproducible record: settings, target, pointing, quality, focus, conditions and, once 183 exists, processing (R5) | P0 | Partial (48, 143, 196, 203) | — |
| FD-5 | One target model for planets, the Moon, asteroids, comets, satellites, deep-sky objects and stars, so every surface (map, GoTo, object panel, audience) describes a target the same way (R58) | P1 | Partial (`SkyObject`; satellites and Horizons targets keep their own types) | — |
| FD-6 | Works with no internet; every online source has a cache and its age shown (D7) | P0 | Exists (151.0; cache ages 223.0) | — |
| FD-7 | Every feature is labelled by its evidence, generated from the status file, and the release gate is tied to the clear-night checklist (D6, R6) | P0 | Exists (180) | — |
| FD-8 | The telemetry database learns from every night and outlives the recordings (196, 205) | P1 | Exists | — |
| FD-9 | Hardware behind interfaces, so a new camera, mount or focuser lifts a gate without touching the disciplines (R61) | P1 | Partial (149, 159, 160, P5.2) | — |
| FD-10 | A local API with separate roles: operator (full), presenter (presenter actions only), guest (read-only, cannot stop or command) (R60, R30) | P0 for PO | Partial (154.0a: a tokenless LAN client can watch and stop) | — |
| FD-11 | The assistant, where used, compares measured against predicted and never moves hardware without the operator's OK (D8, R55) | P2 | Partial (50, 152, last before 4.0) | — |

## 7. Requirements: Operator Studio

| ID | Requirement | Pri | State | Gate |
|---|---|---|---|---|
| OS-1 | One operator shell for every discipline: switching discipline keeps devices connected, the target, the records and the window placement | P0 | New *(proposed)* | — |
| OS-2 | Every window placed on a chosen screen and kept there across restarts and monitor changes | P0 | Exists (42) | — |
| OS-3 | The main view follows the view layout contract: one home per reading, nothing with text floating on the image, persisted layout | P0 | Exists (207.0) | — |
| OS-4 | The panel tabs and the other windows come under the same contract | P1 | New (207.1, after release 3.4) | — |
| OS-5 | A night has a visible lifecycle: prepare (weather, plan, thermal), check the rig, align, acquire, capture, review, wrap up; the studio shows where the night is and what is next | P1 | Partial (163, 189, 200, 199, 124, 143) | — |
| OS-6 | READY gates anything that moves hardware; the operator can always stop everything from one control | P0 | Exists (P1.1) | — |
| OS-7 | One checklist before REC that says what is not ready and why (ROI, focus, histogram, clipping, derotation) (R13) | P1 | Partial | — |
| OS-8 | The telemetry deck holds the night's measurements on a spare screen, one home per reading | P1 | Exists (212) | — |
| OS-9 | REPORT sends a problem with its evidence from inside the app | P1 | Exists (171) | — |
| OS-10 | A presenter strip: when Public Observatory is on, the presenter actions (PO-10) sit in Operator Studio, so the operator never leaves it to run the audience | P0 for PO | New (RC6) | — |
| OS-11 | Night vision (red) makes every state readable by shape and text, never by colour alone | P0 | Exists (96, 132) | — |
| OS-12 | Every control reachable by keyboard and game controller as well as the mouse | P2 | Partial (172; P4.1 backlogged) | — |

## 8. Requirements: Planetary Imaging

This is the pillar the product is judged on first (D1). Its acceptance is
release 3.5's: autofocus repeatable across sessions, and the seeing figure
checked against the eye.

| ID | Requirement | Pri | State | Gate |
|---|---|---|---|---|
| PL-1 | Lucky-imaging capture as SER, FITS or AVI, with exposure-midpoint timestamps a timing reference can check | P0 | Exists (P5.1, 106, 147, 191) | — |
| PL-2 | The planet found, locked and kept on the crop through the meridian and after leaving the frame | P0 | Partial (51, 175, 202, 208; failed or owed on the sky) | AZ |
| PL-3 | Autofocus that is safe, calibrated, repeatable across sessions, stated with an error bar, and kept through the night | P0 | Partial (145, 161, 167, 198, 158) | EAF |
| PL-4 | Exposure and gain set from the planet and the night, with a derotation-aware capture length (R11) | P0 | Exists (108, 140, 198) | — |
| PL-5 | Seeing measured in arcseconds and plotted live; capture that waits through bad seeing and keeps the good (R14, R15) | P0 | Exists (114, 182, 186, 188) | UC (detail floor about 0.8") |
| PL-6 | Target profile on selection: size, altitude, central meridian, Red Spot, moons and shadow events, all on one panel (R10) | P1 | Exists (92, 137, 221.0; the Red Spot from JUPOS's measurements with a ± 225.0; not yet checked on the sky) | — |
| PL-7 | Atmospheric dispersion guidance and RGB alignment (R12) | P1 | Exists (35, 168) | — |
| PL-8 | In-app stacking that matches AutoStakkert on the owner's recordings, then multi-point alignment, deconvolution and speed (R16, D11) | P1 | Partial (183.0 done; 183.4 to 183.6 later) | — |
| PL-9 | Raw frame, live stack and final image side by side (R18) | P2 | New (RC3) | — |
| PL-10 | Lunar explorer: click to target, terminator, libration, tonight's suggestion, a cumulative atlas (R20, R21) | P1 | Partial (115, 162, 216) | — |
| PL-11 | Output that science tools accept: WinJUPOS naming, submission sheets, DeTeCt (R22) | P1 | Exists (143, 142, 192) | — |
| PL-12 | Native multi-video derotation (R23) | P2 | New (RC5) | — |
| PL-13 | Planetary animations and rotation time-lapses from the owner's own images (R24) | P2 | Partial (215; its first stage, the Red Spot's transits from a measurement database, 225.0) | — |
| PL-14 | Collimation coach and thermal readiness before capture | P1 | Exists (187, 189) | — |

## 9. Requirements: NEO Observatory

Scope (OD-3, decided 2026-12-24): everything that moves against the stars fast
enough to need its own prediction: near-Earth asteroids and comets from JPL,
satellites and rocket bodies from CelesTrak, and aircraft awareness so a
plane in frame is known.

| ID | Requirement | Pri | State | Gate |
|---|---|---|---|---|
| NE-1 | Tonight's list: what passes or approaches, with size, distance, speed, magnitude, motion rate, closest approach, visibility window and difficulty (R39) | P0 | Partial (116, 128, 130) | — |
| NE-2 | Every predicted approach marked **observable with this rig** or not, and why (too faint, too fast, too low, in daylight) (R40) | P0 | Partial (128's count line) | AP, SF |
| NE-3 | Acquire and follow: ephemeris, predicted field motion, GoTo, high-rate tracking, then image lock (R41) | P0 | Exists (116, 117, 121, 122, 127, 131) | AZ |
| NE-4 | A night plan that queues passes and approaches and runs them | P1 | Exists (118) | — |
| NE-5 | Aircraft overhead named, and a plane in frame flagged on the record | P1 | Exists (204) | — |
| NE-6 | Moving-object detection against the registered star field (R42) | P2 | New (RC13) | SF |
| NE-7 | Astrometry: WCS centroids, mid-exposure UTC, residuals (R43) | P2 | New (RC14) | SF, AZ |
| NE-8 | MPC-format export, once the astrometry and an observatory code exist (R44) | P2 | New (RC15); the observatory code waits for NE-7 (OD-6) | inherits NE-7 |
| NE-9 | Orbit view with a time slider, usable on the audience wall (R45) | P2 | New (RC16) | — |
| NE-10 | Element sets kept current through OMM, so new objects stay trackable | P0 | Partial (136 written) | — |

## 10. Requirements: Deep Sky

Placed after release 4.0 by the owner (2026-11-13). Written in two tiers so
nothing here promises what the reference rig cannot deliver (D10):

- **Tier A, the reference rig:** short-sub ("lucky") deep sky on the alt-az
  8SE: subs of a few seconds to about 30 s, many of them, derotated in
  stacking. The 678's low read noise suits this *(inferred, phase 150)*.
- **Tier B, gated goals:** long exposures, guiding without rotation,
  meridian flips and cooled calibration, each named with the hardware that
  lifts it.

| ID | Requirement | Pri | State | Gate |
|---|---|---|---|---|
| DS-1 | Light sequences: N subs at fixed exposure, gain, offset and binning, saved as FITS with the headers deep-sky tools read | P0 | New (150) | AZ (sub length) |
| DS-2 | Plate-solve framing and auto-centring (R51) | P0 | Exists (47, 110, 209) | — |
| DS-3 | Framing assistant: the sensor's field drawn on the sky map with its rotation, and mosaic panels (R52) | P1 | Partial (213, 97) | AZ, SF |
| DS-4 | Focus on stars: HFD and FWHM, single-star now, multi-star once a catalog to about mag 14 is on the rig (R46) | P1 | Partial (31, 32) | SF |
| DS-5 | Calibration capture and a library keyed by exposure, gain and temperature (R48) | P1 | Partial (173) | UC |
| DS-6 | Field-rotation budget: for a target and time, the longest sub the alt-az mount allows, shown before the sequence starts *(proposed)* | P0 | New | AZ |
| DS-7 | Multi-night projects: target, settings, accumulated integration, the field angle each night (R53) | P1 | Partial (162's model) | AZ |
| DS-8 | Hand-off to existing deep-sky tools (Siril, PixInsight) as the processing path, as AutoStakkert is for planets | P0 | New | — |
| DS-9 | Native deep-sky processing: calibration, registration, integration, colour, stretch (R54) | P2 | New (RC18) | Needs: enough long-exposure data (Tier B) |
| DS-10 | Long single exposures with set-point cooling (R47) | P1 | Partial (149.2, 149.3) | **Needs: cooled camera** |
| DS-11 | Guiding on a star through a guide camera or off-axis, with dithering (R49) | P1 | Partial (149.4, 51, 133) | **Needs: guide camera**; full benefit **Needs: equatorial mount** |
| DS-12 | Meridian flip and polar alignment (R50) | P2 | New (RC17) | **Needs: equatorial mount** |
| DS-13 | Filter wheel sequences for a mono camera (R49) | P2 | Partial (149.5, 149.6) | **Needs: mono camera and filter wheel** |

## 11. The Public Observatory

### 11.1 What it is

A mode the operator turns on for a public night, a star party or family on
the patio. It adds three things and changes nothing about the capture:

- **The audience wall**: one or more full screens, built for people standing
  a few metres away in the dark. It shows the telescope's live image, what
  it is, why it matters, and how the image is improving.
- **The presenter strip**: a compact set of presenter actions inside
  Operator Studio (OS-10), so the operator runs the show without leaving the
  instruments.
- **Guest viewers**: a read-only page on visitors' phones and tablets over
  the local network, joined by a QR code on the wall.

A fourth surface, added by the owner on 2026-12-26 ("LV-1 yes change to
remote viewers"), works with or without the other three:

- **Remote viewers**: a read-only public page, reached only through a relay
  on the owner's Google Cloud, showing the live image while the operator's
  SHARE switch is on and past nights when it is off. StarMachine publishes
  out and accepts nothing in. [`LIVE-VIEW-SPEC.md`](LIVE-VIEW-SPEC.md) is
  its specification (PO-19 to PO-27).

### 11.2 Experience principles

| # | Principle | Why |
|---|---|---|
| PX1 | **Live means live.** The wall always says whether it is showing the live image, the live stack, or an earlier capture, with its time. A stock or reference image is labelled as such, never passed off as tonight's | D6 applied to an audience; the honesty is the wonder *(inferred)* |
| PX2 | **The capture costs nothing.** Every audience surface takes the finished preview image and renders it at its own lower rate; none re-derives pixels or blocks the capture thread | D4, phase 89 |
| PX3 | **The operator is always in charge.** No visitor, phone or script can move the telescope, change a setting or stop a recording. Tour slews and visitor questions pass through the presenter | D8; safety near a moving mount |
| PX4 | **No errors on the wall.** A fault goes to Operator Studio. The wall holds the last good image with a calm, true caption ("The telescope is moving to Saturn", "Clouds; this is Jupiter from 21:14 tonight") | A visitor cannot act on an error |
| PX5 | **Explain at the visitor's level.** Child, beginner and enthusiast levels of the same fact, chosen by the presenter for the wall and by each guest on their phone | R35 |
| PX6 | **Nothing about visitors is kept.** No accounts, names or tracking. Guests are anonymous and the session forgets them | A public event; minors present |
| PX7 | **Works in a field with no internet.** Everything the wall and guests need is local | D7; star-party sites often lack signal *(inferred)* |

### 11.3 A public night, end to end

1. **Before guests arrive.** The operator opens Public Observatory, picks the
   audience screen(s), and gets tonight's tour: a suggested order of targets
   from altitude, Moon phase, events and conditions (R33), which the
   presenter can reorder.
2. **Doors open.** The wall shows a welcome card with the site's sky now,
   what is up tonight, and the QR code for guest viewers.
3. **Each tour stop** (R34): the presenter picks the next target; the wall
   announces it, shows where it is on the sky map and that the telescope is
   moving; the operator confirms the slew; the image arrives and the
   discipline's normal acquisition runs; the wall shows the live image with
   its labels (moons, the Red Spot, shadows, lunar names) and the
   explanation at the chosen level; the live stack builds with a visible
   frame count and "best frames kept"; the presenter can save a still for
   tonight's gallery.
4. **Questions.** Guests can send a question from their phone; it reaches
   the presenter strip; the presenter answers aloud or puts an answer on the
   wall. If the assistant drafts an answer, the presenter approves it before
   anyone sees it.
5. **Clouds or a fault.** The wall switches to tonight's captured images,
   labelled with their times, or to an explainer, and never to a blank screen
   or an error.
6. **End of night.** The wall shows tonight's gallery; guests save their
   favourites to their phones while on the network; the operator gets an
   end-of-night report (targets, best images, frame counts, quality, weather,
   events; R38).

### 11.4 Requirements

| ID | Requirement | Pri | State | Gate |
|---|---|---|---|---|
| PO-1 | Audience wall: a full-screen window on chosen screens, no chrome, dialogs or errors, legible from a few metres in the dark (R25) | P0 | Partial (89, 104) | — |
| PO-2 | The wall's image is the finished preview at its own capped rate, measured to cost the capture nothing (PX2) | P0 | Exists (89's rule); measurement owed under PO | — |
| PO-3 | Provenance on every image: LIVE, LIVE STACK (n frames), or CAPTURED hh:mm, and REFERENCE for any non-RadukCapture image (PX1) | P0 | New *(proposed)* | — |
| PO-4 | Live image evolution: frame count, best frames kept, the stack improving, shown for an audience (R26) | P1 | Partial (183.0) | — |
| PO-5 | Labels on the live image: Jupiter's moons and Red Spot, shadow transits, Saturn's moons, lunar features, satellites' names (R27) | P1 | Partial (137, 162d) | — |
| PO-6 | Object explanation at child, beginner and enthusiast level, from the object knowledge already in the app (R28, R35) | P0 | Partial (92, 214); levels New (RC10) | — |
| PO-7 | Guest viewers: a read-only page served on the LAN, joined by QR code, showing the wall's image and explanation at the guest's chosen level; a guest cannot stop or command anything (R30) | P0 | Partial (Dash, 154.0a); guest role New | — |
| PO-8 | A public image refreshed every 10 to 30 seconds, decoupled from acquisition, for the guest viewers and any second wall (R31) | P1 | New (RC7) | — |
| PO-9 | Tonight's gallery: stills the presenter saves, with target, time and gear, saved to a guest's phone over the LAN (R32) | P1 | New (RC8); the take-home route is deferred (OD-5) | — |
| PO-10 | Presenter actions in Operator Studio: next stop, hold the wall, choose the explanation level, show a still, show the map, answer a question, blank the wall (R29) | P0 | New (RC6) | — |
| PO-11 | Tour mode: the tour order, and per stop announce, map, slew (operator-confirmed), explain, live, save (R33, R34) | P1 | Partial (163, 213, 182); tour New (RC9) | — |
| PO-12 | Motion warning: the wall and the presenter strip announce before the mount moves, and say it is moving, for people near the telescope *(proposed)* | P0 | New | AZ (a fork mount swings near people) |
| PO-13 | Visitor questions routed to the presenter; assistant drafts shown only after the presenter approves (R36, PX3) | P2 | New (RC11) | — |
| PO-14 | Clouds and fault fallback: the wall never blanks or shows an error; it holds the last good image or tonight's captures, labelled (PX4) | P0 | New | — |
| PO-15 | End-of-night report for the operator: targets, best images, counts, quality, weather, events (R38) | P1 | Partial (124, 143, 171) | — |
| PO-16 | Daytime solar sessions for the public use the same Sun guard, and the wall states the filter is fitted before any solar image is shown *(proposed)* | P0 when solar is offered | Partial (184) | — |
| PO-17 | No visitor data stored, and guest access limited to the local network (PX6). Remote viewers reach only the owner's relay, never StarMachine (PO-19) | P0 | New | — |
| PO-18 | Visitor achievements (R37) | — | New (RC12); not planned, low value for one operator | — |
| PO-19 | Remote viewers: a read-only public page reached only through the owner's relay; nothing about a viewer kept; no path from a viewer to StarMachine (LIVE-VIEW-SPEC) | P1 | New | — |
| PO-20 | The SHARE switch: off at every start, independent of the Public Observatory being on, with a status chip and viewer count | P1 | New | — |
| PO-21 | The live publisher: outbound HTTPS only, rate and byte capped, newest wins, off the capture path, reads only status codes | P1 | New | — |
| PO-22 | Public captions from a fixed field list; images re-encoded without metadata; nothing that locates the site (coordinates, altitude, azimuth, the site's clock, sky renders) leaves StarMachine | P0 within remote viewers | New | — |
| PO-23 | "Nothing live right now" and CAPTURED states for remote viewers, from the relay's last publish time | P1 | New | — |
| PO-24 | Past nights for remote viewers: gallery stills the operator ticks PUBLIC, and GIFs from a watched folder; no video | P2 | New | — |
| PO-25 | The relay: one Cloud Run instance in its own project, a $15 a month spend cap, a viewer cap, request logs excluded | P1 | New | — |
| PO-26 | The relay's publish endpoint and WebSocket framing fuzzed in CI | P1 | New | — |
| PO-27 | Live view settings in Preferences, off and inert until configured: the publish token masked on screen, kept only in Windows Credential Manager on this machine, never written to any file, log or bundle, and never read by the emulator build (the owner, 2026-12-26: "Once configured it saves and only saves local just like any other secret") | P0 within remote viewers | New | — |

### 11.5 What makes it work, and what would ruin it *(inferred)*

It works if a visitor can look at the wall for ten seconds and know what
they are seeing, that it is real, and that it is coming from the telescope
in front of them. It is ruined by three things: an error dialog on the wall,
a frame dropped from the operator's own recording because the audience was
watching, and an image that turns out not to be live. PO-2, PO-3 and PO-14
exist to prevent exactly those, which is why they are P0.

### 11.6 Success measures *(proposed)*

- No frame dropped that the drop ledger attributes to an audience surface,
  across a full public night.
- The operator runs a whole public night without leaving Operator Studio.
- No error text ever reaches the wall or a guest viewer (checked in the
  emulator by fault injection under 157's harness).
- Every image on the wall carries a provenance label (checked by a
  scenario).

## 12. Non-functional requirements

| ID | Requirement | State |
|---|---|---|
| NF-1 | Throughput: about 1.5 GB/s off USB 3 while displaying, analysing and writing (the architecture's design figure) with no drop | Partial (146.2 owed) |
| NF-2 | Threading: the capture thread is never blocked by a UI, network or audience surface | Exists (the threading model) |
| NF-3 | Network: loopback by default; LAN only on the operator's choice; tokens for commands; guests read-only; no internet origin accepted. The one outbound path to the internet for an audience is the live publisher (PO-21), off at every start, which reads nothing back but status codes | Partial (P5.6, 154.0a) |
| NF-4 | Night legibility: every surface usable under night vision; the audience wall dark enough not to spoil dark adaptation *(proposed)* | Partial (96) |
| NF-5 | Every screen fits what it shows, measured, never guessed (the layout contract's `[VIEW]` evidence) | Exists for the main view |
| NF-6 | Every feature runs in the emulator build first, with a scenario, before the sky | Exists (94, 125, 127) |
| NF-7 | Windows-native C++ on Win32 and Direct2D; no new framework without the architecture plan's say | Exists |

## 13. Out of scope

- Adoption, marketing and the installer, while the owner keeps them parked
  (D3; [`Plan-Installer-And-Release-PARKED.md`](Plan-Installer-And-Release-PARKED.md)).
- Beginner, Advanced and Expert operator levels (decided 2026-11-13; R8).
  The Public Observatory's explanation levels are for visitors, not a
  simplified operator UI.
- A required community gallery or any required cloud service (R63, D7).
  The remote viewers' relay (PO-25) is optional and owner-run; with it off,
  nothing else changes.
- Drizzle for this rig (0.203"/px is already finer than Nyquist).
- Copying GPL code (PlanetarySystemStacker, Siril) into the app.
- Mechanical fixes (gear preload, azimuth drag): the owner's, at the mount.

## 14. Milestones, at product level

The backlog deliverable sets the phases; this is the shape it fills *(proposed
where marked)*.

| Milestone | Pillar outcome | Built on |
|---|---|---|
| Release 3.4 | The foundation is reliable (FD-1, FD-2) | Current |
| Release 3.5 | Planetary excellence (PL-2, PL-3, PL-5 on the sky) | Current |
| Release 3.6, 3.7 | Hardware breadth (FD-9) and science (PL-11, FD-4) | Current |
| **Public Observatory 1** (OD-1: after 3.5, before 4.0) | PO-1 to PO-3, PO-6, PO-7, PO-10, PO-12, PO-14, PO-17: a public night run honestly, from the wall and phones | Planetary; nothing gated by hardware |
| Release 4.0 | The platform (153, 154), the operator shell (OS-1), the target model (FD-5) | — |
| NEO Observatory | NE-1, NE-2 complete; detection and astrometry as the rig allows | Mostly built today |
| Deep Sky A | DS-1 to DS-8 on the reference rig | After 4.0 |
| Deep Sky B | DS-10 to DS-13 | Each on its hardware gate |

## 15. Decisions taken by the owner

Raised as open decisions when this PRD was drafted, and answered by the owner
on 2026-12-24: "1 yes, 2 yes, 3 yes, 4 yes and rename Dash to Browser for
Browser mode. 5 delay this one... we are nowhere close. 6 yes wait, 7 hold on
hardware adds until I have a need, 8 second presenter later".

| # | Decision | Answer |
|---|---|---|
| OD-1 | Where Public Observatory 1 lands in the release order | Its own milestone after release 3.5 and before 4.0 |
| OD-2 | A discipline as a mode of one window (OS-1), or its own window set | A mode of Operator Studio. The architecture plan sets the cost |
| OD-3 | Whether the NEO Observatory includes satellites, rocket bodies and aircraft | Yes, all of them |
| OD-4 | Whether the guest viewer replaces Dash on the LAN, or sits beside it | Beside it. Dash is renamed **Browser**, for Browser mode (roadmap backlog B5) |
| OD-5 | How a guest takes images home: on the LAN only, or also a public page | **Deferred**: "we are nowhere close". PO-9's route is decided when the gallery is planned. **For remote viewers, settled 2026-12-26** (LV-9): past nights show stills the owner ticks PUBLIC and his GIFs, no video ("GIFS are fine. I just mean it is OK not to have video"). Still deferred for LAN guests |
| OD-6 | An MPC observatory code, needed before NE-8 means anything | Wait until RadukCapture measures positions (NE-7) |
| OD-7 | Which hardware comes first, if any | None until there is a need; the gates in section 5 stay as they are |
| OD-8 | Whether the presenter can be a second person on a tablet | Later; the operator is the presenter for now |

## 16. Glossary

- **Audience wall**: the Public Observatory's full-screen window for visitors.
- **Discipline**: planetary, NEO or deep sky; a mode of Operator Studio.
- **Gate**: a hardware limit on a requirement (section 5).
- **Guest viewer**: a read-only page on a visitor's own device.
- **Operator Studio**: the operator's whole workspace, across all screens.
- **Presenter strip**: the Public Observatory controls inside Operator Studio.
- **Provenance label**: LIVE, LIVE STACK, CAPTURED hh:mm or REFERENCE.
- **Remote viewer**: anyone watching the public page from outside the
  owner's network, through the relay.
- **Reference rig**: the 8SE, ASI678MC and EAF used today.
