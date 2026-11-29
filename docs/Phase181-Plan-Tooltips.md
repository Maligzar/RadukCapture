# Phase 181 plan: a tooltip on everything you can press, from the Help

Status: 181.0 written 2026-11-29 (3.3.113); 181.1 written (3.3.114); 181.2a written (3.3.115); 181.2b written (3.3.116); 181.3 written (3.3.117), less the preview panels and the Moon map.

## The owner's request

"Add a phase that leverages the help file to provide a tooltip when a user
mouses over any of the features that can be interacted with."

## What exists

- **No tooltips at all.** There is no tooltip window anywhere in `src/`.
- **The Help** (`RadukCapture-Help.md`, 127 sections) explains each feature
  in prose. It has no short line per control.
- **The Help window can open at a section** (`HelpWindow::ShowSection`), so
  a tooltip can point into it.
- **Controls are built in several ways:** child windows (buttons, labels,
  edit boxes) in the panel and dialogs, owner-drawn strip buttons (the rail
  and toolbar, `ToolbarStrip.h`), and regions painted in Direct2D with no
  window of their own (the sky map's objects, the preview's overlays).

## The design

**One source: a tip per control, in the Help file.**
- **Where tips are written.** A new Help section, "Every control, in one
  line", holds one line per control, under a key:
  ``- `mount.locate` **LOCATE**: searches outward ... More: Mount Controller (Floating Panel)``.
  A list line rather than an HTML comment, as built: the Help window shows
  the file as plain text, so a comment would show as noise.
- **Why the Help file, as asked.** Tips and Help cannot drift apart, since
  they are the same file. The "More:" names the section the Help window
  opens at.
- **The alternative, judged.** Deriving tips automatically from each
  section's first sentence was considered and not adopted: the Help is
  written per feature, not per control, and many controls share one
  section.

**Compiled in, like the feature table.**
- **The generator.** `tools/help_tips.py` extracts every `tip:` line into
  `src/core/HelpTips.h`, a key → (text, section) table, so the app needs
  no file at run time.
- **The check.** CI's `--check` fails when the header is stale.

**One tooltip manager (`gui/Tooltips.h`).**
- **Child windows.** One standard Windows tooltip window per top-level
  window. Each control is registered with its key: `tips.Add(hwnd, "mount.locate")`.
- **Owner-drawn strips.** The rail and toolbar register a rectangle per
  button.
- **The look.** The tooltip is drawn in the instrument style, from tokens,
  so it goes red in night vision like everything else (`night_coverage`).
- **Delay and dismissal.** The standard delay (about half a second), and
  gone on the next mouse move.
- **F1 opens the Help at the tip's "More" section** while the tip is
  showing.
- **Off switch.** `rig.ini` `Tooltips=0`, for someone who knows the app.

**Coverage is checked, not hoped for.**
- **The gate.** `tests/tooltip_coverage.cpp`, a source scan like
  `control_style`, fails on:
  - an interactive control created without a key;
  - a key that has no tip in the Help;
  - a tip whose key no control uses.
- **The tour lists the gaps.** 178.1's `fit` walk also lists every visible
  interactive control with no tip, so the UI tour shows the gaps.

## The stages

**181.0: the pipeline, proved on one window (size M). Written 3.3.113.**
As built: the coverage check is in `tools/help_tips.py --check` (keys
registered with `Add(..., "key")` against the tips), not a separate C++
test, and it is already a CI gate for the windows tipped so far.
- The tip syntax and the Help's "Every control" section.
- `tools/help_tips.py` and the generated header.
- `gui/Tooltips.h`, night colours and F1 included.
- Every control in MOUNT CONTROL tipped. It is the window the owner uses
  most at the scope, and the one 176.5 and 178.2 change.
- **Tests:**
  - the generator's self-test;
  - a pure test that every key resolves to a tip.

**181.1: the main panel, the rail and the toolbar (size M). Written 3.3.114.**
As built: controls are registered by id from a table (`Tooltips::ById`),
and the rectangle tools are refreshed on the parent's mouse moves, since
the panel scrolls and hides whole tabs.
- The four tabs, every button, field and slider on them.
- The rail's thirteen buttons and the image toolbar.

**181.2: every other window (size M).** 181.2a (3.3.115): GoTo, TOOLS,
REPORT, Help and the assistant. 181.2b (3.3.116): the readiness, rig
setup, site and align-helper dialogs and the object panel. The sky and
Moon maps are painted, with no child controls, so they are 181.3's.
- GoTo, both sky maps, the Moon map, TOOLS, REPORT, Sky Run, Weather,
  Help, the assistant and the dialogs.

**181.3: painted regions (size S).** Written 3.3.117 for the sky map and
the status strip (`Tooltips::AddHover`, keys as `TipKey("...")`). The
histogram and temperature panels and the Moon map followed in 181.3b
(3.3.119). Phase 181 is built; what is left is the look on StarMachine.
- Things with no window of their own get hit regions:
  - the sky map's planets and its mount crosshair;
  - the motion plot;
  - the histogram;
  - the status bar's readouts.
- Each says what the value means, e.g. "CAM 22.4 °C: the sensor's
  temperature".

**181.4: the coverage gate goes on (size S).** On in 3.3.118 as a ratchet
(`tools/tooltip_coverage.py`, `docs/tooltip_baseline.txt`), rather than
waiting for zero: what is left (GoTo's slew pop-up, main.cpp's dialogs)
can only shrink. Once 181.0 to 181.3 cover
everything, `tooltip_coverage` becomes a CI gate. From then on, a new
button without a tip fails the build. The same rule as 178.3, applied to
words.

## Order and size

181.0 first, after 178.2. MOUNT CONTROL's layout settles there, so its
tips are not written twice. Then 181.1 to 181.4. In all, about three M and
two S PRs.

## Docs

- PHASE-STATUS row 181.
- The Help gains "Every control, in one line", which is also a quick
  reference to read on its own.
- The design language gains a line: every control has a tip.
