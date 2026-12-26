# Hardware limits found with RadukCapture

This page records the limits RadukCapture's development has found in one
planetary imaging rig. They are written down so that other owners of this
equipment, and the companies that make it, can use them. For each limit it
gives how it was found, the numbers, the conditions, what the app does
about it, and how sure the figure is.

The rig:

| Part | Model |
|------|-------|
| Telescope and mount | Celestron NexStar 8SE: 8" SCT, 2032 mm, single-arm alt-az mount |
| Hand control | NexStar hand control, driven over its USB serial link (9600 8N1) |
| Alignment | StarSense AutoAlign |
| Camera | ZWO ASI678MC (Sony IMX678, 2.0 µm pixels, 0.203"/px at 2032 mm) |
| Focuser | ZWO EAF (firmware 3.8.1, SDK 1.7.7), USB, also Bluetooth and battery |
| Dew heater | Celestron Smart DewHeater Controller 2x |

**How sure each figure is.** Every figure carries one of these tags:

- **Sky**: measured on the real mount under the sky, from the app's log
  or telemetry of that night.
- **Rig**: measured on the real hardware, not against a target (the hand
  control's answers, encoder reads, focuser counts).
- **Owner**: what the owner saw and reported, not measured by the app.
- **Inferred**: a cause reasoned from Sky or Rig figures, which the logs
  cannot prove.
- **Bench**: from the app's own simulators or emulated mount. These are
  **not** hardware limits. They are listed only where they show what a
  workaround was tested against.

**Conditions.** The dew heater controller can be mounted on the front of
the tube, where its weight adds to the altitude axis's load, or on the
tripod. Before 2026-12-25 the app did not record where it was, so the
figures below dated before then have no mounting recorded. From phase
228.0 on, rig.ini `HeaterControllerOn` (`tube` or `tripod`) is written into
the log beside each night's measured limits (`[LIMITS]` lines). Where a
figure has been measured both ways, both are given.

Dates are local evening dates. All figures are from one mount, one hand
control and one camera. Another unit of the same model may differ.

---

## 1. The NexStar mount's drive

### 1.1 The altitude axis sticks, then lets go (stick-slip)

**Found:** 2026-12-05/06 (Sky). Every failed lock that night was where the
altitude rate was 0.7 to 3.8 "/s. Every good one was where it was 6 to
12 "/s. At one point the tube hung about 6 s behind a 28 "/s move, then
coasted about 27" at about 23 "/s with the motor nearly stopped. After each
of six calibrations that passed, the planet kept moving the step's way at
6 to 15 px/s (1.2 to 3"/s) once the motor was back at its rate. Azimuth
never did this.

**Cause:** a tube that sticks, winds the drive up and lets go (Inferred).
Gear slack alone cannot make the tube keep moving after the motor stops.
The logs cannot say where in the drive it happens.

**2026-12-19, 20:15 (Sky):** a stalled altitude axis drew the guider's
correction to -23.7 "/s against a base rate of -6.2 "/s while the error
grew to -27.9". The gears wound up and the lock was abandoned with the
planet 164 px (33") off.

**How big, how often:** not yet measured night by night. Phase 228.0 logs
each let-go of 4" or more within 1.5 s after the tube stood still for 3 s,
with its size, and a nightly count and rate per locked hour. These figures
will be added here with the heater controller's mounting
(clear-night item 186).

**Workaround in the app:**

- Calibration waits until the planet has stopped moving after each step,
  and records the lag.
- A slow altitude axis with a lag of 2 s or more is steered "move and
  wait": it moves 0.8 of the error, then waits for the lag plus 1.5 s.
- The guider's fast band (half the rate either way) applies from the
  first centring, not only once locked (phase 219.0).
- Pause-on-jog: a jog during guiding setup pauses it instead of failing it
  (phase 218.0).
- On the bench, a stick-slip simulator swings 54 to 58" rms with the old
  law and 8 to 16" with move-and-wait (Bench). A geared simulator with a
  tight spot was abandoned in 134 of 240 runs before phase 219.0 and 39
  after (Bench). Not yet confirmed against the sky.

### 1.2 The altitude motor falls behind its command

**Found:** 2026-12-20, 03:40, on Jupiter (Sky). The mount's own altitude
encoder slowed from 7 to 3.6 "/s while the app commanded 7.5 "/s. The lock
raised its command by 0.3 "/s, gave up 51 s later, and the planet drifted
out of a 480x360 frame.

**Workaround:** while guiding, the app reads the altitude encoder every
2 s. When the motor is more than 1 "/s behind twice running, the shortfall
is added to the command (up to 8 "/s) and released when the motor catches
up. A lock lost with the motor behind keeps its calibration and resumes
(phase 218.0). On the emulated mount with the altitude motor at 55% of its
command, the lock was lost before and held after (Bench).

### 1.3 The altitude gears float near the meridian

**Found:** 2026-12-06 (Sky). Guiding on Jupiter and Mars at 69° altitude
failed four times within 25 minutes of the meridian. The altitude error
swung ±12" growing to ±25" every 25 s. Calibration altitude steps that
should have moved the planet 196 px moved it 128, 6, 85 and 6 px. The
azimuth steps were right.

**Cause:** near the meridian the altitude rate passes through zero, so
nothing holds the gear teeth against one side, and the axis floats in its
slack (Inferred).

**Workaround:** on a slow axis (under 5 "/s) the integral runs at a
quarter rate unless the error stays on one side for 15 s, there is a 3"
dead band, and the motor command changes sign at most once in 4 s.
Calibration takes up a slow axis's slack before measuring it. A simulator
holds 10 to 40" of slack to 2" rms; 60" is not held (Bench).

### 1.4 The tube is slightly front-heavy

**Found (Owner, 2026-12-24):** "it leans slightly toward the tube because
if it points low it struggles to pull it up. It's very slight though. I
can sit the tube level and most of the time it sleeps fine." The tube
cannot move on the dovetail.

**Effect:** with the imbalance that slight, friction decides which side of
the gear teeth carries the tube after a slew (Inferred). An offset that
reversed the altitude axis was lost in the backlash (Sky, 2026-11-07/08,
not sized).

**Workaround:** after a GoTo the altitude axis moves 360" down and back up
at 120 "/s, so the gears finish by lifting the heavy front. Above 85° it
does nothing (phase 219.3). Since 2026-11 the guider's offsets and
corrections never reverse an axis.

**The heater controller:** mounted on the front of the tube, it adds to
this front weight. Whether that helps (by keeping the gears loaded) or
hurts (by loading the altitude motor) is not yet known. See the
conditions above.

### 1.5 Azimuth lags its motor

**Found:** 2026-12-17 (Sky). Three calibrations in a row failed because
the azimuth axis kept moving long after its motor stopped. A retry failed
the same way.

**Cause:** drag at the base: the azimuth clutch, a cable or dew strap at
the base, or balance (Inferred: the causes a lagging azimuth can have; this
night's cause was not found).

**Workaround:** the app names the cause and what to check, says how many
times it has happened within 30 minutes and that a retry will not fix it,
and warns when a passing calibration saw azimuth keep moving 2 s or more
(phase 219.1). From phase 228.0 the worst lag of each night is logged, in
seconds.

### 1.6 Azimuth creeps

**Found:** 2026-12-19, 21:18-21:49, during a good Saturn lock (Sky). The
difference between the hand control's azimuth and the target's computed
azimuth crept about -0.015° a minute (-54"/min) all evening, apart from
slips. A GoTo an hour after a sync would miss by about 0.9°.

The same night, 22:44 to 23:07, the hand control tracked the Moon at
sidereal and ran 0.60° off in azimuth, mostly this creep (Sky).

**Workaround:** the app fits the creep on one target and carries it
forward up to an hour when aiming a GoTo, and stretches its search rings
along azimuth. A jump of more than 0.05° from the fit is reported as a
slip (phase 208.1). From phase 228.0 the guider's own creep (the steady
rate it has to add on each axis) is logged each night in "/min.

---

## 2. The NexStar hand control

### 2.1 Pulse guiding and the hand control's tracking cannot be combined

**Found:** 2026-11-07/08 (Rig and Sky).

- A passthrough rate-0 stop turns that axis's tracking **off**.
- A fixed-rate pulse **replaces** the axis's tracking rather than adding
  to it. Rate 1 is about 3.8 "/s, slower than about 16 "/s of azimuth
  tracking, so pulse guiding cannot work.
- A variable-rate command shares the register with the hand control's
  tracking. While the hand control is tracking, it is overwritten within
  about 0.1 s.
- With the hand control's tracking off, the encoders follow commanded
  variable rates to within 1-2%. After a takeover the image drifts several
  "/s for a few seconds, then settles.

**Workaround:** the app does not pulse guide. While guiding, it turns the
hand control's tracking off, drives each axis at its computed rate plus a
correction from the image, and hands tracking back when guiding ends. The
app sends tracking again after every stop and never sends stops to an idle
axis. On Saturn this held at 1-2" (4.9" worst), after centring from 180"
to 2" in 45 s (Sky, 2026-11-08).

### 2.2 The hand control does not always answer whether it is aligned

**Found (Rig):** asked at connect whether it is aligned, the hand control
sometimes gives no answer. The owner reports that READY's **Re-check now**
"never works" (Owner, 2026-12-25). The cause was in the app (it did not
ask the hand control again), not in the hand control.

**Workaround:** at connect the app asks up to four times. One "aligned"
is believed, "not aligned" needs two answers, and with no answer it leaves
the hand control's site and clock alone instead of pushing them onto what
may be a fresh alignment (phase 199.3). Re-check now asks the hand control
again and waits up to 5 s for its answer (phase 199.4, not yet confirmed
on the mount).

**Order:** the owner's hand control takes its time and place from the
app, so the app must be running before Quick Align (Owner, 2026-12-25).

### 2.3 A sync can be applied while its reply reads as refused

**Found:** 2026-12-19, 21:16 (Sky). A garbled reply to a sync was logged
as refused, and the sync had been applied.

**Workaround:** a sync, whatever its reply, starts the creep fit again
(phase 208.1). Position replies must be exactly eight hex digits, a comma
and eight more, or they are counted as no reply (phase 157.0f). A garbled
position reply has not been seen on this rig.

### 2.4 A stop can wait behind position reads

**Found (Bench):** the serial link carries one exchange at a time. With
150 ms replies on the bench, a stop waited about 350 ms on average behind
position reads. Making the stop wait at most for the one exchange in
flight brought it to about 80 ms (debt M1). This is a bench figure. The
real hand control's reply time has not been measured here.

---

## 3. The ZWO EAF focuser

### 3.1 The step count is exact; the slack behind it is unmeasured

**Found:** 2026-12-12 (Rig). All 672 completed moves that night reached
the commanded count exactly, and the count never jumped between moves.
The owner reports that moves sometimes look too large or too small on the
image (Owner).

**Cause:** the count is motor steps. Slack between the motor and the draw
tube does not show in it, so the count can be exact while focus is off
(Inferred). Backlash has never been measured on this rig: the app uses an
assumed 200 steps, the EAF's own backlash setting is 0, and every move
finishes going outward. One case is open: the screen once showed about
162680 while every record said 152689.

**Next:** measure the backlash (move in, move out, find the step where
the image starts to change) and record it here.

### 3.2 Bluetooth and battery

The EAF has Bluetooth and a battery. The app switches to Bluetooth when
the USB cable is pulled and reads the battery percentage from the SDK
(phase 222.0). Not yet confirmed on the real EAF.

---

## 4. The ZWO ASI678MC camera

No hardware limit of the camera has been characterised yet. Figures used
by the app: 3840x2160, 2.0 µm pixels, high conversion gain from gain 182,
0.203"/px at 2032 mm (12.99' x 7.31'). Guiding has used a 480x360 region
of interest, which at 0.203"/px is 97" x 73": a planet about 36" off
centre in the frame's short direction is at its edge.

---

## 5. Limits that were the app's, not the hardware's

These looked like hardware problems and were not. They are listed so that
nobody blames the mount for them.

- **The mount stopped 8 s into startup** (2026-12-05/06, Sky). The app's
  watchdog stops the mount if the app stops sending heartbeats for 8 s. A
  start with five monitors took 14 s. The watchdog now waits for the
  first frame (phase 199.3).
- **No mount position for about 67 s, twice** (2026-12-19/20, about 22:28
  and 22:33:26 to 22:34:15, Sky). The app read the mount from its render
  loop, which a recording's flush to disk blocked. A move of about 2'
  happened during one gap and was not recorded. The reads now run on
  their own thread (phase 227.0).
- **Re-check now did nothing** (Owner). See 2.2.

---

## How these were measured

The app writes a log of each session and a telemetry database of guiding,
mount and capture samples. The figures above come from reading those for
the nights given. The tracking limits in sections 1.1, 1.5 and 1.6 are
logged automatically from phase 228.0 on: look for `[LIMITS]` in the log.
The bench and emulator figures come from the test suites named in each
phase's record, in `docs/phase-history/`.

To add a figure: give the date, the tag (Sky, Rig, Owner, Inferred or
Bench), the heater controller's mounting if it is a tracking figure, and
the log lines it came from.
