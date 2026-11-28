# Phase 178 plan: one look, and nothing clipped

Status: PLANNED 2026-11-28. Not started.

## The owner's report

"Mount Control has truncated details. Looks like we need to expand the
panel. I also see remnants of the old panel styles evident in the panels.
We need a phase to clean all of these UI issues up."

## What the 3.3.99 screenshot shows

- **Mount Control is clipped.** The seeing block's third line
  ("descending") is cut off by the rate row beneath it. The window is a
  fixed `CLIENT_H = 400` (`gui/MountController.h`), and rows have been
  added since it was measured: ALIGN/PARK in 156.2a, LOCATE in 176.5, the
  seeing block. Each addition kept the height and squeezed the rows.
- **Stock Win32 controls next to instrument-styled ones.** For example,
  the main panel's TGT field is a white-bordered system edit box under
  owner-drawn buttons. Phase 132 moved colours onto tokens and drew the
  GoTo buttons, list headers and tab strips itself (`FlatButton.h`,
  `StripDraw.h`), but it did not replace every system control.

## Why it keeps happening (inferred)

1. **Fixed sizes with no check.** Windows are laid out in hard-coded
   pixels, and nothing fails when text no longer fits its control. Clipping
   is found by eye, at the scope, one window at a time.
2. **New windows start from stock controls.** A quick dialog is easiest to
   build from `BUTTON`/`EDIT`/`COMBOBOX` with system drawing. Nothing flags
   it. The TOOLS window (3.3.101, the day before this plan) is one of them.
3. **The design language is written, but not enforced.**
   `docs/design/Instrument-Design-Language.md` says what a surface should
   look like. `tests/night_coverage.cpp` enforces night vision on paint
   calls, but nothing enforces the control styles.

So the phase fixes what is wrong now, and adds the two checks that stop it
coming back.

## Inventory of stock controls today (grep, 2026-11-28)

These are counts of system-drawn buttons, edit boxes and combo boxes, and
of windows that colour edit boxes at all (`WM_CTLCOLOREDIT`):

| File | buttons | edits | combos | edits coloured |
|---|---|---|---|---|
| ControlPanel.cpp (TGT and others) | 1 | 4 | 3 | yes |
| main.cpp (dialogs built inline) | 6 | 1 | 0 | no |
| RigSetupDialog.h | 2 | 4 | 1 | yes |
| SiteDialog.h | 2 | 3 | 0 | no |
| ReadinessDialog.h | 3 | 1 | 0 | no |
| AIChatPanel.h | 2 | 2 | 0 | yes |
| HelpWindow.h | 1 | 2 | 0 | yes |
| ObjectInfoPanel.h | 2 | 1 | 0 | yes |
| ReportDialog.h | 2 | 1 | 0 | no |
| AlignHelperDialog.h | 2 | 0 | 1 | no |
| MountController.h | 2 | 0 | 0 | no |
| GoToPanel.h | 0 | 1 | 0 | yes |
| ToolbarStrip.h | 1 | 0 | 0 | no |
| ToolsWindow.h (3.3.101) | 2 | 3 | 1 | no |

The count is a starting point. Some stock controls may be right where they
are (a system file dialog stays the system's), and 178.0's screenshots
decide which.

## The phase

**178.0: a UI tour that photographs everything (size S, first).**
- **The tour.** A scenario, `tests/scenarios/ui-tour.scn`, opens every
  window, tab and dialog the app has, one at a time, and takes a `shot` of
  each (`gui/WindowShot.h`, phase 125). That covers the panel's four tabs,
  MOUNT CONTROL, GoTo, both sky maps, the Moon map, TOOLS, REPORT, HELP,
  rig setup, site, readiness and the status windows.
- **Day and night.** It runs twice, once in day mode and once in night
  vision, because a control can be fine in one and wrong in the other.
- **What comes out.** A folder of PNGs, plus one contact sheet, so a
  single image shows every window side by side.
- **Where it runs.** In CI on the emulator build, uploaded as an artifact,
  and on StarMachine with `run-scenarios.ps1 ui-tour` for the real screen
  scale.
- **Outcome.** The list of what to fix comes from the pictures, not from
  memory.
- **As built (3.3.103).** It extends Phase 132.0's `ui-baseline` (which
  already shot every window day and night for before/after diffs) rather
  than replacing it: `ui-tour.scn` adds the four tabs, the maps, TOOLS, Sky
  Run and Weather, and `ui-tour.ps1` writes a plain HTML contact sheet with
  no extra program. **Not covered:** the modal dialogs (rig setup, site,
  readiness, the align helper), because a modal stops the scenario; they
  are photographed by hand on StarMachine. Whether a hosted CI runner draws
  the windows at all is UNVERIFIED, which is why the CI step is not a gate.

