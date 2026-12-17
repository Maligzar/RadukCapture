# Phase 190 plan: the transit planner

Planned 2026-12-05 from the best-in-class feature review. Release 3.5.

## Why

The ISS crossing the Moon or the Sun lasts about half a second, and a few kilometres to the side it misses. Imagers plan these with web predictors and drive to the line. The app already propagates satellite elements offline (phase 116) and knows where the bodies are, so it can find the crossings itself, say how far to drive, and then be ready when the moment comes.

## Stages

- **190.0 The search (written, 3.3.139).** `sky/TransitPlan.h`: for each body (a callback giving its topocentric position and radius), the satellite's passes are scanned at 5 s steps, closest approaches within 3 deg refined by golden-section, and kept when they cross the disc or come within 6 radii. Each event has the time, the distance from centre, the time on the disc, where in the sky, and the element age. The drive to the centreline is solved numerically: the observer is moved 1 km north and 1 km east, the cross-track miss is measured each time, and the shortest move that zeroes it is reported, with the band's half-width. Sun events say they need a solar session (184). `tests/transit_plan.cpp`: a body placed on the ISS's path is crossed at the right moment (0.79 s on a Sun-sized disc); one placed 540" to the side is a near miss, and driving the solved 2.0 km makes it cross within 2" of centre.
- **190.1 Wired.** A TRANSITS list in the satellite tab for the next N days (Moon, Sun, Jupiter, Saturn, Venus, Mars) from the cached elements, each with the drive and a link to open the site on a map. A countdown that, a minute before, slews to the body, locks exposure, and arms retro-record (186) so that the frames are kept even if the press is late. Sun transits only inside a solar session.
  Built 2026-12-16 as its own Transits tab beside Passes rather than inside it (the Passes tab's buttons already fill its height). The countdown's slew goes the way a Dash GoTo does, so the guards refuse instead of asking; AE locks 15 s before, not at the slew, so it has settled on the body first. The bodies are topocentric (`sky/TransitBodies.h`): from the geocentre Venus is off by more than its own radius. Clear-night item 133.
- **190.2 Fresh elements.** A reminder to refresh elements within a few hours of the event (most of a stale set's error is timing), and the time window widened by the element age.

## Acceptance

- Bench: `tests/transit_plan.cpp` (190.0).
- By hand: a handful of predicted events compared with an independent web predictor (for example transit-finder.com).
- Sky: one recorded transit when one falls near the site.

## Guesses to check

- That the closest-approach time is within a few tenths of a second of an independent predictor with the same elements (INFERRED from the propagator's verification in phase 116; not yet compared).

## Versioning

190.0 is 3.3.139.
