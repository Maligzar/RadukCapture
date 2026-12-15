# Phase 184 plan: no slew ends at the Sun, or passes it

Planned 2026-12-05 from the best-in-class feature review (the owner: "start
implementing", with the GoTo Sun check first). Release: ahead of 3.4, by the
ranking rule at the top of `ROADMAP-Next.md` (category 2: anything that could
move the telescope by accident, or hurt someone).

## Why

Until this phase a typed GoTo had no Sun check at all. The code said so itself,
in `src/core/ObservationRecord.h`: "Stricter than GoTo, which has no Sun check
at all". Recall refused targets within 20 degrees of the Sun (phase 48) and the
night plan within `NightPlanSunAvoidDeg` (163), but the GoTo panel, the sky
maps, the mosaic, LOCATE, the satellite desk, GOTO + RUNS (182) and park sent
whatever they were given. No path checked the route either: an alt-az slew
between two targets clear of the Sun can sweep straight across it.

The Help's first rule is that the telescope never points at the Sun. The app
now enforces that rule instead of only stating it, with one confirmed way
past it for a fitted full-aperture solar filter.

## Stages

### 184.0 The guard, at the mount layer (this PR)

- `core/SunGuard.h`, pure and bench-tested (`tests/sun_guard.cpp`):
  - **The end.** The target's distance from the Sun, in RA/Dec, which needs no
    site. Refused within 20 degrees (recall's figure) while the Sun is up, and
    while nobody can say whether it is (no site set).
  - **The way there.** A NexStar slew drives both axes at once at one rate, the
    short way round in azimuth (CordWrapTracker's assumption), so the tube
    moves diagonally and then along the longer axis. That route is sampled
    every 0.5 degrees. It needs the site and the mount's position. With no
    site only the end is judged, and the verdict says so. **Since
    2026-12-15:** with a site set and the Sun up, a slew whose route cannot
    be checked because the mount's position could not be read is refused.
    It used to go on the end alone, which is exactly the case where a
    route through the Sun hides (a GoTo sent just after connecting, before
    the first reading).
  - The Sun counts as up above -1 degree.
- `MountProxy::SetGoToGuard`: asked before every `GoToRADec`, before the
  tracker yields the mount, so a refused GoTo changes nothing. Refusals are
  counted with their reason; the render loop shows each one once, on the
  notification bar (error level), in the log (`[SUNGUARD]`) and in the session
  log.
- The GoTo panel asks the same question first, in its pre-slew check, and shows
  a dialog saying why nothing moved. The dialog offers a **solar session**
  (the owner's choice, 2026-12-05): Yes, default No, only if a full-aperture
  solar filter is fitted and the finder capped. It lifts the guard until the
  app closes (since debt S4, 2026-12-13: until sunset, 12 h with no site, or
  `Ctrl+Shift+S`, with SOLAR SESSION on the status bar), is never saved, and
  is announced on the notification bar. Only
  the GoTo panel offers it; a scenario gets no dialog and is refused.
- The GoTo panel no longer says "slewing" when the mount refused the command,
  and a mosaic stops at a refused tile instead of recording where it never went.
- Emulator builds only: `RADUK_EMU_SUNGUARD=0` turns the guard off for daytime
  bench work, logged at start. On by default, so the guard itself is exercised.

### 184.1 Manual motion, Dash and park (written, same PR)

- `SunProximityWatch` (in `SunGuard.h`): four times a second, off the
  mount's cached position, the render loop checks how far the tube points
  from the Sun. Coming inside 20 degrees while the Sun is up warns once
  (error notice and its tone, the log, the session log, Dash), and re-arms
  only after leaving by 2 degrees. Arrow keys, the gamepad, Mount Control and
  anything else that moves the tube without a GoTo are covered. A jog is a
  person watching the tube, so it is warned, not stopped. Quiet with the Sun
  down, in a solar session, or with `RADUK_EMU_SUNGUARD=0`.
- Dash: a GoTo sent from the dashboard (`goto_target`) is refused without a
  dialog on the PC, and never offers a solar session from afar. Every
  refusal and every proximity warning goes to Dash as a session event of
  type `err`.
- Park: a NexStar chooses its own way round, so the app cannot send it the
  other way. A park whose route crosses the Sun stays refused, and the notice
  says why; jog away from the Sun first, then park.

## Acceptance

- Bench (184.0, 184.1): the proximity watch warns once on entry, re-arms past
  the margin, and is quiet with the Sun down or in a solar session.
- Bench (184.0): `tests/sun_guard.cpp` covers an unknown Sun, the threshold
  (19.9 refused, 20.1 allowed), the Sun below the horizon, a route through the
  Sun between two clear ends, a daylight slew with no mount position (refused
  since 2026-12-15; allowed with the Sun down), the short-way azimuth, the dog-leg against the
  great circle, and the proxy refusing without reaching the backend or making
  the tracker yield.
- Emulator, on the owner's machine in daylight: GoTo Venus or Mercury when
  within 20 degrees of the Sun, and see the dialog; GoTo a target whose route
  crosses the Sun, and see the refusal on the notification bar.
- No sky needed.

## Assumption the route check rests on

The route is the short way round in azimuth, both axes at one rate. A
NexStar hand control with **Cord Wrap** turned on (Scope Setup menu) may
take the long way instead, and the route check would then have judged the
wrong path. Celestron's default for an alt-az mount is off (recalled from
the manuals, not checked on this hand control). Clear-night item 114 reads
the setting; if it is on, the route check must judge both ways round.

## Versioning

184.0 is 3.3.132 (open pull requests hold 3.3.129 to 3.3.131).
