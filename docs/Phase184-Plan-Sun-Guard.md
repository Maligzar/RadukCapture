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
    every 0.5 degrees. It needs the site and the mount's position; without them
    only the end is judged, and the verdict says so.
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
  app closes, is never saved, and is announced on the notification bar. Only
  the GoTo panel offers it; a scenario gets no dialog and is refused.
- The GoTo panel no longer says "slewing" when the mount refused the command,
  and a mosaic stops at a refused tile instead of recording where it never went.
- Emulator builds only: `RADUK_EMU_SUNGUARD=0` turns the guard off for daytime
  bench work, logged at start. On by default, so the guard itself is exercised.

### 184.1 Manual motion and Dash (next)

- Arrow-key, gamepad and Mount Control jogs warn (not stop) when pointing comes
  within the keep-out while the Sun is up. A jog is a person watching the tube.
- Dash shows the refusal text, and its
  GoTo button greys while the selected target is inside the keep-out.
- Park: the route check can refuse a park whose path crosses the Sun near
  sunset. Decide with the owner whether park takes the other way round or
  stays refused with the reason (it is today).

## Acceptance

- Bench (184.0): `tests/sun_guard.cpp` covers an unknown Sun, the threshold
  (19.9 refused, 20.1 allowed), the Sun below the horizon, a route through the
  Sun between two clear ends, the short-way azimuth, the dog-leg against the
  great circle, and the proxy refusing without reaching the backend or making
  the tracker yield.
- Emulator, on the owner's machine in daylight: GoTo Venus or Mercury when
  within 20 degrees of the Sun, and see the dialog; GoTo a target whose route
  crosses the Sun, and see the refusal on the notification bar.
- No sky needed.

## Versioning

184.0 is 3.3.132 (open pull requests hold 3.3.129 to 3.3.131).
