# Phase 199: HOME, back to where Quick Align left the mount

Written 2026-12-12. The owner's request, in his words:

> I need a feature added to the mount control. A home button. The home
> button is where the mount has been aligned to from quick align and when
> pressed it returns the mount to that position, while avoiding wrapping
> wires so it will need to reverse steps taken. This way the app and the
> mount are always in alignment and if not the user can fix it

## What "reverse the steps taken" became

Replaying every jog and GoTo backwards would be fragile (a missed step, a
slew the hand control made on its own, a restart) and slow. What wraps a
cable is the **net** rotation of the azimuth axis since home, so that is
what the app keeps: an unwrapped azimuth count that goes past 360 and below
0 instead of folding. Home is a value of that count. HOME drives the axis
until the count equals it, so it always unwinds the way the mount came,
however many turns that is. 200 degrees clockwise comes back 200 degrees
anticlockwise, never the 160-degree short way.

## The frame the count is kept in

The hand control's alt/az moves when the person syncs or re-aligns, which
would move home with it. The motor controllers' own position does not, so
the count is kept in that frame when the mount answers it (NexStar AUX
passthrough `MC_GET_POSITION` to the azimuth and altitude controllers, a
24-bit count per turn). A mount that does not answer it falls back to the
hand control's alt/az and the log says so. Which frame is in use is saved
with the record, and a record from the other frame is not restored.

## Contract

**Invariants.**

- The count changes only from position reads, never from what the app
  commanded. A read that jumps more than 120 degrees in one poll is not
  unwrapped; it marks the count doubtful, and HOME asks before moving.
- HOME moves the azimuth axis monotonically toward home in the count, and
  the altitude axis monotonically toward home's altitude. Both run at once,
  so no altitude outside the range between the start and home is visited.
- Home has a source: Quick Align (recorded when the mount becomes aligned
  with the hand control reading the Quick Align start position, within 3
  degrees), set by hand (SET HOME), or restored from disk. With none, HOME
  refuses and says how to set it.
- Losing the alignment (a power cycle, or a new alignment starting) drops
  home, because the motor counts' zero may have moved with it. Being
  disconnected does not.

**Failure modes and what happens.**

| Case | Result |
| --- | --- |
| Position read fails for 2 s | stop both axes, HOME FAILED, reason given |
| An axis gains under 0.2 degrees in 6 s while commanded | stop, "not moving" (a slipped clutch, a cable caught) |
| An axis moves more than 1 degree the wrong way | flip that axis's direction once; a second time stops and fails |
| Longer than 60 s plus a second per two degrees | stop, timeout |
| STOP, ESC, a jog, a GoTo, HOME pressed again, disconnect, closing | stop at once, no command after the stop |
| Sun up and no solar session | refused before anything moves |
| Tracking cannot be turned off | refused before anything moves |
| Count doubtful (a jump, or a restored record after a large gap) | asks first, with the degrees it will turn |
| At home, but the hand control's position is more than 2 degrees from the one recorded with home | arrives, then says so and offers SET HOME or re-aligning |

**Cleanup on error.** Every ending, success or not, stops both axes and
waits for them to stop. In the hand control's alt/az frame the app's own
axis drive is switched off again when HOME ends. Tracking is left off;
the person turns it back on with a GoTo or ALIGN.

**Persistence.** `mount_home.txt` in the data folder holds the frame, the
count, the last raw position, home, its source, and the hand control's
position at home. It is written when home changes, as the
count moves (at most every 10 s), and when the app closes. It is restored
only if the mount is still aligned when the app connects. A restored count
is trusted if the first read is within 10 degrees of where it left off;
up to 45 it is kept but marked doubtful; beyond that the home is dropped.

## 199.1: every step after alignment, on record

The owner, 2026-12-12: "We should log each step after alignment so we know
exactly where to return. We have a database available so we can leverage
it." The return target stays the turn count (it is what the drive steers
by, and it cannot miss a step the way a list of commands can). The record
is telemetry.db, the database every feature already writes (phase 196),
in a new `mount_move` table (schema 5).

- **What a row is.** One move: from where the mount last rested to where
  it next rests, both in the count (unwrapped azimuth, altitude), with when
  it started and ended, its cause (`jog`, `goto`, `home`, `planet lock`, or
  NULL when the app did not command it: the hand control), the frame, home's
  position and source at the time, and the hand control's own reading at
  the end. HOME's `home_set`, `home_dropped`, `home_restored`, `home_start`
  and `home_end` are rows too, with the reason in `detail`.
- **How a move is found.** From the readings, not the commands, so a slew
  the hand control made is logged as well. A move starts when the position
  is more than 0.05 degrees from where it rested, and ends when it has gone
  slower than 0.01 degrees a second for 1.5 s. Sidereal tracking is slower
  than that, so it is never a move; its creep is a `tracking` row every
  half degree.
- **Why it answers "where to return".** Each row's `to_az - home_az` is the
  turn HOME would undo, and the rows in order replay every turn since home
  was set. If the app closes, mount_home.txt restores the count, and the
  rows show how it got there, so the two can be checked against each other.
- **A write never holds anything up.** The app only queues the row; the
  telemetry writer thread does the disk and spools rows it cannot write.
  The drive and STOP never wait on it.
- **The emulator writes no telemetry** (phase 196's rule), so on the bench
  the record is the `[HOME]` log line written for each row.

## Not verified yet (CLEAR-NIGHT item 85)

- That this hand control answers `MC_GET_POSITION` and that a full turn is
  2^24 counts (recalled from the NexStar AUX protocol, not tested here).
- That the hand control reads alt 0 az 0 right after Quick Align (inferred
  from how Quick Align works; the app logs the actual values if not).
- The arrival tolerance, rates, stall and wrong-way limits on the real
  mount.