**178.1: a text-fit check (size M, the gate).**
- **The check.** A scenario step, `fit`, walks every child control of every
  visible window. It measures the control's text in the control's own font
  (`GetTextExtentPoint32` / `DrawText` with `DT_CALCRECT`) against the
  control's client rect.
- **What it reports.** Every control whose text is wider or taller than its
  rect, by how many pixels, with the window, the control ID and the text.
  Owner-drawn controls report through a small hook that gives their drawn
  text and rect.
- **The test.** The UI tour runs `fit` on every window it opens. In CI it
  passes only with zero clipped controls, starting non-gating (as the
  scenario smoke step does) until 178.2 to 178.4 have cleared today's list.
- **Why this, not just bigger windows.** The truncation the owner saw is
  one of a class. The check finds the rest of the class and stops the next
  one.

**178.2: Mount Control laid out from its content (size S).**
- **The change.** Mount Control's height is computed from its rows (header,
  readout, seeing block, rate row, jog pad, ALIGN | LOCATE | PARK, motion
  plot) instead of the fixed 400. It grows with the content, and the
  seeing block gets the three lines it needs.
- **Width.** The window is widened only if 178.1 finds a row that cannot
  fit at the current width. Labels are shortened only where the owner
  agrees.
- **The same treatment** for any other fixed-size window that 178.1 flags.

**178.3: one control style (size M).**
- **Shared controls.** Edit boxes, combo boxes and checkboxes get the same
  treatment `FlatButton.h` gave buttons, in a shared `gui/FlatControls.h`:
  - edits and combos coloured from tokens (`WM_CTLCOLOREDIT`,
    `WM_CTLCOLORLISTBOX`), a 1 px `BORDER` frame, no system 3-D edge;
  - combos owner-drawn (`CBS_OWNERDRAWFIXED`) so the closed box matches;
  - buttons all through `FlatButton.h`.
- **The sweep.** Every file in the inventory above, the TOOLS window
  included. Each is checked against its 178.0 screenshot before and after,
  day and night.
- **The guard.** `tests/control_style.cpp` (a source scan, like
  `night_coverage`) fails on a `BUTTON` without `BS_OWNERDRAW`, an `EDIT`
  or `COMBOBOX` in a window that does not answer `WM_CTLCOLOREDIT`, or a
  new dialog that skips `FlatControls.h`. A short allow-list holds the
  system's own dialogs (file open, colour picker).

**178.4: the leftovers from the tour (size S to M).** Whatever the 178.0
pictures show that 178.1 to 178.3 do not cover: spacing that does not match
the grid, mixed fonts, a section header in the old style. Each is a line
in the tour's list, fixed and re-photographed.

- **178.4a, done first (3.3.104), from the owner's screenshot.** The ▼ on
  every panel section header (IMAGE, CAMERA, TELESCOPE, ...) was left from
  before Phase 120's tabs, when a section folded up; a click had done
  nothing since. Removed, with all of the fold-up code behind it (about
  300 lines), because a dead feature that still draws a control invites
  someone to wire it back up. The rule for the rest of the phase: a
  remnant is removed from the code, not only from the screen.

**Not in this phase:** new features, moving controls between windows
(Phase 120's job), and docking (Phase 134).

## Order and size

178.0, then 178.1, because the pictures and the clipped-control list define
the work. Then 178.2, the owner's specific complaint, then 178.3, then
178.4. In all, about two M and three S PRs.

## Docs

- PHASE-STATUS row 178.
- The design language gets a "Controls" section: which shared control to
  use for each job, and the two checks.
- The Help needs no section; nothing changes in what the app does.
- Checklist: one look through the 178.0 tour on StarMachine, at the
  screen's real scale, after 178.4.
